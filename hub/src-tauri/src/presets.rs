use std::fs::{self, File};
use std::io::Write;
use std::path::PathBuf;
use std::process::Command;

use walkdir::WalkDir;
use zip::write::SimpleFileOptions;
use zip::ZipWriter;

use crate::models::{Catalog, FinderTarget, PresetPluginSummary};
use crate::paths;

pub fn count_presets_for_product(product_name: &str) -> usize {
    let dir = paths::plugin_presets_dir(product_name);
    if !dir.exists() {
        return 0;
    }
    WalkDir::new(&dir)
        .into_iter()
        .filter_map(|e| e.ok())
        .filter(|e| e.file_type().is_file())
        .filter(|e| {
            e.path()
                .extension()
                .and_then(|ext| ext.to_str())
                .map(|ext| matches!(ext.to_ascii_lowercase().as_str(), "xml" | "cua" | "preset"))
                .unwrap_or(false)
        })
        .count()
}

pub fn list_presets_summary(catalog: &Catalog) -> Vec<PresetPluginSummary> {
    catalog
        .plugins
        .iter()
        .map(|p| {
            let dir = paths::plugin_presets_dir(&p.product_name);
            let exists = dir.exists();
            let mut files = Vec::new();
            if exists {
                for entry in WalkDir::new(&dir).into_iter().filter_map(|e| e.ok()) {
                    if entry.file_type().is_file() {
                        if let Ok(rel) = entry.path().strip_prefix(&dir) {
                            let s = rel.display().to_string();
                            if !s.starts_with('.') {
                                files.push(s);
                            }
                        }
                    }
                }
                files.sort();
            }
            PresetPluginSummary {
                plugin_id: p.id.clone(),
                product_name: p.product_name.clone(),
                supports_presets: p.supports_presets,
                folder_path: dir.display().to_string(),
                folder_exists: exists,
                preset_files: files,
            }
        })
        .collect()
}

pub fn reveal_in_finder(target: FinderTarget) -> Result<(), String> {
    let path: PathBuf = match target {
        FinderTarget::Vst3Dir => paths::user_vst3_dir(),
        FinderTarget::AuDir => paths::user_au_dir(),
        FinderTarget::PresetsDir => paths::presets_root_dir(),
        FinderTarget::AppSupportDir => paths::app_support_dir(),
        FinderTarget::PluginPresets { product_name } => paths::plugin_presets_dir(&product_name),
        FinderTarget::Path { path } => PathBuf::from(path),
    };

    if !path.exists() {
        // Create user presets/app-support directories on demand when revealing folders
        let is_file = path.extension().is_some();
        if !is_file {
            fs::create_dir_all(&path)
                .map_err(|e| format!("Failed to create {}: {e}", path.display()))?;
        } else {
            return Err(format!("Path does not exist: {}", path.display()));
        }
    }

    let mut cmd = Command::new("/usr/bin/open");
    if path.is_file()
        || path
            .extension()
            .and_then(|e| e.to_str())
            .map(|e| e == "vst3" || e == "component")
            .unwrap_or(false)
    {
        cmd.arg("-R").arg(&path);
    } else {
        cmd.arg(&path);
    }

    cmd.status()
        .map_err(|e| format!("Failed to open Finder: {e}"))?;
    Ok(())
}

pub fn export_presets_zip(
    catalog: &Catalog,
    plugin_id: Option<&str>,
    dest_path: &str,
) -> Result<String, String> {
    let root = match plugin_id {
        Some(id) => {
            let p = catalog
                .plugins
                .iter()
                .find(|p| p.id == id)
                .ok_or_else(|| format!("Unknown plugin id: {id}"))?;
            paths::plugin_presets_dir(&p.product_name)
        }
        None => paths::presets_root_dir(),
    };

    if !root.exists() {
        return Err(format!("No presets folder exists yet at {}", root.display()));
    }

    let out_file = File::create(dest_path)
        .map_err(|e| format!("Failed to create zip at {dest_path}: {e}"))?;
    let mut zip = ZipWriter::new(out_file);
    let opts = SimpleFileOptions::default().compression_method(zip::CompressionMethod::Deflated);

    let mut count = 0usize;
    for entry in WalkDir::new(&root).into_iter().filter_map(|e| e.ok()) {
        if entry.file_type().is_file() {
            let rel = entry
                .path()
                .strip_prefix(&root)
                .map_err(|e| format!("Path strip error: {e}"))?;
            let name = rel.to_string_lossy().to_string();
            if name.ends_with(".DS_Store") {
                continue;
            }
            let bytes = fs::read(entry.path())
                .map_err(|e| format!("Read {}: {e}", entry.path().display()))?;
            zip.start_file(name, opts)
                .map_err(|e| format!("Zip start_file: {e}"))?;
            zip.write_all(&bytes)
                .map_err(|e| format!("Zip write: {e}"))?;
            count += 1;
        }
    }

    zip.finish().map_err(|e| format!("Zip finish: {e}"))?;
    Ok(format!("Exported {count} preset file(s) to {dest_path}"))
}
