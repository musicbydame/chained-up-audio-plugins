//! Plug-in updates published between Hub releases (tools/publish-plugin.sh). Each one is downloaded
//! beside the Hub's own bundles and used instead of them while it is newer.

use std::collections::HashMap;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

use base64::{engine::general_purpose::STANDARD, Engine};
use minisign_verify::{PublicKey, Signature};

use crate::models::{CatalogPlugin, PluginFormat};
use crate::{paths, scanner};

const FEED: &str = "https://github.com/musicbydame/chained-up-audio-plugins/releases/download/plugins";

#[derive(serde::Deserialize)]
struct Release {
    version: String,
    signature: String,
}

/// The downloaded update newer than what this Hub ships, as (version, folder holding both formats).
pub fn downloaded(dir: &Path, plugin_id: &str) -> Option<(String, PathBuf)> {
    let mut best: Option<(String, PathBuf)> = None;
    for entry in fs::read_dir(dir).ok()?.flatten() {
        let name = entry.file_name().to_string_lossy().into_owned();
        let Some(version) = name.strip_prefix(plugin_id).and_then(|v| v.strip_prefix('-')) else { continue };
        let floor = best.as_ref().map_or(env!("CARGO_PKG_VERSION"), |(v, _)| v.as_str());
        if scanner::is_newer_version(floor, version) {
            best = Some((version.to_owned(), entry.path()));
        }
    }
    best
}

/// Downloads every plug-in newer than `plugins` lists. Returns how many are new.
pub fn fetch(plugins: &[CatalogPlugin]) -> Result<usize, String> {
    let conf: serde_json::Value = serde_json::from_str(include_str!("../tauri.conf.json")).map_err(|e| e.to_string())?;
    let key = conf["plugins"]["updater"]["pubkey"].as_str().ok_or("The Hub has no update key.")?;
    fetch_from(FEED, key, &paths::plugin_updates_dir(), plugins)
}

fn fetch_from(feed: &str, key: &str, dir: &Path, plugins: &[CatalogPlugin]) -> Result<usize, String> {
    // drop updates this Hub has caught up with, and interrupted downloads
    let keep: Vec<PathBuf> = plugins.iter().filter_map(|p| Some(downloaded(dir, &p.id)?.1)).collect();
    for entry in fs::read_dir(dir).into_iter().flatten().flatten() {
        if !keep.contains(&entry.path()) {
            let _ = fs::remove_dir_all(entry.path());
        }
    }

    let list = match curl(&format!("{feed}/plugins.json")) {
        Err(e) if e.contains("error: 404") => return Ok(0), // nothing published yet
        list => list?,
    };
    let releases: HashMap<String, Release> =
        serde_json::from_slice(&list).map_err(|e| format!("Unreadable plug-in update list: {e}"))?;

    let (mut count, mut failed) = (0, None);
    for plugin in plugins {
        let Some(release) = releases.get(&plugin.id) else { continue };
        if !scanner::is_newer_version(&plugin.version, &release.version) {
            continue;
        }
        match download(feed, key, dir, plugin, release) {
            Ok(()) => count += 1,
            Err(e) => failed = Some(format!("{}: {e}", plugin.product_name)),
        }
    }
    match failed {
        Some(e) if count == 0 => Err(e),
        _ => Ok(count),
    }
}

fn download(feed: &str, key: &str, dir: &Path, plugin: &CatalogPlugin, release: &Release) -> Result<(), String> {
    let version = &release.version;
    if !version.chars().all(|c| c.is_ascii_digit() || c == '.') {
        return Err("bad version".into()); // it becomes a folder name
    }
    let name = format!("{}-{version}", plugin.id);
    let archive = curl(&format!("{feed}/{name}.tar.gz"))?;
    verify(key, &release.signature, &archive)?;

    let staging = dir.join(format!(".{name}"));
    let _ = fs::remove_dir_all(&staging);
    let result = unpack(&archive, &staging, plugin, version)
        .and_then(|()| fs::rename(&staging, dir.join(&name)).map_err(|e| e.to_string()));
    if result.is_err() {
        let _ = fs::remove_dir_all(&staging);
    }
    result
}

fn verify(key: &str, signature: &str, archive: &[u8]) -> Result<(), String> {
    let text = |s: &str| STANDARD.decode(s).ok().and_then(|b| String::from_utf8(b).ok()).ok_or("unreadable signature");
    let key = PublicKey::decode(&text(key)?).map_err(|e| e.to_string())?;
    let signature = Signature::decode(&text(signature)?).map_err(|e| e.to_string())?;
    key.verify(archive, &signature, false).map_err(|_| "the download's signature is wrong".to_string())
}

