use std::path::{Path, PathBuf};

use crate::models::{PluginFormat, SuitePathsInfo};

pub fn home_dir() -> PathBuf {
    dirs::home_dir().unwrap_or_else(|| PathBuf::from("/Users/Shared"))
}

pub fn user_vst3_dir() -> PathBuf {
    home_dir().join("Library/Audio/Plug-Ins/VST3")
}

pub fn user_au_dir() -> PathBuf {
    home_dir().join("Library/Audio/Plug-Ins/Components")
}

pub fn system_vst3_dir() -> PathBuf {
    PathBuf::from("/Library/Audio/Plug-Ins/VST3")
}

pub fn system_au_dir() -> PathBuf {
    PathBuf::from("/Library/Audio/Plug-Ins/Components")
}

pub fn presets_root_dir() -> PathBuf {
    home_dir().join("Library/Audio/Presets/Chained Up Audio")
}

pub fn plugin_presets_dir(product_name: &str) -> PathBuf {
    presets_root_dir().join(product_name)
}

pub fn app_support_dir() -> PathBuf {
    home_dir().join("Library/Application Support/Chained Up Audio")
}

pub fn plugin_updates_dir() -> PathBuf {
    app_support_dir().join("plugin-updates")
}

pub fn license_file_path() -> PathBuf {
    app_support_dir().join("license.cualic")
}

/// Dev signing key lives strictly outside the repository (never committed).
pub fn dev_key_path() -> PathBuf {
    home_dir().join(".config/chained-up-hub-dev/dev.key")
}

/// Bearer token for the activation server's /mint (Dame's Mac only, never committed).
pub fn admin_token_path() -> PathBuf {
    home_dir().join(".config/chained-up-hub-dev/admin.token")
}

/// Every lifetime code ever issued, one JSON line each (beside the private key, never committed).
pub fn issued_licenses_path() -> PathBuf {
    home_dir().join(".config/chained-up-hub-dev/issued-licenses.jsonl")
}

pub fn user_plugin_bundle_path(product_name: &str, format: PluginFormat) -> PathBuf {
    let dir = match format {
        PluginFormat::Vst3 => user_vst3_dir(),
        PluginFormat::Au => user_au_dir(),
    };
    dir.join(format!("{}.{}", product_name, format.extension()))
}

pub fn system_plugin_bundle_path(product_name: &str, format: PluginFormat) -> PathBuf {
    let dir = match format {
        PluginFormat::Vst3 => system_vst3_dir(),
        PluginFormat::Au => system_au_dir(),
    };
    dir.join(format!("{}.{}", product_name, format.extension()))
}

/// True for another company's bundle that happens to share a name (iZotope also ships a Velvet.vst3).
pub fn is_foreign(bundle: &Path) -> bool {
    bundle_id(bundle).is_some_and(|id| !id.starts_with("com.chainedupaudio."))
}

pub fn bundle_id(bundle: &Path) -> Option<String> {
    let info = plist::Value::from_file(bundle.join("Contents/Info.plist")).ok()?;
    Some(info.as_dictionary()?.get("CFBundleIdentifier")?.as_string()?.to_owned())
}

/// Locate plug-in bundles embedded inside Chained Up Audio Hub.app/Contents/Resources/bundles.
pub fn bundled_plugins_dir() -> Option<PathBuf> {
    let exe = std::env::current_exe().ok()?;
    let contents_dir = exe.parent()?.parent()?;
    let bundles = contents_dir.join("Resources/bundles");
    if bundles.is_dir() {
        Some(bundles)
    } else {
        None
    }
}

/// Attempt to locate the chained-up-audio-plugins repository root (for local builds).
pub fn detect_repo_root() -> Option<PathBuf> {
    if let Ok(env_root) = std::env::var("CHAINEDUP_REPO_ROOT") {
        let p = PathBuf::from(env_root);
        if p.join("CMakeLists.txt").exists() {
            return Some(p);
        }
    }

    let mut candidates: Vec<PathBuf> = Vec::new();
    if let Ok(cwd) = std::env::current_dir() {
        candidates.push(cwd.clone());
        if let Some(p) = cwd.parent() {
            candidates.push(p.to_path_buf());
            if let Some(gp) = p.parent() {
                candidates.push(gp.to_path_buf());
            }
        }
    }
    if let Ok(exe) = std::env::current_exe() {
        let mut cur: Option<&Path> = exe.parent();
        for _ in 0..7 {
            if let Some(p) = cur {
                candidates.push(p.to_path_buf());
                cur = p.parent();
            }
        }
    }
    candidates.push(home_dir().join("Projects/chained-up-audio-plugins"));

    for c in candidates {
        if c.join("CMakeLists.txt").exists() && c.join("shared/ChainedUpTheme.cpp").exists() {
            return Some(c);
        }
    }
    None
}

pub fn paths_info() -> SuitePathsInfo {
    SuitePathsInfo {
        vst3_dir: user_vst3_dir().display().to_string(),
        au_dir: user_au_dir().display().to_string(),
        presets_dir: presets_root_dir().display().to_string(),
        app_support_dir: app_support_dir().display().to_string(),
        license_file: license_file_path().display().to_string(),
        repo_root: detect_repo_root().map(|p| p.display().to_string()),
    }
}

#[test]
fn only_other_companies_bundles_are_foreign() {
    let bundle = std::env::temp_dir().join(format!("cua-foreign-test-{}.vst3", std::process::id()));
    std::fs::create_dir_all(bundle.join("Contents")).unwrap();
    assert!(!is_foreign(&bundle)); // an interrupted install of ours has no Info.plist
    for (id, foreign) in [("com.chainedupaudio.velvet", false), ("com.izotope.VST3.DCTLYST", true)] {
        let mut dict = plist::Dictionary::new();
        dict.insert("CFBundleIdentifier".into(), id.into());
        plist::Value::Dictionary(dict).to_file_xml(bundle.join("Contents/Info.plist")).unwrap();
        assert_eq!(is_foreign(&bundle), foreign, "{id}");
    }
    let _ = std::fs::remove_dir_all(&bundle);
}
