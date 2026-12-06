use std::io::{ErrorKind, Read, Write};
use std::net::{TcpStream, ToSocketAddrs};
use std::sync::mpsc::{self, Receiver, RecvTimeoutError, Sender};
use std::thread;
use std::time::{Duration, Instant};

use serde_json::{json, Value};

use crate::screenshot::{self, DecodedImage};

const CONNECT_TIMEOUT: Duration = Duration::from_secs(5);
const HANDSHAKE_TIMEOUT: Duration = Duration::from_secs(4);
const COMMAND_TIMEOUT: Duration = Duration::from_secs(20);
const READ_TIMEOUT: Duration = Duration::from_millis(15);
const READ_CHUNK: usize = 32 * 1024;
const HMP_PROMPT: &[u8] = b"(qemu) ";

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Protocol {
    Auto,
    Hmp,
    Qmp,
}

impl Protocol {
    pub const ALL: [Protocol; 3] = [Protocol::Auto, Protocol::Hmp, Protocol::Qmp];

    pub fn label(self) -> &'static str {
        match self {
            Protocol::Auto => "Auto",
            Protocol::Hmp => "HMP",
            Protocol::Qmp => "QMP",
        }
    }

    pub fn parse(value: &str) -> Option<Self> {
        match value.to_ascii_lowercase().as_str() {
            "auto" | "detect" => Some(Protocol::Auto),
            "hmp" | "human" | "monitor" => Some(Protocol::Hmp),
            "qmp" | "json" => Some(Protocol::Qmp),
            _ => None,
        }
    }
}

pub enum Command {
    Exec(String),
    Shutdown,
}

pub enum Event {
    Connected {
        protocol: &'static str,
        banner: String,
    },
    CommandDone {
        output: String,
        error: Option<String>,
    },
    Screenshot {
        path: String,
        image: DecodedImage,
    },
    ScreenshotError {
        path: String,
        error: String,
    },
    Notice(String),
    Disconnected {
        reason: Option<String>,
    },
}

pub struct Session {
    tx: Sender<Command>,
    pub events: Receiver<Event>,
}

impl Session {

    pub fn open(host: String, port: u16, protocol: Protocol) -> Self {
        let (tx, rx) = mpsc::channel();
        let (event_tx, event_rx) = mpsc::channel();
        let failure_tx = event_tx.clone();

        let spawn_result = thread::Builder::new()
            .name("qemu-monitor".to_string())
            .spawn(move || run_worker(host, port, protocol, rx, event_tx));

        if let Err(error) = spawn_result {
            let _ = failure_tx.send(Event::Disconnected {
                reason: Some(format!("could not start monitor thread: {error}")),
            });
        }

        Self {
            tx,
            events: event_rx,
        }
    }

    pub fn send(&self, command: impl Into<String>) -> Result<(), String> {
        self.tx
            .send(Command::Exec(command.into()))
            .map_err(|_| "the monitor thread is no longer running".to_string())
    }

    pub fn shutdown(&self) {
        let _ = self.tx.send(Command::Shutdown);
    }
}

