mod app;
mod keys;
mod qemu;
mod screenshot;
mod script;

use qemu::Protocol;

pub struct Cli {
    pub host: String,
    pub port: u16,
    pub protocol: Protocol,
    pub connect: bool,
    pub run: bool,
    pub dump: Option<String>,
}

impl Cli {
    fn parse() -> Result<Option<Self>, String> {
        let mut host = String::from("127.0.0.1");
        let mut port = 4444u16;
        let mut protocol = Protocol::Auto;
        let mut connect = false;
        let mut no_connect = false;
        let mut run = false;
        let mut dump = None;
        let mut positional = Vec::new();

        let mut args = std::env::args().skip(1);
        while let Some(arg) = args.next() {
            match arg.as_str() {
                "--help" | "-h" | "-?" => return Ok(None),
                "--host" => {
                    host = args
                        .next()
                        .ok_or_else(|| "--host needs a value".to_string())?;
                }
                "--port" | "-p" => {
                    let value = args
                        .next()
                        .ok_or_else(|| "--port needs a value".to_string())?;
                    port = value
                        .parse()
                        .map_err(|_| format!("invalid port '{value}'"))?;
                }
                "--proto" | "--protocol" => {
                    let value = args
                        .next()
                        .ok_or_else(|| "--proto needs a value".to_string())?;
                    protocol = Protocol::parse(&value).ok_or_else(|| {
                        format!("unknown protocol '{value}' (use auto, hmp or qmp)")
                    })?;
                }
                "--dump" => {
                    dump = Some(
                        args.next()
                            .ok_or_else(|| "--dump needs a path".to_string())?,
                    );
                }
                "--connect" => connect = true,
                "--no-connect" => no_connect = true,
                "--run" => {
                    run = true;
                    connect = true;
                }
                _ if arg.starts_with('-') => {
                    return Err(format!("unknown option '{arg}'"));
                }
                _ => positional.push(arg),
            }
        }

        if port == 0 {
            return Err("port must be between 1 and 65535".to_string());
        }

        match positional.len() {
            0 => {}
            1 => {
                let value = &positional[0];
                if let Ok(value_port) = value.parse::<u16>() {
                    port = value_port;
                    connect = true;
                } else if let Some((pos_host, pos_port)) = value.rsplit_once(':') {
                    port = pos_port
                        .parse()
                        .map_err(|_| format!("invalid port in '{value}'"))?;
                    if pos_host.is_empty() {
                        return Err(format!("invalid address '{value}'"));
                    }
                    host = pos_host.to_string();
                    connect = true;
                } else {
                    host = value.clone();
                    connect = true;
                }
            }
            2 => {
                host = positional[0].clone();
                port = positional[1]
                    .parse()
                    .map_err(|_| format!("invalid port '{}'", positional[1]))?;
                connect = true;
            }
            _ => return Err("too many positional arguments".to_string()),
        }

        if no_connect {
            connect = false;
            run = false;
        }

        Ok(Some(Self {
            host,
            port,
            protocol,
            connect,
            run,
            dump,
        }))
    }
}

fn usage() -> &'static str {
    r#"ppmgg - universal QEMU monitor driver with a live preview

USAGE:
    ppmgg [OPTIONS] [HOST[:PORT]] [PORT]

The positional forms are convenience shorthands that connect immediately:
    ppmgg 4444                  connect to 127.0.0.1:4444 (like the Node script)
    ppmgg 10.0.0.5:4444         connect to a remote monitor
    ppmgg 10.0.0.5 4444         same as above

OPTIONS:
    --host <HOST>               monitor host (default: 127.0.0.1)
    --port <PORT>               monitor TCP port (default: 4444)
    --proto <auto|hmp|qmp>      monitor protocol (default: auto-detect)
    --dump <PATH>               host-side path used for preview screenshots
    --connect                   connect on startup
    --run                       connect and run the default macro on connect
    --no-connect                do not auto-connect from positional arguments
    -h, --help                  show this help

QEMU SIDE:
    HMP: qemu-system-x86_64 ... -monitor tcp:127.0.0.1:4444,server,nowait
    QMP: qemu-system-x86_64 ... -qmp tcp:127.0.0.1:4444,server,nowait

The monitor socket gives full control of the VM. Bind it to localhost unless
you really know what you are doing."#
}

fn load_window_icon() -> Option<eframe::egui::IconData> {
    let bytes = include_bytes!("../serial.ico");
    let decoded = image::load_from_memory_with_format(bytes, image::ImageFormat::Ico).ok()?;
    let rgba = decoded.to_rgba8();
    let (width, height) = rgba.dimensions();
    Some(eframe::egui::IconData {
        rgba: rgba.into_raw(),
        width,
        height,
    })
}

fn main() -> eframe::Result {
    let cli = match Cli::parse() {
        Ok(Some(cli)) => cli,
        Ok(None) => {
            println!("{}", usage());
            return Ok(());
        }
        Err(message) => {
            eprintln!("ppmgg: {message}\n\n{}", usage());
            std::process::exit(2);
        }
    };

    let mut viewport = eframe::egui::ViewportBuilder::default()
        .with_inner_size([1200.0, 780.0])
        .with_min_inner_size([700.0, 480.0])
        .with_maximized(true)
        .with_title("ppmgg - QEMU driver");

    match load_window_icon() {
        Some(icon) => viewport = viewport.with_icon(std::sync::Arc::new(icon)),
        None => eprintln!("ppmgg: warning: could not decode serial.ico for the window icon"),
    }

    let options = eframe::NativeOptions {
        viewport,
        ..Default::default()
    };

    eframe::run_native(
        "ppmgg",
        options,
        Box::new(move |cc| Ok(Box::new(app::App::new(cc, cli)))),
    )
}
