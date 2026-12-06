use std::path::Path;

#[derive(Clone)]
pub struct DecodedImage {
    pub width: usize,
    pub height: usize,
    pub rgba: Vec<u8>,
}

impl std::fmt::Debug for DecodedImage {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("DecodedImage")
            .field("width", &self.width)
            .field("height", &self.height)
            .field("bytes", &self.rgba.len())
            .finish()
    }
}

pub fn load(path: &str) -> Result<DecodedImage, String> {
    let path_ref = Path::new(path);
    if !path_ref.exists() {
        return Err(format!(
            "screenshot file '{}' does not exist yet (this path is resolved on the host running QEMU)",
            path_ref.display()
        ));
    }

    let reader = image::ImageReader::open(path_ref)
        .map_err(|err| format!("could not open '{}': {err}", path_ref.display()))?
        .with_guessed_format()
        .map_err(|err| {
            format!(
                "could not detect image format of '{}': {err}",
                path_ref.display()
            )
        })?;
    let decoded = reader
        .decode()
        .map_err(|err| format!("could not decode '{}': {err}", path_ref.display()))?;
    let rgba = decoded.to_rgba8();
    let (width, height) = rgba.dimensions();

    Ok(DecodedImage {
        width: width as usize,
        height: height as usize,
        rgba: rgba.into_raw(),
    })
}