fn run_worker(
    host: String,
    port: u16,
    protocol: Protocol,
    commands: Receiver<Command>,
    events: Sender<Event>,
) {
    let mut monitor = match Monitor::connect(&host, port, protocol) {
        Ok((monitor, event)) => {
            let _ = events.send(event);
            monitor
        }
        Err(error) => {
            let _ = events.send(Event::Disconnected {
                reason: Some(error),
            });
            return;
        }
    };

    loop {
        match commands.recv_timeout(Duration::from_millis(20)) {
            Ok(Command::Shutdown) => {
                let _ = events.send(Event::Disconnected { reason: None });
                return;
            }
            Ok(Command::Exec(command)) => {
                let screenshot_path = screendump_path(&command);
                match monitor.exec(&command) {
                    Ok(output) => {
                        let _ = events.send(Event::CommandDone {
                            output,
                            error: None,
                        });
                        if let Some(path) = screenshot_path {
                            match screenshot::load(&path) {
                                Ok(image) => {
                                    let _ = events.send(Event::Screenshot { path, image });
                                }
                                Err(error) => {
                                    let _ = events.send(Event::ScreenshotError { path, error });
                                }
                            }
                        }
                    }
                    Err(error) => {
                        let message = error.message().to_string();
                        let _ = events.send(Event::CommandDone {
                            output: String::new(),
                            error: Some(message.clone()),
                        });
                        if let Some(path) = screenshot_path {
                            let _ = events.send(Event::ScreenshotError {
                                path,
                                error: message.clone(),
                            });
                        }
                        if error.is_fatal() {
                            let _ = events.send(Event::Disconnected {
                                reason: Some(message),
                            });
                            return;
                        }
                    }
                }
            }
            Err(RecvTimeoutError::Timeout) => match monitor.poll_async() {
                Ok(notices) => {
                    for notice in notices {
                        let _ = events.send(Event::Notice(notice));
                    }
                }
                Err(error) => {
                    let _ = events.send(Event::Disconnected {
                        reason: Some(error),
                    });
                    return;
                }
            },
            Err(RecvTimeoutError::Disconnected) => return,
        }
    }
}

#[derive(Clone, Copy)]
enum Wire {
    Hmp,
    Qmp,
}

struct Monitor {
    stream: TcpStream,
    wire: Wire,

    buffer: Vec<u8>,

    line_buffer: Vec<u8>,
    qmp_id: u64,
}

enum ExecError {

    Command(String),

    Fatal(String),
}

impl ExecError {
    fn message(&self) -> &str {
        match self {
            ExecError::Command(message) | ExecError::Fatal(message) => message,
        }
    }

    fn is_fatal(&self) -> bool {
        matches!(self, ExecError::Fatal(_))
    }
}

impl Monitor {
    fn connect(host: &str, port: u16, protocol: Protocol) -> Result<(Self, Event), String> {
        let mut stream = connect_tcp(host, port)?;
        stream
            .set_read_timeout(Some(READ_TIMEOUT))
            .map_err(|error| format!("could not set monitor read timeout: {error}"))?;
        stream
            .set_write_timeout(Some(Duration::from_secs(10)))
            .map_err(|error| format!("could not set monitor write timeout: {error}"))?;

        let (wire, initial) = handshake(&mut stream, protocol)?;
        let mut monitor = Self {
            stream,
            wire,
            buffer: Vec::new(),
            line_buffer: Vec::new(),
            qmp_id: 0,
        };

        let event = match wire {
            Wire::Hmp => {
                monitor.buffer = initial;
                let banner = monitor.finish_hmp_handshake()?;
                Event::Connected {
                    protocol: "HMP",
                    banner,
                }
            }
            Wire::Qmp => {
                monitor.line_buffer = initial;
                let banner = monitor.finish_qmp_handshake()?;
                Event::Connected {
                    protocol: "QMP",
                    banner,
                }
            }
        };

        Ok((monitor, event))
    }

    fn finish_hmp_handshake(&mut self) -> Result<String, String> {
        let deadline = Instant::now() + HANDSHAKE_TIMEOUT;
        loop {
            if let Some(position) = hmp_complete(&self.buffer) {
                let banner = clean_output(&self.buffer[..position]);
                self.buffer.drain(..position + HMP_PROMPT.len());
                return Ok(banner);
            }

            if Instant::now() >= deadline {
                return Err(format!(
                    "the socket never sent an HMP '(qemu) ' prompt; is it a QEMU monitor? received: {}",
                    preview_bytes(&self.buffer)
                ));
            }

            self.read_more_hmp()?;
        }
    }

