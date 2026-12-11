use crate::models::Catalog;

// A released Hub must describe its own bundles even on a Mac with a newer checkout.
pub fn load_catalog() -> Result<Catalog, String> {
    serde_json::from_str(include_str!("../../catalog.json"))
        .map_err(|e| format!("Failed to parse catalog.json: {e}"))
}

#[test]
fn catalog_matches_suite() {
    let catalog = load_catalog().unwrap();
    assert_eq!(catalog.plugins.len(), 12);
    for plugin in catalog.plugins {
        assert_eq!(plugin.version, env!("CARGO_PKG_VERSION"));
        assert_eq!(plugin.formats.len(), 2);
        assert_ne!(plugin.formats[0], plugin.formats[1]);
    }
}
