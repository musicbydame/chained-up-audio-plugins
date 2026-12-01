use std::path::{Path, PathBuf};

use crate::models::{Catalog, CatalogPlugin, InstalledFormatInfo, PluginFormat};
use crate::paths;

fn read_bundle_versions(bundle_path: &Path) -> (Option<String>, Option<String>) {
    let plist_path = bundle_path.join("Contents/Info.plist");
    if !plist_path.exists() {
        return (None, None);
    }
    let Ok(val) = plist::Value::from_file(&plist_path) else {
        return (None, None);
    };
    let Some(dict) = val.as_dictionary() else {
        return (None, None);
    };
    let short = dict
        .get("CFBundleShortVersionString")
        .and_then(|v| v.as_string())
        .map(|s| s.to_string());
    let build = dict
        .get("CFBundleVersion")
        .and_then(|v| v.as_string())
        .map(|s| s.to_string());
    (short, build)
}

pub fn find_local_build_bundle(
    catalog: &Catalog,
    plugin: &CatalogPlugin,
    format: PluginFormat,
) -> Option<PathBuf> {
    let bundle_name = format!("{}.{}", plugin.product_name, format.extension());

    // 1. Prefer plug-in bundles embedded inside Chained Up Audio Hub.app/Contents/Resources/bundles/
    if let Some(bundled_dir) = paths::bundled_plugins_dir() {
        let bundled = bundled_dir.join(&bundle_name);
        if bundled.exists() {
            return Some(bundled);
        }
    }

    // 2. Fall back to local CMake build output during development.
    let repo = paths::detect_repo_root()?;
    let subpath = match format {
        PluginFormat::Au => plugin
            .au_build_artifact_subpath
            .as_deref()
            .unwrap_or(&plugin.build_artifact_subpath),
        PluginFormat::Vst3 => &plugin.build_artifact_subpath,
    };
    let folder = match format {
        PluginFormat::Vst3 => "VST3",
        PluginFormat::Au => "AU",
    };

    let candidate_build_dirs = [
        repo.join(&catalog.default_build_dir),
        repo.join("build/release"),
        repo.join("build"),
    ];

    for bdir in candidate_build_dirs {
        let p = bdir.join(subpath).join(folder).join(&bundle_name);
        if p.exists() {
            return Some(p);
        }
    }
    None
}

pub fn scan_plugin_format(
    catalog: &Catalog,
    plugin: &CatalogPlugin,
    format: PluginFormat,
) -> InstalledFormatInfo {
    let user_path = paths::user_plugin_bundle_path(&plugin.product_name, format);
    let installed = user_path.exists();
    let (version, build_version) = if installed {
        read_bundle_versions(&user_path)
    } else {
        (None, None)
    };

    let sys_path = paths::system_plugin_bundle_path(&plugin.product_name, format);
    let system_conflict = sys_path.exists();

    let local_build = find_local_build_bundle(catalog, plugin, format);

    InstalledFormatInfo {
        format,
        installed,
        path: if installed {
            Some(user_path.display().to_string())
        } else {
            None
        },
        version,
        build_version,
        system_conflict,
        system_conflict_path: if system_conflict {
            Some(sys_path.display().to_string())
        } else {
            None
        },
        local_build_available: local_build.is_some(),
        local_build_path: local_build.map(|p| p.display().to_string()),
    }
}

/// Simple semver comparison: returns true if `latest` is strictly newer than `installed`.
pub fn is_newer_version(installed: &str, latest: &str) -> bool {
    let parse = |s: &str| -> Vec<u64> {
        s.trim()
            .trim_start_matches('v')
            .split('.')
            .map(|part| {
                part.chars()
                    .take_while(|c| c.is_ascii_digit())
                    .collect::<String>()
                    .parse::<u64>()
                    .unwrap_or(0)
            })
            .collect()
    };
    let a = parse(installed);
    let b = parse(latest);
    let len = a.len().max(b.len());
    for i in 0..len {
        let va = *a.get(i).unwrap_or(&0);
        let vb = *b.get(i).unwrap_or(&0);
        if vb > va {
            return true;
        }
        if vb < va {
            return false;
        }
    }
    false
}