    fn finish_qmp_handshake(&mut self) -> Result<String, String> {
        let deadline = Instant::now() + HANDSHAKE_TIMEOUT;
        let greeting = loop {
            let line = self.read_qmp_line(deadline)?;
            if line.trim().is_empty() {
                continue;
            }
            let value: Value = serde_json::from_str(&line)
                .map_err(|error| format!("invalid QMP greeting {line:?}: {error}"))?;
            if value.get("QMP").is_none() {
                return Err(format!("expected a QMP greeting, received: {line}"));
            }
            break value;
        };

        let major = greeting
            .pointer("/QMP/version/qemu/major")
            .and_then(Value::as_u64);
        let minor = greeting
            .pointer("/QMP/version/qemu/minor")
            .and_then(Value::as_u64);
        let micro = greeting
            .pointer("/QMP/version/qemu/micro")
            .and_then(Value::as_u64);
        let capabilities = greeting
            .pointer("/QMP/capabilities")
            .and_then(Value::as_array)
            .map_or(0, Vec::len);

        let banner = match (major, minor, micro) {
            (Some(major), Some(minor), Some(micro)) => {
                format!(
                    "QMP connected: QEMU {major}.{minor}.{micro}, {capabilities} capability(ies)"
                )
            }
            _ => format!("QMP connected ({capabilities} capability(ies))"),
        };

        let request = json!({
            "execute": "qmp_capabilities",
            "id": "ppmgg-init",
        });
        self.write_json(&request)?;

        let deadline = Instant::now() + HANDSHAKE_TIMEOUT;
        loop {
            let line = self.read_qmp_line(deadline)?;
            if line.trim().is_empty() {
                continue;
            }
            let value: Value = serde_json::from_str(&line)
                .map_err(|error| format!("invalid QMP JSON while negotiating: {error}: {line}"))?;
            if value.get("id").and_then(Value::as_str) == Some("ppmgg-init") {
                if let Some(error) = value.get("error") {
                    return Err(format!(
                        "QMP capabilities negotiation failed: {}",
                        qmp_error_description(error)
                    ));
                }
                break;
            }
        }

        Ok(banner)
    }

    fn exec(&mut self, command: &str) -> Result<String, ExecError> {
        match self.wire {
            Wire::Hmp => self.exec_hmp(command),
            Wire::Qmp => self.exec_qmp(command),
        }
    }

    fn exec_hmp(&mut self, command: &str) -> Result<String, ExecError> {
        self.buffer.clear();
        self.stream
            .write_all(command.as_bytes())
            .and_then(|_| self.stream.write_all(b"\n"))
            .and_then(|_| self.stream.flush())
            .map_err(|error| {
                ExecError::Fatal(format!("could not write to QEMU monitor: {error}"))
            })?;

        let deadline = Instant::now() + COMMAND_TIMEOUT;
        loop {
            if let Some(position) = hmp_complete(&self.buffer) {
                let output = clean_output(&self.buffer[..position]);
                self.buffer.drain(..position + HMP_PROMPT.len());
                return Ok(output);
            }

            if Instant::now() >= deadline {
                return Err(ExecError::Fatal(
                    "timed out waiting for the QEMU monitor prompt (the command is still running, or the VM is hung)"
                        .to_string(),
                ));
            }

            self.read_more_hmp().map_err(ExecError::Fatal)?;
        }
    }

    fn exec_qmp(&mut self, command: &str) -> Result<String, ExecError> {
        self.qmp_id += 1;
        let id = self.qmp_id;
        let request = json!({
            "execute": "human-monitor-command",
            "arguments": { "command-line": command },
            "id": id,
        });
        self.write_json(&request).map_err(ExecError::Fatal)?;

        let deadline = Instant::now() + COMMAND_TIMEOUT;
        loop {
            let line = self.read_qmp_line(deadline).map_err(ExecError::Fatal)?;
            if line.trim().is_empty() {
                continue;
            }
            let value: Value = serde_json::from_str(&line).map_err(|error| {
                ExecError::Fatal(format!("invalid JSON from QMP: {error}: {line}"))
            })?;

            let response_id = value.get("id").and_then(Value::as_u64);
            let has_error = value.get("error").is_some();
            if response_id != Some(id) && !(response_id.is_none() && has_error) {

                continue;
            }

            if let Some(error) = value.get("error") {
                return Err(ExecError::Command(qmp_error_description(error)));
            }

            let result = value.get("return").cloned().unwrap_or(Value::Null);
            return Ok(match result {
                Value::String(text) => clean_output(text.as_bytes()),
                Value::Null => String::new(),
                other => other.to_string(),
            });
        }
    }

