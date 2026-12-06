use std::collections::VecDeque;
use std::sync::mpsc::TryRecvError;
use std::time::{Duration, Instant};

use eframe::egui;
use egui::{Color32, RichText, Sense, Vec2};

use crate::keys::{
    char_to_sendkey, modifier_prefix, printable_key_to_sendkey, special_key_to_sendkey,
};
use crate::qemu::{screendump_command, Event, Protocol, Session};
use crate::screenshot::DecodedImage;
use crate::script::{default_script, Step};
use crate::Cli;

const LOG_LIMIT: usize = 2_000;
const LOG_RENDER_LIMIT: usize = 600;
const NAMED_KEYS: &[(&str, &str)] = &[
    ("Enter", "ret"),
    ("Esc", "esc"),
    ("Tab", "tab"),
    ("Bksp", "backspace"),
    ("Del", "delete"),
    ("Home", "home"),
    ("End", "end"),
    ("PgUp", "pageup"),
    ("PgDn", "pagedown"),
    ("Up", "up"),
    ("Down", "down"),
    ("Left", "left"),
    ("Right", "right"),
];

#[derive(Clone, Copy, PartialEq, Eq)]
enum Level {
    Info,
    Command,
    Output,
    Warn,
    Error,
}

impl Level {
    fn color(self) -> Color32 {
        match self {
            Level::Info => Color32::from_rgb(150, 158, 170),
            Level::Command => Color32::from_rgb(120, 200, 255),
            Level::Output => Color32::from_rgb(190, 215, 190),
            Level::Warn => Color32::from_rgb(240, 190, 90),
            Level::Error => Color32::from_rgb(245, 110, 110),
        }
    }
}

struct LogLine {
    stamp: String,
    level: Level,
    text: String,
}

enum ConnState {
    Disconnected,
    Connecting,
    Connected(&'static str),
    Failed(String),
}

impl ConnState {
    fn is_connected(&self) -> bool {
        matches!(self, ConnState::Connected(_))
    }

    fn is_active(&self) -> bool {
        matches!(self, ConnState::Connecting | ConnState::Connected(_))
    }

    fn label(&self) -> String {
        match self {
            ConnState::Disconnected => "disconnected".to_string(),
            ConnState::Connecting => "connecting...".to_string(),
            ConnState::Connected(protocol) => format!("connected ({protocol})"),
            ConnState::Failed(reason) => {
                let short: String = reason.chars().take(64).collect();
                format!("connection failed: {short}")
            }
        }
    }

    fn color(&self) -> Color32 {
        match self {
            ConnState::Disconnected => Color32::from_gray(130),
            ConnState::Connecting => Color32::from_rgb(240, 190, 90),
            ConnState::Connected(_) => Color32::from_rgb(110, 220, 130),
            ConnState::Failed(_) => Color32::from_rgb(245, 110, 110),
        }
    }
}

struct Preview {
    texture: Option<egui::TextureHandle>,
    size: [usize; 2],
    path: String,
    updated: Option<Instant>,
    zoom: f32,
    fit: bool,
    pan: Vec2,
}

impl Preview {
    fn new(path: &str) -> Self {
        Self {
            texture: None,
            size: [0, 0],
            path: path.to_string(),
            updated: None,
            zoom: 1.0,
            fit: true,
            pan: Vec2::ZERO,
        }
    }
}

enum StepAction {
    Up(usize),
    Down(usize),
    Remove(usize),
}

pub struct App {
    started: Instant,
    host: String,
    port: u16,
    protocol: Protocol,
    session: Option<Session>,
    conn: ConnState,
    log: VecDeque<LogLine>,

    preview: Preview,
    dump_path: String,
    auto_refresh: bool,
    refresh_ms: u64,
    refresh_due: Option<Instant>,
    refresh_pending: Option<Instant>,

    steps: Vec<Step>,
    running: bool,
    queue_index: usize,
    current_step: Option<usize>,
    next_action_at: Option<Instant>,
    loop_play: bool,
    run_on_connect: bool,

