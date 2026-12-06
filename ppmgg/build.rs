use std::env;

fn main() {
    println!("cargo:rerun-if-changed=serial.ico");

    if env::var("CARGO_CFG_TARGET_OS").as_deref() != Ok("windows") {
        return;
    }

    let mut resource = winresource::WindowsResource::new();
    resource.set_icon("serial.ico");
    resource.set("ProductName", "ppmgg");
    resource.set("FileDescription", "QEMU driver with live preview");
    resource.set("LegalCopyright", "ABNGSLV2 License (c) abndev 2026");
    resource
        .compile()
        .expect("failed to compile Windows resources (is the Windows SDK installed?)");
}