    fn write_json(&mut self, value: &Value) -> Result<(), String> {
        let mut bytes = serde_json::to_vec(value)
            .map_err(|error| format!("could not encode QMP request: {error}"))?;
        bytes.push(b'\n');
        self.stream
            .write_all(&bytes)
            .and_then(|_| self.stream.flush())
            .map_err(|error| format!("could not write to QMP socket: {error}"))
    }

    fn read_qmp_line(&mut self, deadline: Instant) -> Result<String, String> {
        loop {
            if let Some(position) = self.line_buffer.iter().position(|&byte| byte == b'\n') {
                let line: Vec<u8> = self.line_buffer.drain(..=position).collect();
                let line = String::from_utf8_lossy(&line[..line.len() - 1]);
                return Ok(line.trim_end_matches('\r').to_string());
            }

            if Instant::now() >= deadline {
                return Err("timed out waiting for a QMP response".to_string());
            }

            let mut chunk = [0u8; READ_CHUNK];
            match self.stream.read(&mut chunk) {
                Ok(0) => return Err("QEMU closed the QMP connection".to_string()),
                Ok(read) => self.line_buffer.extend_from_slice(&chunk[..read]),
                Err(error) if is_timeout(&error) => {}
                Err(error) => return Err(format!("could not read from QMP socket: {error}")),
            }
        }
    }

    fn read_more_hmp(&mut self) -> Result<usize, String> {
        let mut chunk = [0u8; READ_CHUNK];
        match self.stream.read(&mut chunk) {
            Ok(0) => Err("QEMU closed the monitor connection".to_string()),
            Ok(read) => {
                self.buffer.extend_from_slice(&chunk[..read]);
                Ok(read)
            }
            Err(error) if is_timeout(&error) => Ok(0),
            Err(error) => Err(format!("could not read from QEMU monitor: {error}")),
        }
    }

    fn poll_async(&mut self) -> Result<Vec<String>, String> {
        match self.wire {
            Wire::Hmp => self.poll_hmp_async(),
            Wire::Qmp => self.poll_qmp_async(),
        }
    }

    fn poll_hmp_async(&mut self) -> Result<Vec<String>, String> {
        loop {
            if self.read_more_hmp()? == 0 {
                break;
            }
        }

        if self.buffer.is_empty() {
            return Ok(Vec::new());
        }

        if let Some(position) = hmp_complete(&self.buffer) {
            let output = clean_output(&self.buffer[..position]);
            self.buffer.drain(..position + HMP_PROMPT.len());
            if output.is_empty() {
                Ok(Vec::new())
            } else {
                Ok(vec![output])
            }
        } else if self.buffer.last() == Some(&b'\n') {
            let output = clean_output(&std::mem::take(&mut self.buffer));
            if output.is_empty() {
                Ok(Vec::new())
            } else {
                Ok(vec![output])
            }
        } else {

            Ok(Vec::new())
        }
    }

    fn poll_qmp_async(&mut self) -> Result<Vec<String>, String> {
        loop {
            let mut chunk = [0u8; READ_CHUNK];
            match self.stream.read(&mut chunk) {
                Ok(0) => return Err("QEMU closed the QMP connection".to_string()),
                Ok(read) => self.line_buffer.extend_from_slice(&chunk[..read]),
                Err(error) if is_timeout(&error) => break,
                Err(error) => return Err(format!("could not read from QMP socket: {error}")),
            }
        }

        let mut notices = Vec::new();
        while let Some(position) = self.line_buffer.iter().position(|&byte| byte == b'\n') {
            let line: Vec<u8> = self.line_buffer.drain(..=position).collect();
            let line = String::from_utf8_lossy(&line[..line.len() - 1]);
            let line = line.trim();
            if line.is_empty() {
                continue;
            }
            match serde_json::from_str::<Value>(line) {
                Ok(value) => {
                    if let Some(event) = value.get("event").and_then(Value::as_str) {
                        let data = value
                            .get("data")
                            .map(|data| data.to_string())
                            .unwrap_or_default();
                        if data.is_empty() || data == "{}" {
                            notices.push(format!("QMP event: {event}"));
                        } else {
                            notices.push(format!("QMP event: {event} {data}"));
                        }
                    }
                }
                Err(_) => notices.push(format!("QMP output: {line}")),
            }
        }
        Ok(notices)
    }
}