    mouse_dx: i32,
    mouse_dy: i32,
    click_hold_ms: u64,
    pending_release: Option<Instant>,
    type_text: String,
    typing_queue: VecDeque<String>,
    next_typing_at: Option<Instant>,
    raw_cmd: String,
    capture_keys: bool,
    preview_hovered: bool,
    hover_pixel: Option<(usize, usize)>,
}

impl App {
    pub fn new(_cc: &eframe::CreationContext<'_>, cli: Cli) -> Self {
        let Cli {
            host,
            port,
            protocol,
            connect,
            run,
            dump,
        } = cli;

        let dump_path = dump.unwrap_or_else(|| temp_path("ppmgg_preview.ppm"));
        let steps = default_script(
            &temp_path("ppmgg_shot_a.ppm"),
            &temp_path("ppmgg_shot_b.ppm"),
        );

        let mut app = Self {
            started: Instant::now(),
            host,
            port,
            protocol,
            session: None,
            conn: ConnState::Disconnected,
            log: VecDeque::new(),
            preview: Preview::new(&dump_path),
            dump_path,
            auto_refresh: true,
            refresh_ms: 500,
            refresh_due: None,
            refresh_pending: None,
            steps,
            running: false,
            queue_index: 0,
            current_step: None,
            next_action_at: None,
            loop_play: false,
            run_on_connect: run,
            mouse_dx: 0,
            mouse_dy: 0,
            click_hold_ms: 120,
            pending_release: None,
            type_text: String::new(),
            typing_queue: VecDeque::new(),
            next_typing_at: None,
            raw_cmd: String::new(),
            capture_keys: false,
            preview_hovered: false,
            hover_pixel: None,
        };

        app.log(Level::Info, "ppmgg ready");
        app.log(
            Level::Info,
            format!("host-side screenshot path: {}", app.dump_path),
        );
        app.log(
            Level::Info,
            "monitor commands are sent through HMP, or through QMP's human-monitor-command",
        );

        if connect {
            app.connect();
        }

        app
    }

    fn log(&mut self, level: Level, message: impl Into<String>) {
        let stamp = format!("{:>8.2}s", self.started.elapsed().as_secs_f64());
        let message = message.into();
        for line in message.lines() {
            if self.log.len() >= LOG_LIMIT {
                self.log.pop_front();
            }
            self.log.push_back(LogLine {
                stamp: stamp.clone(),
                level,
                text: line.to_string(),
            });
        }
    }

    fn connect(&mut self) {
        if self.session.is_some() {
            self.disconnect();
        }
        let host = self.host.trim().to_string();
        if host.is_empty() {
            self.log(Level::Error, "monitor host is empty");
            self.conn = ConnState::Failed("monitor host is empty".to_string());
            return;
        }

        self.conn = ConnState::Connecting;
        self.refresh_pending = None;
        self.refresh_due = None;
        self.log(
            Level::Info,
            format!(
                "connecting to {host}:{} using {}",
                self.port,
                self.protocol.label()
            ),
        );
        self.session = Some(Session::open(host, self.port, self.protocol));
    }

    fn disconnect(&mut self) {
        if let Some(session) = self.session.take() {
            session.shutdown();
        }
        self.conn = ConnState::Disconnected;
        self.refresh_pending = None;
        self.refresh_due = None;
        self.pending_release = None;
        self.typing_queue.clear();
        self.next_typing_at = None;
        self.stop_script("disconnected");
        self.log(Level::Info, "disconnected");
    }

    fn poll_events(&mut self, ctx: &egui::Context) {
        let mut events = Vec::new();
        let mut channel_closed = false;

        if let Some(session) = &self.session {
            loop {
                match session.events.try_recv() {
                    Ok(event) => events.push(event),
                    Err(TryRecvError::Empty) => break,
                    Err(TryRecvError::Disconnected) => {
                        channel_closed = true;
                        break;
                    }
                }
            }
        }

        for event in events {
            self.handle_event(event, ctx);
        }

        if channel_closed && self.session.is_some() {
            self.session = None;
            self.conn = ConnState::Failed("monitor thread stopped".to_string());
            self.stop_script("connection lost");
            self.log(Level::Error, "monitor thread stopped unexpectedly");
        }
    }

