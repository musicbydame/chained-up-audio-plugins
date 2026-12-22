use crate::models::Catalog;
use crate::{paths, updates};

// A released Hub must describe its own bundles even on a Mac with a newer checkout.
pub fn embedded() -> Result<Catalog, String> {
    serde_json::from_str(include_str!("../../catalog.json"))
        .map_err(|e| format!("Failed to parse catalog.json: {e}"))
}

/// The Hub's plug-ins, at the version of any newer update it has downloaded.
pub fn load_catalog() -> Result<Catalog, String> {
    let mut catalog = embedded()?;
    for plugin in &mut catalog.plugins {
        if let Some((version, _)) = updates::downloaded(&paths::plugin_updates_dir(), &plugin.id) {
            plugin.version = version;
        }
    }
    Ok(catalog)
}

#[test]
fn catalog_matches_suite() {
    let catalog = embedded().unwrap();
    assert_eq!(catalog.plugins.len(), 7);
    for plugin in catalog.plugins {
        assert_eq!(plugin.version, env!("CARGO_PKG_VERSION"));
        assert_eq!(plugin.formats.len(), 2);
        assert_ne!(plugin.formats[0], plugin.formats[1]);
    }
}