fn connect_tcp(host: &str, port: u16) -> Result<TcpStream, String> {
    let addresses = (host, port)
        .to_socket_addrs()
        .map_err(|error| format!("could not resolve {host}:{port}: {error}"))?;

    let mut last_error = format!("no usable address for {host}:{port}");
    for address in addresses {
        match TcpStream::connect_timeout(&address, CONNECT_TIMEOUT) {
            Ok(stream) => {
                let _ = stream.set_nodelay(true);
                return Ok(stream);
            }
            Err(error) => last_error = format!("could not connect to {address}: {error}"),
        }
    }
    Err(last_error)
}

fn handshake(stream: &mut TcpStream, protocol: Protocol) -> Result<(Wire, Vec<u8>), String> {
    let deadline = Instant::now() + HANDSHAKE_TIMEOUT;
    let mut initial = Vec::new();

    loop {
        let complete = match protocol {
            Protocol::Qmp => initial.contains(&b'\n'),
            Protocol::Hmp => hmp_complete(&initial).is_some(),
            Protocol::Auto => {
                if looks_like_qmp(&initial) {
                    initial.contains(&b'\n')
                } else if !initial.is_empty() {
                    hmp_complete(&initial).is_some()
                } else {
                    false
                }
            }
        };
        if complete || Instant::now() >= deadline {
            break;
        }

        let mut chunk = [0u8; READ_CHUNK];
        match stream.read(&mut chunk) {
            Ok(0) => return Err("QEMU closed the connection during the handshake".to_string()),
            Ok(read) => initial.extend_from_slice(&chunk[..read]),
            Err(error) if is_timeout(&error) => {}
            Err(error) => return Err(format!("could not read monitor handshake: {error}")),
        }
    }

    if initial.is_empty() {
        return Err(
            "QEMU sent no handshake data; is the monitor listening on this address?".to_string(),
        );
    }

    let wire = match protocol {
        Protocol::Auto => {
            if looks_like_qmp(&initial) {
                Wire::Qmp
            } else {
                Wire::Hmp
            }
        }
        Protocol::Qmp => Wire::Qmp,
        Protocol::Hmp => Wire::Hmp,
    };

    Ok((wire, initial))
}

fn looks_like_qmp(buffer: &[u8]) -> bool {
    buffer
        .iter()
        .find(|byte| !byte.is_ascii_whitespace())
        .is_some_and(|&byte| byte == b'{')
}

fn is_timeout(error: &std::io::Error) -> bool {
    matches!(
        error.kind(),
        ErrorKind::WouldBlock | ErrorKind::TimedOut | ErrorKind::Interrupted
    )
}

fn hmp_complete(buffer: &[u8]) -> Option<usize> {
    let position = rfind_subslice(buffer, HMP_PROMPT)?;
    if buffer[position + HMP_PROMPT.len()..]
        .iter()
        .all(|byte| byte.is_ascii_whitespace())
    {
        Some(position)
    } else {
        None
    }
}

fn rfind_subslice(haystack: &[u8], needle: &[u8]) -> Option<usize> {
    if needle.is_empty() || haystack.len() < needle.len() {
        return None;
    }
    (0..=haystack.len() - needle.len())
        .rev()
        .find(|&index| &haystack[index..index + needle.len()] == needle)
}