    fn handle_event(&mut self, event: Event, ctx: &egui::Context) {
        match event {
            Event::Connected { protocol, banner } => {
                self.conn = ConnState::Connected(protocol);
                self.log(Level::Info, format!("connected using {protocol}"));
                if !banner.trim().is_empty() {
                    self.log(Level::Info, banner);
                }
                if self.run_on_connect {
                    self.run_on_connect = false;
                    self.start_script();
                }
            }
            Event::CommandDone { output, error } => {
                if let Some(error) = error {
                    self.log(Level::Error, format!("command failed: {error}"));
                }
                if !output.trim().is_empty() {
                    self.log(Level::Output, output);
                }
            }
            Event::Screenshot { path, image } => {
                let width = image.width;
                let height = image.height;
                self.set_preview(image, ctx, &path);
                self.log(
                    Level::Info,
                    format!("preview updated: {width}x{height} from {path}"),
                );
                self.refresh_pending = None;
                self.refresh_due =
                    Some(Instant::now() + Duration::from_millis(self.refresh_ms.max(100)));
            }
            Event::ScreenshotError { path, error } => {
                self.log(Level::Warn, format!("screenshot {path}: {error}"));
                self.refresh_pending = None;
                self.refresh_due =
                    Some(Instant::now() + Duration::from_millis(self.refresh_ms.max(100)));
            }
            Event::Notice(notice) => self.log(Level::Info, notice),
            Event::Disconnected { reason } => {
                self.session = None;
                self.refresh_pending = None;
                self.refresh_due = None;
                self.pending_release = None;
                self.typing_queue.clear();
                self.next_typing_at = None;
                self.stop_script("connection lost");
                match reason {
                    Some(reason) => {
                        self.log(Level::Error, reason.clone());
                        self.conn = ConnState::Failed(reason);
                    }
                    None => {
                        self.log(Level::Info, "disconnected");
                        self.conn = ConnState::Disconnected;
                    }
                }
            }
        }
    }

    fn set_preview(&mut self, image: DecodedImage, ctx: &egui::Context, path: &str) {
        let color_image =
            egui::ColorImage::from_rgba_unmultiplied([image.width, image.height], &image.rgba);
        let options = egui::TextureOptions::LINEAR;

        if let Some(texture) = &mut self.preview.texture {
            texture.set(color_image, options);
        } else {
            self.preview.texture = Some(ctx.load_texture("qemu-screen", color_image, options));
        }

        self.preview.size = [image.width, image.height];
        self.preview.path = path.to_string();
        self.preview.updated = Some(Instant::now());
    }

    fn send_command(&mut self, command: impl Into<String>) -> bool {
        let command = command.into();
        if self.session.is_none() {
            self.log(Level::Warn, "not connected; command not sent");
            return false;
        }

        self.log(Level::Command, format!("> {command}"));
        let result = self
            .session
            .as_ref()
            .expect("session checked above")
            .send(command);
        match result {
            Ok(()) => true,
            Err(error) => {
                self.log(Level::Error, error);
                false
            }
        }
    }

    fn start_script(&mut self) {
        if self.session.is_none() {
            self.log(Level::Warn, "connect to QEMU before running the script");
            return;
        }
        if !self
            .steps
            .iter()
            .any(|step| step.enabled && !step.command.trim().is_empty())
        {
            self.log(Level::Warn, "the script has no enabled commands");
            return;
        }

        self.running = true;
        self.queue_index = 0;
        self.current_step = None;
        self.next_action_at = Some(Instant::now());
        self.log(Level::Info, "script started");
    }

    fn stop_script(&mut self, reason: &str) {
        if self.running {
            self.running = false;
            self.current_step = None;
            self.next_action_at = None;
            self.log(Level::Info, format!("script stopped: {reason}"));
        }
    }

    fn reset_script(&mut self) {
        self.steps = default_script(
            &temp_path("ppmgg_shot_a.ppm"),
            &temp_path("ppmgg_shot_b.ppm"),
        );
        self.current_step = None;
        self.log(Level::Info, "script reset to the default macro");
    }

    fn tick_script(&mut self, ctx: &egui::Context) {
        if !self.running {
            return;
        }
        if self.session.is_none() {
            self.stop_script("connection lost");
            return;
        }

        let now = Instant::now();
        if let Some(at) = self.next_action_at {
            if now < at {
                ctx.request_repaint_after(at - now);
                return;
            }
        }

        let mut iterations = 0usize;
        while self.running {
            iterations += 1;
            if iterations > 200 {

                self.next_action_at = Some(Instant::now());
                ctx.request_repaint();
                return;
            }

            if self.queue_index >= self.steps.len() {
                let has_work = self
                    .steps
                    .iter()
                    .any(|step| step.enabled && !step.command.trim().is_empty());
                if self.loop_play && has_work {
                    self.queue_index = 0;
                } else {
                    self.stop_script("finished");
                    return;
                }
            }

            let index = self.queue_index;
            self.queue_index += 1;
            let step = self.steps[index].clone();
            if !step.enabled || step.command.trim().is_empty() {
                continue;
            }

            self.current_step = Some(index);
            if !self.send_command(step.command) {
                self.stop_script("could not send command");
                return;
            }

            let delay = Duration::from_millis(step.delay_ms);
            if !delay.is_zero() {
                self.next_action_at = Some(Instant::now() + delay);
                ctx.request_repaint_after(delay);
                return;
            }
        }
    }

