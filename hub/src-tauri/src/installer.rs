use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

use crate::diagnostics;
use crate::models::{Catalog, CatalogPlugin, InstallResult, InstallSource, PluginFormat};
use crate::paths;
use crate::renames;
use crate::scanner;

fn copy_dir_recursive(src: &Path, dst: &Path) -> Result<(), String> {
    fs::create_dir_all(dst).map_err(|e| format!("Failed to create {}: {e}", dst.display()))?;
    for entry in fs::read_dir(src).map_err(|e| format!("Failed to read {}: {e}", src.display()))? {
        let entry = entry.map_err(|e| format!("Dir entry error: {e}"))?;
        let file_type = entry
            .file_type()
            .map_err(|e| format!("File type error: {e}"))?;
        let src_path = entry.path();
        let dst_path = dst.join(entry.file_name());

        if file_type.is_symlink() {
            let link_target = fs::read_link(&src_path)
                .map_err(|e| format!("Read symlink {}: {e}", src_path.display()))?;
            #[cfg(unix)]
            std::os::unix::fs::symlink(&link_target, &dst_path)
                .map_err(|e| format!("Create symlink {}: {e}", dst_path.display()))?;
        } else if file_type.is_dir() {
            copy_dir_recursive(&src_path, &dst_path)?;
        } else {
            fs::copy(&src_path, &dst_path).map_err(|e| {
                format!(
                    "Failed to copy {} -> {}: {e}",
                    src_path.display(),
                    dst_path.display()
                )
            })?;
            if let Ok(meta) = fs::metadata(&src_path) {
                let _ = fs::set_permissions(&dst_path, meta.permissions());
            }
        }
    }
    Ok(())
}

/// Atomically install a macOS bundle (.vst3 or .component) by staging into a temp directory
/// in the same parent folder, removing any prior bundle, then renaming into place.
fn atomic_install_bundle(src_bundle: &Path, dst_bundle: &Path) -> Result<(), String> {
    if !src_bundle.exists() {
        return Err(format!("Source bundle not found: {}", src_bundle.display()));
    }
    let parent = dst_bundle
        .parent()
        .ok_or_else(|| "Invalid destination bundle path".to_string())?;
    fs::create_dir_all(parent)
        .map_err(|e| format!("Failed to create {}: {e}", parent.display()))?;

    let tmp_name = format!(
        ".cua-staging-{}-{}",
        dst_bundle
            .file_name()
            .and_then(|n| n.to_str())
            .unwrap_or("bundle"),
        std::process::id()
    );
    let staging_path = parent.join(tmp_name);
    if staging_path.exists() {
        let _ = fs::remove_dir_all(&staging_path);
    }

    if let Err(e) = copy_dir_recursive(src_bundle, &staging_path) {
        let _ = fs::remove_dir_all(&staging_path);
        return Err(e);
    }

    // Strip macOS quarantine attribute if present (ignore errors when absent)
    let _ = Command::new("/usr/bin/xattr")
        .args(["-dr", "com.apple.quarantine"])
        .arg(&staging_path)
        .output();

    if dst_bundle.exists() {
        fs::remove_dir_all(dst_bundle)
            .map_err(|e| format!("Failed to replace existing {}: {e}", dst_bundle.display()))?;
    }

    fs::rename(&staging_path, dst_bundle).map_err(|e| {
        let _ = fs::remove_dir_all(&staging_path);
        format!("Failed to finalize {}: {e}", dst_bundle.display())
    })?;

    Ok(())
}

pub fn refresh_au_cache() -> Result<(), String> {
    // killall returns non-zero if AudioComponentRegistrar isn't currently running; that's fine.
    let _ = Command::new("/usr/bin/killall")
        .args(["-9", "AudioComponentRegistrar"])
        .output();
    Ok(())
}

fn resolve_custom_bundle(custom_path: &Path, product_name: &str, format: PluginFormat) -> Option<PathBuf> {
    let ext = format.extension();
    if custom_path
        .extension()
        .and_then(|e| e.to_str())
        .map(|e| e.eq_ignore_ascii_case(ext))
        .unwrap_or(false)
    {
        return Some(custom_path.to_path_buf());
    }
    let expected = custom_path.join(format!("{product_name}.{ext}"));
    if expected.exists() {
        return Some(expected);
    }
    None
}

pub fn install_plugin(
    catalog: &Catalog,
    plugin: &CatalogPlugin,
    formats: &[PluginFormat],
    source: &InstallSource,
) -> Result<InstallResult, String> {
    if formats.is_empty() {
        return Err("Select at least one format (VST3 or AU) to install.".to_string());
    }

    // In local dev (repo present), auto-build any missing format from source.
    if matches!(source, InstallSource::LocalBuild) && paths::detect_repo_root().is_some() {
        let missing_any = formats
            .iter()
            .any(|&fmt| scanner::find_local_build_bundle(catalog, plugin, fmt).is_none());
        if missing_any {
            let report = diagnostics::build_plugin_local(catalog, Some(&plugin.id))?;
            if !report.succeeded {
                return Err(format!(
                    "Auto-build failed for {} (exit {}).",
                    plugin.product_name, report.exit_code
                ));
            }
        }
    }

    let mut installed_formats = Vec::new();
    let mut touched_au = false;

    for &fmt in formats {
        let src_bundle = match source {
            InstallSource::LocalBuild => scanner::find_local_build_bundle(catalog, plugin, fmt)
                .ok_or_else(|| {
                    format!(
                        "{} ({}) bundle is not available in Chained Up Audio Hub.",
                        plugin.product_name,
                        fmt.label()
                    )
                })?,
            InstallSource::CustomPath { path } => {
                let p = PathBuf::from(path);
                resolve_custom_bundle(&p, &plugin.product_name, fmt).ok_or_else(|| {
                    format!(
                        "Could not find {}.{} in {}",
                        plugin.product_name,
                        fmt.extension(),
                        p.display()
                    )
                })?
            }
        };

        let dst_bundle = paths::user_plugin_bundle_path(&plugin.product_name, fmt);
        if paths::is_foreign(&dst_bundle) {
            return Err(format!(
                "Another company's plug-in is already at {}. Move it, then install again.",
                dst_bundle.display()
            ));
        }
        atomic_install_bundle(&src_bundle, &dst_bundle)?;
        renames::replace_earlier_bundle(plugin, fmt)?;
        installed_formats.push(fmt);
        if fmt == PluginFormat::Au {
            touched_au = true;
        }
    }

    if touched_au {
        let _ = refresh_au_cache();
    }

    let fmt_labels: Vec<&str> = installed_formats.iter().map(|f| f.label()).collect();
    Ok(InstallResult {
        plugin_id: plugin.id.clone(),
        installed_formats,
        au_cache_refreshed: touched_au,
        message: format!(
            "Installed {} ({}) to user Plug-Ins.",
            plugin.product_name,
            fmt_labels.join(" + ")
        ),
    })
}

pub fn uninstall_plugin(plugin: &CatalogPlugin, formats: &[PluginFormat]) -> Result<(), String> {
    if formats.is_empty() {
        return Err("Select at least one format to uninstall.".to_string());
    }
    let mut touched_au = false;
    for &fmt in formats {
        while let Some(dst) = scanner::find_installed(plugin, fmt, paths::user_plugin_bundle_path) {
            fs::remove_dir_all(&dst)
                .map_err(|e| format!("Failed to remove {}: {e}", dst.display()))?;
            if fmt == PluginFormat::Au {
                touched_au = true;
            }
        }
    }
    if touched_au {
        let _ = refresh_au_cache();
    }
    Ok(())
}