fn clean_output(bytes: &[u8]) -> String {
    let text = String::from_utf8_lossy(bytes);
    let text = strip_ansi(&text);
    text.replace("\r\n", "\n")
        .replace('\r', "\n")
        .trim()
        .to_string()
}

fn strip_ansi(text: &str) -> String {
    let mut output = String::with_capacity(text.len());
    let mut chars = text.chars().peekable();
    while let Some(ch) = chars.next() {
        if ch == '\u{1b}' {
            match chars.next() {
                Some('[') => {

                    while let Some(&next) = chars.peek() {
                        chars.next();
                        if ('@'..='~').contains(&next) {
                            break;
                        }
                    }
                }
                Some(']') => {

                    while let Some(next) = chars.next() {
                        if next == '\u{7}' {
                            break;
                        }
                        if next == '\u{1b}' && chars.peek() == Some(&'\\') {
                            chars.next();
                            break;
                        }
                    }
                }
                Some(_) | None => {}
            }
        } else {
            output.push(ch);
        }
    }
    output
}

fn preview_bytes(bytes: &[u8]) -> String {
    let text = String::from_utf8_lossy(bytes);
    let shortened: String = text.chars().take(160).collect();
    format!("{shortened:?}")
}

fn qmp_error_description(error: &Value) -> String {
    let class = error
        .get("class")
        .and_then(Value::as_str)
        .unwrap_or("QMP error");
    let description = error
        .get("desc")
        .and_then(Value::as_str)
        .unwrap_or("no description");
    format!("{class}: {description}")
}

pub fn screendump_path(command: &str) -> Option<String> {
    let command = command.trim();
    let rest = command.strip_prefix("screendump")?;
    if !rest.starts_with(char::is_whitespace) {
        return None;
    }
    parse_first_argument(rest.trim_start())
}

fn parse_first_argument(input: &str) -> Option<String> {
    let mut chars = input.chars();
    let first = chars.next()?;
    match first {
        '"' | '\'' => {
            let quote = first;
            let rest = chars.as_str();
            rest.find(quote).map(|end| rest[..end].to_string())
        }
        _ => input.split_whitespace().next().map(str::to_string),
    }
}