    fn tick_timers(&mut self, ctx: &egui::Context) {
        let now = Instant::now();

        if let Some(at) = self.pending_release {
            if now >= at {
                self.pending_release = None;
                self.send_command("mouse_button 0");
            } else {
                ctx.request_repaint_after(at - now);
            }
        }

        if let Some(started) = self.refresh_pending {
            if now.duration_since(started) > Duration::from_secs(25) {
                self.log(Level::Warn, "screendump timed out; will retry");
                self.refresh_pending = None;
                self.refresh_due = Some(now + Duration::from_millis(self.refresh_ms.max(100)));
            } else {
                ctx.request_repaint_after(Duration::from_millis(100));
            }
        }
    }

    fn tick_preview(&mut self, ctx: &egui::Context) {
        if !self.auto_refresh || self.running || self.session.is_none() {
            return;
        }
        if self.refresh_pending.is_some() {
            return;
        }

        let now = Instant::now();
        if let Some(due) = self.refresh_due {
            if now < due {
                ctx.request_repaint_after(due - now);
                return;
            }
        }

        if self.send_command(screendump_command(&self.dump_path)) {
            self.refresh_pending = Some(now);
            self.refresh_due = None;
        }
    }

    fn type_text_to_guest(&mut self, text: &str) {
        let mut queued = 0usize;
        let mut skipped = String::new();
        for ch in text.chars() {
            match char_to_sendkey(ch) {
                Some(key) => {
                    self.typing_queue.push_back(format!("sendkey {key}"));
                    queued += 1;
                }
                None => skipped.push(ch),
            }
        }
        if !skipped.is_empty() {
            self.log(
                Level::Warn,
                format!("cannot map these characters to QEMU keys: {skipped:?}"),
            );
        }
        if queued > 0 {
            if self.next_typing_at.is_none() {
                self.next_typing_at = Some(Instant::now());
            }
            self.log(Level::Info, format!("queued {queued} key(s)"));
        }
    }

    fn tick_typing(&mut self, ctx: &egui::Context) {
        if self.typing_queue.is_empty() {
            self.next_typing_at = None;
            return;
        }
        if self.session.is_none() {
            self.typing_queue.clear();
            self.next_typing_at = None;
            return;
        }

        let now = Instant::now();
        if let Some(at) = self.next_typing_at {
            if now < at {
                ctx.request_repaint_after(at - now);
                return;
            }
        }

        if let Some(command) = self.typing_queue.pop_front() {
            self.send_command(command);
            if self.typing_queue.is_empty() {
                self.next_typing_at = None;
            } else {

                let delay = Duration::from_millis(120);
                self.next_typing_at = Some(Instant::now() + delay);
                ctx.request_repaint_after(delay);
            }
        }
    }

    fn handle_key_capture(&mut self, ctx: &egui::Context) {
        if !self.capture_keys || !self.preview_hovered || ctx.egui_wants_keyboard_input() {
            return;
        }

        let command_modifiers = ctx
            .input(|input| input.modifiers.ctrl || input.modifiers.alt || input.modifiers.mac_cmd);
        let events = ctx.input(|input| input.events.clone());

        for event in events {
            match event {
                egui::Event::Text(text) if !command_modifiers => {
                    for ch in text.chars() {
                        if ch.is_control() {
                            continue;
                        }

                        if ch == ' ' {
                            continue;
                        }
                        if let Some(key) = char_to_sendkey(ch) {
                            self.send_command(format!("sendkey {key}"));
                        }
                    }
                }
                egui::Event::Key {
                    key,
                    pressed: true,
                    modifiers,
                    ..
                } => {
                    let prefix = modifier_prefix(modifiers);
                    if key == egui::Key::Space {
                        self.send_command(format!("sendkey {prefix}spc"));
                        continue;
                    }

                    if let Some(name) = special_key_to_sendkey(key) {
                        self.send_command(format!("sendkey {prefix}{name}"));
                    } else if modifiers.ctrl || modifiers.alt || modifiers.mac_cmd {

                        if let Some(name) = printable_key_to_sendkey(key) {
                            self.send_command(format!("sendkey {prefix}{name}"));
                        }
                    }
                }
                _ => {}
            }
        }
    }

