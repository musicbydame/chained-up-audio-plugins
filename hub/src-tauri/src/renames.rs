//! Upgrades from a build that shipped a plug-in under another name. The plug-in code never changes,
//! so it identifies the old bundle, and that bundle's file name says which user folders to carry over.

use std::fs;
use std::path::{Path, PathBuf};

use crate::models::{CatalogPlugin, PluginFormat};
use crate::paths;

/// This plug-in's bundle under an earlier name. A copy the user renamed doesn't count: the file name
/// has to match the bundle ID it shipped with.
pub fn earlier_bundle(plugin: &CatalogPlugin, format: PluginFormat, dir: &Path) -> Option<PathBuf> {
    fs::read_dir(dir).ok()?.flatten().map(|e| e.path()).find(|bundle| {
        let name = bundle.file_stem().and_then(|n| n.to_str()).unwrap_or_default();
        bundle.extension().is_some_and(|e| e == format.extension())
            && name != plugin.product_name
            && paths::bundle_id(bundle) == Some(format!("com.chainedupaudio.{}", name.to_lowercase()))
            && has_code(plugin, format, bundle)
    })
}

fn has_code(plugin: &CatalogPlugin, format: PluginFormat, bundle: &Path) -> bool {
    match format {
        PluginFormat::Au => plist::Value::from_file(bundle.join("Contents/Info.plist"))
            .ok()
            .and_then(|v| {
                let au = v.as_dictionary()?.get("AudioComponents")?.as_array()?.first()?;
                Some(au.as_dictionary()?.get("subtype")?.as_string()? == plugin.au_sub_type)
            })
            .unwrap_or(false),
        // JUCE ends the VST3 class ID with the manufacturer and plug-in codes in hex
        PluginFormat::Vst3 => {
            let code = hex::encode_upper(format!("{}{}", plugin.manufacturer, plugin.au_sub_type));
            fs::read_to_string(bundle.join("Contents/Resources/moduleinfo.json"))
                .is_ok_and(|info| info.contains(&code))
        }
    }
}

/// Two bundles with the same plug-in code confuse hosts, so the old one goes once its replacement is
/// in. User files move first: the old bundle is what names their folders.
pub fn replace_earlier_bundle(plugin: &CatalogPlugin, format: PluginFormat) -> Result<(), String> {
    let current = paths::user_plugin_bundle_path(&plugin.product_name, format);
    let Some(bundle) = current.parent().and_then(|dir| earlier_bundle(plugin, format, dir)) else {
        return Ok(());
    };
    let name = bundle.file_stem().and_then(|n| n.to_str()).unwrap_or_default();
    for root in [paths::presets_root_dir(), paths::app_support_dir()] {
        move_files(&root.join(name), &root.join(&plugin.product_name), &name.to_lowercase(), &plugin.id)?;
    }
    fs::remove_dir_all(&bundle).map_err(|e| format!("Failed to remove {}: {e}", bundle.display()))
}

/// Moves every file, swapping the name inside its extension. Never overwrites: a file whose name is
/// taken stays where it was.
fn move_files(from: &Path, to: &Path, old_id: &str, new_id: &str) -> Result<(), String> {
    if !from.is_dir() {
        return Ok(());
    }
    let err = |e: std::io::Error| format!("Failed to move {} to {}: {e}", from.display(), to.display());
    fs::create_dir_all(to).map_err(err)?;
    for entry in fs::read_dir(from).map_err(err)? {
        let path = entry.map_err(err)?.path();
        let Some(file_name) = path.file_name() else { continue };
        let mut target = to.join(file_name);
        if let Some(ext) = path.extension().and_then(|e| e.to_str()) {
            target.set_extension(ext.replace(old_id, new_id));
        }
        if !target.exists() {
            fs::rename(&path, &target).map_err(err)?;
        }
    }
    let _ = fs::remove_dir(from); // only succeeds once empty
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn earlier_bundles_are_found_by_code() {
        let dir = std::env::temp_dir().join(format!("cua-earlier-test-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        let plugin = crate::catalog::load_catalog().unwrap().plugins.remove(0);
        let add = |file: &str, id: &str, code: &str| {
            let contents = dir.join(file).join("Contents");
            fs::create_dir_all(contents.join("Resources")).unwrap();
            let mut au = plist::Dictionary::new();
            au.insert("subtype".into(), code.into());
            let mut dict = plist::Dictionary::new();
            dict.insert("CFBundleIdentifier".into(), format!("com.chainedupaudio.{id}").into());
            dict.insert("AudioComponents".into(), plist::Value::Array(vec![au.into()]));
            plist::Value::Dictionary(dict).to_file_xml(contents.join("Info.plist")).unwrap();
            let cid = hex::encode_upper(format!("Chup{code}"));
            fs::write(contents.join("Resources/moduleinfo.json"), format!("\"CID\": \"ABCDEF01{cid}\"")).unwrap();
        };
        for (format, ext) in [(PluginFormat::Vst3, "vst3"), (PluginFormat::Au, "component")] {
            add(&format!("{}.{ext}", plugin.product_name), &plugin.id, &plugin.au_sub_type); // current
            add(&format!("OTHER.{ext}"), "other", "Othr"); // a different plug-in of ours
            add(&format!("OLD backup.{ext}"), "old", &plugin.au_sub_type); // the user's own copy
            assert_eq!(earlier_bundle(&plugin, format, &dir), None);
            add(&format!("OLD.{ext}"), "old", &plugin.au_sub_type);
            assert_eq!(earlier_bundle(&plugin, format, &dir), Some(dir.join(format!("OLD.{ext}"))));
        }
        let _ = fs::remove_dir_all(&dir);
    }

    #[test]
    fn user_files_move_without_overwriting() {
        let dir = std::env::temp_dir().join(format!("cua-rename-test-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        let (from, to) = (dir.join("OLD"), dir.join("New"));
        fs::create_dir_all(&from).unwrap();
        fs::create_dir_all(&to).unwrap();
        fs::write(from.join("Mine v1.2.oldpreset"), "mine").unwrap();
        fs::write(from.join("Taken.oldpreset"), "old").unwrap();
        fs::write(from.join("library.json"), "lib").unwrap();
        fs::write(to.join("Taken.newpreset"), "new").unwrap();

        move_files(&from, &to, "old", "new").unwrap();

        let read = |p: std::path::PathBuf| fs::read_to_string(p).unwrap();
        assert_eq!(read(to.join("Mine v1.2.newpreset")), "mine");
        assert_eq!(read(to.join("library.json")), "lib");
        assert_eq!(read(to.join("Taken.newpreset")), "new");
        assert_eq!(read(from.join("Taken.oldpreset")), "old");

        fs::remove_file(from.join("Taken.oldpreset")).unwrap();
        move_files(&from, &to, "old", "new").unwrap();
        assert!(!from.exists());
        let _ = fs::remove_dir_all(&dir);
    }
}