pub fn screendump_command(path: &str) -> String {
    let normalized = path.replace('\\', "/");

    let safe = normalized.replace('"', "'");
    format!("screendump \"{safe}\"")
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::net::TcpListener;

    fn server_read_line(stream: &mut TcpStream) -> Option<String> {
        let mut line = Vec::new();
        let mut byte = [0u8; 1];
        loop {
            match stream.read(&mut byte) {
                Ok(0) | Err(_) => return None,
                Ok(_) => {
                    if byte[0] == b'\n' {
                        break;
                    }
                    if byte[0] != b'\r' {
                        line.push(byte[0]);
                    }
                }
            }
        }
        Some(String::from_utf8_lossy(&line).into_owned())
    }

    #[test]
    fn speaks_hmp() {
        let listener = TcpListener::bind("127.0.0.1:0").unwrap();
        let port = listener.local_addr().unwrap().port();
        let server = thread::spawn(move || {
            let (mut stream, _) = listener.accept().unwrap();
            stream
                .set_read_timeout(Some(Duration::from_secs(4)))
                .unwrap();
            stream
                .write_all(b"QEMU test monitor - type 'help'\r\n(qemu) ")
                .unwrap();
            for _ in 0..2 {
                let Some(line) = server_read_line(&mut stream) else {
                    return;
                };
                let response: &[u8] = if line == "info status" {
                    b"VM status: running\r\n(qemu) "
                } else {
                    b"(qemu) "
                };
                stream.write_all(response).unwrap();
            }
        });

        let (mut monitor, event) =
            Monitor::connect("127.0.0.1", port, Protocol::Auto).expect("HMP handshake");
        match event {
            Event::Connected { protocol, banner } => {
                assert_eq!(protocol, "HMP");
                assert!(banner.contains("QEMU test monitor"));
            }
            _ => panic!("expected Connected event"),
        }

        let status = match monitor.exec("info status") {
            Ok(output) => output,
            Err(error) => panic!("exec failed: {}", error.message()),
        };
        assert_eq!(status, "VM status: running");
        let empty = match monitor.exec("sendkey r") {
            Ok(output) => output,
            Err(error) => panic!("exec failed: {}", error.message()),
        };
        assert!(empty.is_empty());
        drop(monitor);
        server.join().unwrap();
    }

    #[test]
    fn speaks_qmp() {
        let listener = TcpListener::bind("127.0.0.1:0").unwrap();
        let port = listener.local_addr().unwrap().port();
        let server = thread::spawn(move || {
            let (mut stream, _) = listener.accept().unwrap();
            stream
                .set_read_timeout(Some(Duration::from_secs(4)))
                .unwrap();
            stream
                .write_all(
                    b"{\"QMP\":{\"version\":{\"qemu\":{\"major\":9,\"minor\":0,\"micro\":0}},\"capabilities\":[]}}\r\n",
                )
                .unwrap();

            for _ in 0..2 {
                let Some(line) = server_read_line(&mut stream) else {
                    return;
                };
                let request: Value = serde_json::from_str(&line).unwrap();
                let id = request.get("id").cloned().unwrap_or(Value::Null);
                match request.get("execute").and_then(Value::as_str) {
                    Some("qmp_capabilities") => {
                        let response = json!({ "return": {}, "id": id });
                        stream
                            .write_all(format!("{}\r\n", response).as_bytes())
                            .unwrap();
                    }
                    Some("human-monitor-command") => {
                        let response = json!({
                            "return": "VM status: running\r\n",
                            "id": id,
                        });
                        stream
                            .write_all(format!("{}\r\n", response).as_bytes())
                            .unwrap();
                    }
                    other => panic!("unexpected QMP command: {other:?}"),
                }
            }
        });

        let (mut monitor, event) =
            Monitor::connect("127.0.0.1", port, Protocol::Auto).expect("QMP handshake");
        match event {
            Event::Connected { protocol, banner } => {
                assert_eq!(protocol, "QMP");
                assert!(banner.contains("9.0.0"));
            }
            _ => panic!("expected Connected event"),
        }

        let status = match monitor.exec("info status") {
            Ok(output) => output,
            Err(error) => panic!("exec failed: {}", error.message()),
        };
        assert_eq!(status, "VM status: running");
        drop(monitor);
        server.join().unwrap();
    }

    #[test]
    fn extracts_screendump_paths() {
        assert_eq!(
            screendump_path("screendump \"C:/tmp/a b.ppm\"").as_deref(),
            Some("C:/tmp/a b.ppm")
        );
        assert_eq!(
            screendump_path("screendump '/tmp/shot.ppm'").as_deref(),
            Some("/tmp/shot.ppm")
        );
        assert_eq!(
            screendump_path("screendump /tmp/shot.ppm 0").as_deref(),
            Some("/tmp/shot.ppm")
        );
        assert_eq!(screendump_path("mouse_move 1 2"), None);
        assert_eq!(screendump_path("screendumpfoo"), None);
    }

    #[test]
    fn quotes_paths_for_hmp() {
        assert_eq!(
            screendump_command(r"C:\Users\me\shot a.ppm"),
            "screendump \"C:/Users/me/shot a.ppm\""
        );
    }

    #[test]
    fn finds_hmp_prompt() {
        assert_eq!(hmp_complete(b"(qemu) "), Some(0));
        assert_eq!(hmp_complete(b"hello\r\n(qemu) \r\n"), Some(7));
        assert_eq!(hmp_complete(b"(qemu) \r\nmore data"), None);
        assert_eq!(hmp_complete(b"no prompt here"), None);
    }

    #[test]
    fn cleans_output() {
        assert_eq!(clean_output(b"hello\r\nworld\r\n"), "hello\nworld");
        assert_eq!(clean_output(b"\x1b[1mhi\x1b[0m"), "hi");
    }
}