    fn ui_top(&mut self, ui: &mut egui::Ui) {
        ui.add_space(2.0);
        ui.horizontal(|ui| {
            ui.label(RichText::new("ppmgg").strong().size(16.0));
            ui.separator();
            ui.label("Monitor");

            let active = self.conn.is_active();
            ui.add_enabled_ui(!active, |ui| {
                ui.add(
                    egui::TextEdit::singleline(&mut self.host)
                        .desired_width(120.0)
                        .hint_text("127.0.0.1"),
                );
                ui.label(":");
                ui.add(egui::DragValue::new(&mut self.port).range(1..=65535));
            });

            egui::ComboBox::from_id_salt("protocol")
                .selected_text(self.protocol.label())
                .show_ui(ui, |ui| {
                    for protocol in Protocol::ALL {
                        ui.selectable_value(&mut self.protocol, protocol, protocol.label());
                    }
                });

            if active {
                if ui.button("Disconnect").clicked() {
                    self.disconnect();
                }
            } else if ui.button("Connect").clicked() {
                self.connect();
            }

            ui.separator();
            let (dot_rect, _) = ui.allocate_exact_size(egui::vec2(10.0, 10.0), Sense::hover());
            ui.painter()
                .circle_filled(dot_rect.center(), 4.0, self.conn.color());
            ui.label(self.conn.label());
            if matches!(self.conn, ConnState::Connecting) {
                ui.spinner();
            }
        });
        ui.add_space(2.0);
    }

    fn ui_left(&mut self, ui: &mut egui::Ui) {
        egui::Panel::left("controls")
            .exact_size(400.0)
            .show(ui, |ui| {
                egui::ScrollArea::vertical()
                    .auto_shrink([false, false])
                    .show(ui, |ui| {
                        self.ui_script(ui);
                        ui.separator();
                        self.ui_manual(ui);
                    });
            });
    }

    fn ui_script(&mut self, ui: &mut egui::Ui) {
        ui.horizontal(|ui| {
            ui.heading("Script");
            ui.label(
                RichText::new(format!("{} steps", self.steps.len()))
                    .small()
                    .weak(),
            );
        });
        ui.label(
            RichText::new("Commands run in order; each delay starts after its command is sent.")
                .small()
                .weak(),
        );

        let connected = self.conn.is_connected();
        let can_run = connected
            && self
                .steps
                .iter()
                .any(|step| step.enabled && !step.command.trim().is_empty());

        ui.horizontal(|ui| {
            if self.running {
                if ui.button("Stop").clicked() {
                    self.stop_script("stopped by user");
                }
                if let Some(index) = self.current_step {
                    ui.label(format!("step {}/{}", index + 1, self.steps.len()));
                }
                ui.spinner();
            } else {
                if ui.add_enabled(can_run, egui::Button::new("Run")).clicked() {
                    self.start_script();
                }
                ui.checkbox(&mut self.loop_play, "Loop");
            }
        });

        let dump_path = self.dump_path.clone();
        let running = self.running;
        ui.horizontal(|ui| {
            if ui
                .add_enabled(!running, egui::Button::new("+ Step"))
                .clicked()
            {
                self.steps.push(Step::new("", 500));
            }
            if ui
                .add_enabled(!running, egui::Button::new("+ Screendump"))
                .clicked()
            {
                self.steps
                    .push(Step::new(screendump_command(&dump_path), 1_000));
            }
            if ui
                .add_enabled(!running, egui::Button::new("Reset macro"))
                .clicked()
            {
                self.reset_script();
            }
        });

        ui.add_space(4.0);

        let current = self.current_step;
        let mut action = None;
        ui.add_enabled_ui(!running, |ui| {
            egui::ScrollArea::vertical()
                .id_salt("script_steps")
                .max_height(290.0)
                .show(ui, |ui| {
                    for (index, step) in self.steps.iter_mut().enumerate() {
                        let is_current = current == Some(index);
                        ui.horizontal(|ui| {
                            ui.checkbox(&mut step.enabled, "");
                            let number_color = if is_current {
                                Color32::from_rgb(120, 220, 140)
                            } else {
                                ui.visuals().weak_text_color()
                            };
                            ui.label(
                                RichText::new(format!("{:02}", index + 1))
                                    .monospace()
                                    .small()
                                    .color(number_color),
                            );
                            let width = 150.0;
                            ui.add(
                                egui::TextEdit::singleline(&mut step.command)
                                    .desired_width(width)
                                    .hint_text("HMP command"),
                            );
                            ui.add(
                                egui::DragValue::new(&mut step.delay_ms)
                                    .range(0..=600_000)
                                    .speed(10.0)
                                    .suffix("ms"),
                            );
                            if ui.small_button("^").on_hover_text("Move up").clicked() {
                                action = Some(StepAction::Up(index));
                            }
                            if ui.small_button("v").on_hover_text("Move down").clicked() {
                                action = Some(StepAction::Down(index));
                            }
                            if ui.small_button("x").on_hover_text("Remove").clicked() {
                                action = Some(StepAction::Remove(index));
                            }
                        });
                    }
                });
        });

        match action {
            Some(StepAction::Up(index)) if index > 0 => {
                self.steps.swap(index, index - 1);
            }
            Some(StepAction::Down(index)) if index + 1 < self.steps.len() => {
                self.steps.swap(index, index + 1);
            }
            Some(StepAction::Remove(index)) if index < self.steps.len() => {
                self.steps.remove(index);
            }
            _ => {}
        }
    }

