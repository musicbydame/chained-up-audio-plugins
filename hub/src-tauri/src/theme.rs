use std::fs;

use crate::models::Finish;
use crate::paths;

pub fn read_finish() -> Finish {
    let path = paths::finish_file_path();
    if let Ok(content) = fs::read_to_string(&path) {
        if let Some(f) = Finish::parse(&content) {
            return f;
        }
    }
    Finish::Chrome
}

pub fn write_finish(finish: Finish) -> Result<(), String> {
    let path = paths::finish_file_path();
    if let Some(parent) = path.parent() {
        fs::create_dir_all(parent)
            .map_err(|e| format!("Failed to create App Support directory: {e}"))?;
    }
    fs::write(&path, finish.as_str())
        .map_err(|e| format!("Failed to write {}: {e}", path.display()))?;
    Ok(())
}