fn unpack(archive: &[u8], to: &Path, plugin: &CatalogPlugin, version: &str) -> Result<(), String> {
    fs::create_dir_all(to).map_err(|e| e.to_string())?;
    let file = to.join("update.tar.gz");
    fs::write(&file, archive).map_err(|e| e.to_string())?;
    let tar = Command::new("/usr/bin/tar").arg("-xzf").arg(&file).arg("-C").arg(to).output().map_err(|e| e.to_string())?;
    if !tar.status.success() {
        return Err(String::from_utf8_lossy(&tar.stderr).trim().to_owned());
    }
    fs::remove_file(&file).map_err(|e| e.to_string())?;
    // the list isn't signed: make sure the archive is the plug-in and version it claims
    for format in [PluginFormat::Vst3, PluginFormat::Au] {
        let bundle = to.join(format!("{}.{}", plugin.product_name, format.extension()));
        if paths::bundle_id(&bundle).as_deref() != Some(&plugin.bundle_id)
            || scanner::read_bundle_versions(&bundle).0.as_deref() != Some(version)
        {
            return Err(format!("the download has no {} {version}", format.label()));
        }
    }
    Ok(())
}

fn curl(url: &str) -> Result<Vec<u8>, String> {
    let out = Command::new("/usr/bin/curl")
        .args(["-fsSL", "--connect-timeout", "20", "--max-time", "600", url])
        .output()
        .map_err(|e| format!("Failed to run curl: {e}"))?;
    if out.status.success() {
        Ok(out.stdout)
    } else {
        Err(String::from_utf8_lossy(&out.stderr).trim().to_owned())
    }
}

#[test]
fn downloads_only_signed_newer_plugins() {
    // recoil-9.9.9.tar.gz holds two bundles with only an Info.plist, signed with a throwaway key
    let fixtures = Path::new(env!("CARGO_MANIFEST_DIR")).join("testdata/plugin-updates");
    let key = fs::read_to_string(fixtures.join("key.pub")).unwrap();
    let list = fs::read_to_string(fixtures.join("plugins.json")).unwrap();
    let root = std::env::temp_dir().join(format!("cua-updates-test-{}", std::process::id()));
    let (feed_dir, dir) = (root.join("feed"), root.join("updates"));
    fs::create_dir_all(&feed_dir).unwrap();
    fs::create_dir_all(dir.join("recoil-0.0.1")).unwrap(); // older than this Hub
    let feed = format!("file://{}", feed_dir.display());
    let archive = fs::read(fixtures.join("recoil-9.9.9.tar.gz")).unwrap();
    let mut plugins = crate::catalog::embedded().unwrap().plugins;
    let run = |plugins: &[CatalogPlugin]| fetch_from(&feed, key.trim(), &dir, plugins);

    // a changed archive, then a genuine one listed under another version
    fs::write(feed_dir.join("plugins.json"), &list).unwrap();
    let mut changed = archive.clone();
    changed[20] ^= 1;
    fs::write(feed_dir.join("recoil-9.9.9.tar.gz"), changed).unwrap();
    assert!(run(&plugins).unwrap_err().contains("signature"));
    fs::write(feed_dir.join("plugins.json"), list.replace("9.9.9", "9.9.10")).unwrap();
    fs::write(feed_dir.join("recoil-9.9.10.tar.gz"), &archive).unwrap();
    assert!(run(&plugins).unwrap_err().contains("no VST3 9.9.10"));
    assert_eq!(fs::read_dir(&dir).unwrap().count(), 0, "nothing rejected or outdated is kept");

    fs::write(feed_dir.join("plugins.json"), &list).unwrap();
    fs::write(feed_dir.join("recoil-9.9.9.tar.gz"), &archive).unwrap();
    assert_eq!(run(&plugins), Ok(1));
    let (version, folder) = downloaded(&dir, "recoil").unwrap();
    assert_eq!(version, "9.9.9");
    assert!(folder.join("Recoil.vst3").is_dir() && folder.join("Recoil.component").is_dir());
    assert!(downloaded(&dir, "stash").is_none());

    plugins.iter_mut().find(|p| p.id == "recoil").unwrap().version = version;
    assert_eq!(run(&plugins), Ok(0), "not downloaded twice");
    assert!(folder.is_dir());
    let _ = fs::remove_dir_all(&root);
}