    fn ui_manual(&mut self, ui: &mut egui::Ui) {
        ui.heading("Direct control");
        ui.label(
            RichText::new("Raw HMP semantics: mouse_button takes a state bitmask (1=L, 2=M, 4=R).")
                .small()
                .weak(),
        );

        ui.horizontal(|ui| {
            ui.label("Mouse");
            ui.add(
                egui::DragValue::new(&mut self.mouse_dx)
                    .range(-4096..=4096)
                    .prefix("dx "),
            );
            ui.add(
                egui::DragValue::new(&mut self.mouse_dy)
                    .range(-4096..=4096)
                    .prefix("dy "),
            );
            if ui.button("Move").clicked() {
                let command = format!("mouse_move {} {}", self.mouse_dx, self.mouse_dy);
                self.send_command(command);
            }
        });

        ui.horizontal_wrapped(|ui| {
            if ui.button("Left down").clicked() {
                self.send_command("mouse_button 1");
            }
            if ui.button("Middle down").clicked() {
                self.send_command("mouse_button 2");
            }
            if ui.button("Right down").clicked() {
                self.send_command("mouse_button 4");
            }
            if ui.button("Release all").clicked() {
                self.send_command("mouse_button 0");
            }
        });

        ui.horizontal(|ui| {
            ui.add(
                egui::DragValue::new(&mut self.click_hold_ms)
                    .range(20..=2_000)
                    .suffix(" ms hold"),
            );
            if ui.button("Left click").clicked() && self.send_command("mouse_button 1") {
                self.pending_release =
                    Some(Instant::now() + Duration::from_millis(self.click_hold_ms));
            }
            if ui.button("Right click").clicked() && self.send_command("mouse_button 4") {
                self.pending_release =
                    Some(Instant::now() + Duration::from_millis(self.click_hold_ms));
            }
        });

        ui.separator();
        ui.label("Keyboard");
        ui.horizontal(|ui| {
            let width = (ui.available_width() - 70.0).max(120.0);
            let response = ui.add(
                egui::TextEdit::singleline(&mut self.type_text)
                    .desired_width(width)
                    .hint_text("text to type"),
            );
            let enter =
                response.has_focus() && ui.input(|input| input.key_pressed(egui::Key::Enter));
            if ui.button("Type").clicked() || enter {
                let text = std::mem::take(&mut self.type_text);
                self.type_text_to_guest(&text);
            }
        });

        ui.horizontal_wrapped(|ui| {
            for (label, key) in NAMED_KEYS {
                if ui.small_button(*label).clicked() {
                    self.send_command(format!("sendkey {key}"));
                }
            }
            if ui.small_button("Ctrl-Alt-Del").clicked() {
                self.send_command("sendkey ctrl-alt-delete");
            }
        });

        ui.separator();
        ui.horizontal(|ui| {
            let width = (ui.available_width() - 70.0).max(120.0);
            let response = ui.add(
                egui::TextEdit::singleline(&mut self.raw_cmd)
                    .desired_width(width)
                    .hint_text("raw HMP command"),
            );
            let enter =
                response.has_focus() && ui.input(|input| input.key_pressed(egui::Key::Enter));
            if ui.button("Send").clicked() || enter {
                let command = std::mem::take(&mut self.raw_cmd);
                if !command.trim().is_empty() {
                    self.send_command(command);
                }
            }
        });

        ui.checkbox(&mut self.capture_keys, "Capture keyboard over preview");
        ui.label(
            RichText::new(
                "With capture enabled, hover the preview and type. Ctrl/Alt shortcuts are forwarded too.",
            )
            .small()
            .weak(),
        );
    }

