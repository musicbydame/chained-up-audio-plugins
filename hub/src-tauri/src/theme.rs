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

#[cfg(target_os = "macos")]
const ICON_CHROME: &[u8] = include_bytes!("../icons/finish-chrome.png");
#[cfg(target_os = "macos")]
const ICON_FROST: &[u8] = include_bytes!("../icons/finish-frost.png");
#[cfg(target_os = "macos")]
const ICON_LIME: &[u8] = include_bytes!("../icons/finish-lime.png");

/// Updates the running macOS Dock & application switcher icon to match the active finish.
pub fn apply_app_icon(app: &tauri::AppHandle, finish: Finish) {
    #[cfg(target_os = "macos")]
    {
        let png_bytes: &'static [u8] = match finish {
            Finish::Chrome => ICON_CHROME,
            Finish::Frost => ICON_FROST,
            Finish::Lime => ICON_LIME,
        };
        let _ = app.run_on_main_thread(move || {
            use objc2::runtime::AnyObject;
            use objc2::{class, msg_send};

            unsafe {
                let data: *mut AnyObject = msg_send![
                    class!(NSData),
                    dataWithBytes: png_bytes.as_ptr() as *const std::ffi::c_void,
                    length: png_bytes.len()
                ];
                if data.is_null() {
                    return;
                }
                let alloc: *mut AnyObject = msg_send![class!(NSImage), alloc];
                let image: *mut AnyObject = msg_send![alloc, initWithData: data];
                if image.is_null() {
                    return;
                }
                let ns_app: *mut AnyObject = msg_send![class!(NSApplication), sharedApplication];
                if !ns_app.is_null() {
                    let _: () = msg_send![ns_app, setApplicationIconImage: image];
                }
                let _: () = msg_send![image, release];
            }
        });
    }
    #[cfg(not(target_os = "macos"))]
    {
        let _ = (app, finish);
    }
}
