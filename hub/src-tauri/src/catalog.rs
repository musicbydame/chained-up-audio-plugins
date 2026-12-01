use std::fs;

use crate::models::Catalog;
use crate::paths;

const EMBEDDED_CATALOG: &str = include_str!("../../catalog.json");

/// Load the plugin catalog dynamically.
/// Prefers `<repo>/hub/catalog.json` during local development so edits take effect immediately,
/// and falls back to the embedded copy bundled at build time.
pub fn load_catalog() -> Result<Catalog, String> {
    if let Some(repo) = paths::detect_repo_root() {
        let disk_catalog = repo.join("hub/catalog.json");
        if disk_catalog.exists() {
            if let Ok(raw) = fs::read_to_string(&disk_catalog) {
                if let Ok(parsed) = serde_json::from_str::<Catalog>(&raw) {
                    return Ok(parsed);
                }
            }
        }
    }

    serde_json::from_str::<Catalog>(EMBEDDED_CATALOG)
        .map_err(|e| format!("Failed to parse catalog.json: {e}"))
}