    fn ui_log(&mut self, ui: &mut egui::Ui) {
        egui::Panel::bottom("log_panel")
            .exact_size(140.0)
            .show(ui, |ui| {
                ui.horizontal(|ui| {
                    ui.heading("Log");
                    ui.label(
                        RichText::new(format!("{} lines", self.log.len()))
                            .small()
                            .weak(),
                    );
                    if ui.button("Clear").clicked() {
                        self.log.clear();
                    }
                    if self.running {
                        ui.spinner();
                        ui.label("script running");
                    }
                });

                egui::ScrollArea::vertical()
                    .stick_to_bottom(true)
                    .auto_shrink([false, false])
                    .show(ui, |ui| {
                        let skip = self.log.len().saturating_sub(LOG_RENDER_LIMIT);
                        for line in self.log.iter().skip(skip) {
                            ui.horizontal_wrapped(|ui| {
                                ui.label(RichText::new(&line.stamp).monospace().small().weak());
                                ui.label(
                                    RichText::new(&line.text)
                                        .monospace()
                                        .small()
                                        .color(line.level.color()),
                                );
                            });
                        }
                    });
            });
    }

    fn ui_preview(&mut self, ui: &mut egui::Ui) {
        egui::CentralPanel::default().show(ui, |ui| {
            ui.horizontal_wrapped(|ui| {
                if ui.button("Fit").clicked() {
                    self.preview.fit = true;
                    self.preview.pan = Vec2::ZERO;
                }
                if ui.button("1:1").clicked() {
                    self.preview.fit = false;
                    self.preview.zoom = 1.0;
                    self.preview.pan = Vec2::ZERO;
                }
                if ui.checkbox(&mut self.preview.fit, "Fit window").changed()
                    && self.preview.fit
                {
                    self.preview.pan = Vec2::ZERO;
                }
                if !self.preview.fit {
                    ui.add(
                        egui::Slider::new(&mut self.preview.zoom, 0.05..=8.0)
                            .logarithmic(true)
                            .text("zoom"),
                    );
                }

                let [width, height] = self.preview.size;
                if width > 0 && height > 0 {
                    ui.label(
                        RichText::new(format!("{width} x {height}"))
                            .monospace()
                            .small(),
                    );
                }
                if let Some((x, y)) = self.hover_pixel {
                    ui.label(RichText::new(format!("px {x},{y}")).monospace().small());
                }
            });

            ui.horizontal_wrapped(|ui| {
                ui.label("Dump path");
                let width = (ui.available_width() - 300.0).max(160.0);
                let response = ui.add(
                    egui::TextEdit::singleline(&mut self.dump_path)
                        .desired_width(width)
                        .hint_text("path on the host running QEMU"),
                );
                if response.changed() {
                    self.preview.path = self.dump_path.clone();
                    self.refresh_due = Some(Instant::now());
                }

                let connected = self.conn.is_connected();
                if ui
                    .add_enabled(connected, egui::Button::new("Screendump now"))
                    .clicked()
                    && self.send_command(screendump_command(&self.dump_path))
                {
                    self.refresh_pending = Some(Instant::now());
                    self.refresh_due = Some(
                        Instant::now() + Duration::from_millis(self.refresh_ms.max(100)),
                    );
                }

                ui.checkbox(&mut self.auto_refresh, "Auto");
                ui.add_enabled(
                    self.auto_refresh,
                    egui::DragValue::new(&mut self.refresh_ms)
                        .range(100..=10_000)
                        .suffix(" ms"),
                );
            });

            if let Some(updated) = self.preview.updated {
                ui.label(
                    RichText::new(format!(
                        "{} | updated {:.1}s ago",
                        self.preview.path,
                        updated.elapsed().as_secs_f32()
                    ))
                    .small()
                    .weak(),
                );
            } else {
                ui.label(
                    RichText::new(format!(
                        "{} | no screenshot yet",
                        self.preview.path
                    ))
                    .small()
                    .weak(),
                );
            }

            let available = ui.available_size();
            if available.x < 32.0 || available.y < 32.0 {
                return;
            }

            let (rect, response) = ui.allocate_exact_size(available, Sense::click_and_drag());
            let painter = ui.painter_at(rect);
            painter.rect_filled(rect, 0.0, Color32::from_rgb(17, 18, 21));

            if response.clicked() {

                ui.ctx().memory_mut(|memory| memory.stop_text_input());
            }

            let Some(texture) = &self.preview.texture else {
                painter.text(
                    rect.center(),
                    egui::Align2::CENTER_CENTER,
                    "No preview yet\n\nClick “Screendump now”, enable “Auto”,\nor run a script containing screendump.",
                    egui::FontId::proportional(18.0),
                    Color32::from_gray(145),
                );
                self.preview_hovered = response.hovered();
                self.hover_pixel = None;
                return;
            };

            let [raw_width, raw_height] = self.preview.size;
            let image_width = raw_width.max(1) as f32;
            let image_height = raw_height.max(1) as f32;
            let fit_scale = ((rect.width() - 24.0).max(1.0) / image_width)
                .min((rect.height() - 24.0).max(1.0) / image_height)
                .max(0.01);
            let mut scale = if self.preview.fit {
                fit_scale
            } else {
                self.preview.zoom
            };

            if self.preview.fit {
                self.preview.zoom = fit_scale;
            }

            if response.hovered() {
                let (zoom_delta, scroll_y) = ui.input(|input| {
                    (
                        input.zoom_delta(),
                        input.smooth_scroll_delta.y,
                    )
                });
                let factor = if (zoom_delta - 1.0).abs() > 0.001 {
                    zoom_delta
                } else if scroll_y.abs() > 0.01 {
                    (scroll_y * 0.0015).exp()
                } else {
                    1.0
                };

                if (factor - 1.0).abs() > 0.0001 {
                    let pointer = response.hover_pos().unwrap_or(rect.center());
                    let old_center = rect.center() + self.preview.pan;
                    let old_min = old_center
                        - Vec2::new(image_width * scale * 0.5, image_height * scale * 0.5);
                    let image_point = (pointer - old_min) / scale;
                    let new_scale = (scale * factor).clamp(0.05, 8.0);

                    self.preview.fit = false;
                    self.preview.zoom = new_scale;
                    let new_min = pointer - image_point * new_scale;
                    self.preview.pan = new_min
                        + Vec2::new(
                            image_width * new_scale * 0.5,
                            image_height * new_scale * 0.5,
                        )
                        - rect.center();
                    scale = new_scale;
                }
            }

            if response.dragged() {
                self.preview.pan += response.drag_delta();
            }
            if response.double_clicked() {
                self.preview.fit = true;
                self.preview.pan = Vec2::ZERO;
                self.preview.zoom = fit_scale;
                scale = fit_scale;
            }

            let center = rect.center() + self.preview.pan;
            let image_rect = egui::Rect::from_center_size(
                center,
                Vec2::new(image_width * scale, image_height * scale),
            );

            painter.image(
                texture.id(),
                image_rect,
                egui::Rect::from_min_max(egui::pos2(0.0, 0.0), egui::pos2(1.0, 1.0)),
                Color32::WHITE,
            );
            painter.rect_stroke(
                image_rect,
                0.0,
                egui::Stroke::new(1.0, Color32::from_gray(75)),
                egui::StrokeKind::Outside,
            );

            let mut hover = None;
            if let Some(pointer) = response.hover_pos() {
                if image_rect.contains(pointer) {
                    let x = ((pointer.x - image_rect.min.x) / scale)
                        .floor()
                        .clamp(0.0, image_width - 1.0) as usize;
                    let y = ((pointer.y - image_rect.min.y) / scale)
                        .floor()
                        .clamp(0.0, image_height - 1.0) as usize;
                    hover = Some((x, y));
                }
            }
            self.hover_pixel = hover;
            self.preview_hovered = response.hovered();
        });
    }
}

impl eframe::App for App {
    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        let ctx = ui.ctx().clone();

        self.poll_events(&ctx);
        self.tick_timers(&ctx);
        self.tick_script(&ctx);
        self.tick_typing(&ctx);

        egui::Panel::top("connection_panel").show(ui, |ui| {
            self.ui_top(ui);
        });
        self.ui_left(ui);
        self.ui_log(ui);
        self.ui_preview(ui);

        self.tick_preview(&ctx);
        self.handle_key_capture(&ctx);

        if self.session.is_some() {

            ctx.request_repaint_after(Duration::from_millis(100));
        }
        if self.preview.updated.is_some() || self.running {
            ctx.request_repaint_after(Duration::from_millis(250));
        }
    }
}

fn temp_path(name: &str) -> String {
    let mut path = std::env::temp_dir();
    path.push(name);
    path.to_string_lossy().replace('\\', "/")
}
