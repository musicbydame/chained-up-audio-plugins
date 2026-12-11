use serde::{Deserialize, Serialize};

fn suite_version() -> String {
    env!("CARGO_PKG_VERSION").to_owned()
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum Finish {
    Chrome,
    Frost,
    Lime,
}

impl Finish {
    pub fn as_str(&self) -> &'static str {
        match self {
            Finish::Chrome => "chrome",
            Finish::Frost => "frost",
            Finish::Lime => "lime",
        }
    }

    pub fn parse(s: &str) -> Option<Self> {
        let trimmed = s.trim().to_ascii_lowercase();
        if trimmed.starts_with("chrome") {
            Some(Finish::Chrome)
        } else if trimmed.starts_with("frost") {
            Some(Finish::Frost)
        } else if trimmed.starts_with("lime") {
            Some(Finish::Lime)
        } else {
            None
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum PluginFormat {
    Vst3,
    Au,
}

impl PluginFormat {
    pub fn extension(&self) -> &'static str {
        match self {
            PluginFormat::Vst3 => "vst3",
            PluginFormat::Au => "component",
        }
    }

    pub fn label(&self) -> &'static str {
        match self {
            PluginFormat::Vst3 => "VST3",
            PluginFormat::Au => "AU",
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum EntitlementTier {
    Owned,
    Trial,
    Expired,
    Locked,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct Catalog {
    pub schema_version: u32,
    pub suite_name: String,
    pub manufacturer: String,
    pub manufacturer_code: String,
    pub default_build_dir: String,
    pub plugins: Vec<CatalogPlugin>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct CatalogPlugin {
    pub id: String,
    pub license_product_id: String,
    pub product_name: String,
    pub bundle_id: String,
    pub au_type: String,
    pub au_sub_type: String,
    pub manufacturer: String,
    #[serde(skip_deserializing, default = "suite_version")]
    pub version: String,
    pub category: String,
    pub role: String,
    pub tagline: String,
    pub description: String,
    pub formats: Vec<PluginFormat>,
    pub supports_presets: bool,
    pub cmake_target: String,
    pub au_cmake_target: Option<String>,
    pub icon_path: String,
    pub preview_path: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct InstalledFormatInfo {
    pub format: PluginFormat,
    pub installed: bool,
    pub path: Option<String>,
    pub version: Option<String>,
    pub build_version: Option<String>,
    pub system_conflict: bool,
    pub system_conflict_path: Option<String>,
    pub local_build_available: bool,
    pub local_build_path: Option<String>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct EntitlementInfo {
    pub tier: EntitlementTier,
    pub expires_at: Option<String>,
    pub days_remaining: Option<i64>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct PluginState {
    pub catalog: CatalogPlugin,
    pub vst3: InstalledFormatInfo,
    pub au: InstalledFormatInfo,
    pub update_available: bool,
    pub has_conflict: bool,
    pub preset_count: usize,
    pub entitlement: EntitlementInfo,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct LicenseSummary {
    pub license_present: bool,
    pub signature_valid: bool,
    pub machine_match: bool,
    pub error: Option<String>,
    pub license_id: Option<String>,
    pub owner_email: Option<String>,
    pub issued_at: Option<String>,
    pub license_path: String,
    pub owned_count: usize,
    pub trial_count: usize,
    pub expired_count: usize,
    pub locked_count: usize,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct SuitePathsInfo {
    pub vst3_dir: String,
    pub au_dir: String,
    pub presets_dir: String,
    pub app_support_dir: String,
    pub finish_file: String,
    pub license_file: String,
    pub repo_root: Option<String>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct SuiteState {
    pub suite_name: String,
    pub plugins: Vec<PluginState>,
    pub active_finish: Finish,
    pub machine_id: String,
    pub machine_id_short: String,
    pub license_summary: LicenseSummary,
    pub dev_mode_enabled: bool,
    pub paths: SuitePathsInfo,
    pub scanned_at: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(tag = "kind", rename_all = "camelCase")]
pub enum InstallSource {
    LocalBuild,
    CustomPath { path: String },
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct InstallResult {
    pub plugin_id: String,
    pub installed_formats: Vec<PluginFormat>,
    pub au_cache_refreshed: bool,
    pub message: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct DevEntitlement {
    pub product_id: String,
    pub tier: EntitlementTier,
    pub trial_days: Option<i64>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(tag = "kind", rename_all = "camelCase")]
pub enum FinderTarget {
    Vst3Dir,
    AuDir,
    PresetsDir,
    AppSupportDir,
    PluginPresets { product_name: String },
    Path { path: String },
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct AuvalReport {
    pub plugin_id: String,
    pub product_name: String,
    pub command: String,
    pub passed: bool,
    pub exit_code: i32,
    pub duration_ms: u64,
    pub output: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct BuildReport {
    pub target: Option<String>,
    pub command: String,
    pub succeeded: bool,
    pub exit_code: i32,
    pub duration_ms: u64,
    pub output: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct PresetPluginSummary {
    pub plugin_id: String,
    pub product_name: String,
    pub supports_presets: bool,
    pub folder_path: String,
    pub folder_exists: bool,
    pub preset_files: Vec<String>,
}
