mod catalog;
mod diagnostics;
mod installer;
mod license;
mod models;
mod paths;
mod presets;
mod renames;
mod scanner;
mod updates;

use chrono::Utc;
use tauri::{Emitter, Manager};
use tauri_plugin_deep_link::DeepLinkExt;

use crate::models::{
    AuvalReport, BuildReport, DevEntitlement, EntitlementInfo, EntitlementTier, FinderTarget,
    InstallResult, InstallSource, LicenseSummary, PluginFormat, PluginState,
    PresetPluginSummary, SuiteState,
};

#[tauri::command]
fn get_suite_state() -> Result<SuiteState, String> {
    let cat = catalog::load_catalog()?;
    let machine_id = license::compute_machine_id();
    let machine_id_short = license::short_machine_id(&machine_id);
    let (license_summary, entitlements) = license::evaluate_license(&cat, &machine_id);
    let plugin_trial = license::plugin_trial_entitlement();

    let plugins: Vec<PluginState> = cat
        .plugins
        .iter()
        .map(|p| {
            let vst3 = scanner::scan_plugin_format(&cat, p, PluginFormat::Vst3);
            let au = scanner::scan_plugin_format(&cat, p, PluginFormat::Au);

            let update_vst3 = vst3
                .version
                .as_deref()
                .map(|v| scanner::is_newer_version(v, &p.version))
                .unwrap_or(false);
            let update_au = au
                .version
                .as_deref()
                .map(|v| scanner::is_newer_version(v, &p.version))
                .unwrap_or(false);

            let entitlement = entitlements
                .get(&p.license_product_id)
                .cloned()
                .filter(|e| !matches!(e.tier, EntitlementTier::Locked))
                .or_else(|| plugin_trial.clone()) // not activated: show the plug-ins' trial, if any
                .unwrap_or(EntitlementInfo {
                    tier: EntitlementTier::Locked,
                    expires_at: None,
                    days_remaining: None,
                });

            PluginState {
                catalog: p.clone(),
                has_conflict: vst3.system_conflict || au.system_conflict,
                update_available: update_vst3 || update_au,
                preset_count: presets::count_presets_for_product(&p.product_name),
                vst3,
                au,
                entitlement,
            }
        })
        .collect();

    Ok(SuiteState {
        suite_name: cat.suite_name,
        plugins,
        machine_id,
        machine_id_short,
        license_summary,
        dev_mode_enabled: license::is_dev_mode(),
        paths: paths::paths_info(),
        scanned_at: Utc::now().to_rfc3339(),
    })
}

/// Mint and write a lifetime (owned, no expiration) Ed25519-signed license.cualic
/// for every plugin in catalog.json bound to the given email.
pub fn mint_owner_lifetime_license(owner_email: &str) -> Result<LicenseSummary, String> {
    let cat = catalog::load_catalog()?;
    let code = license::issue_email_lifetime_code(owner_email)?;
    license::activate_email_lifetime_code(&cat, owner_email, &code)
}

pub fn dev_public_key_hex() -> Result<String, String> {
    license::dev_public_key_hex()
}

pub fn issue_friend_license_code(email: &str) -> Result<String, String> {
    license::issue_email_lifetime_code(email)
}

#[tauri::command]
async fn install_plugin(
    plugin_id: String,
    formats: Vec<PluginFormat>,
    source: InstallSource,
) -> Result<InstallResult, String> {
    let cat = catalog::load_catalog()?;
    let plugin = cat
        .plugins
        .iter()
        .find(|p| p.id == plugin_id)
        .cloned()
        .ok_or_else(|| format!("Unknown plugin: {plugin_id}"))?;

    // Anyone may install: an unactivated plug-in opens to its own activation / trial overlay.

    tauri::async_runtime::spawn_blocking(move || {
        installer::install_plugin(&cat, &plugin, &formats, &source)
    })
    .await
    .map_err(|e| format!("install task error: {e}"))?
}

#[tauri::command]
fn uninstall_plugin(plugin_id: String, formats: Vec<PluginFormat>) -> Result<(), String> {
    let cat = catalog::load_catalog()?;
    let plugin = cat
        .plugins
        .iter()
        .find(|p| p.id == plugin_id)
        .ok_or_else(|| format!("Unknown plugin: {plugin_id}"))?;
    installer::uninstall_plugin(plugin, &formats)
}

#[tauri::command]
fn refresh_au_cache() -> Result<(), String> {
    installer::refresh_au_cache()
}

#[tauri::command]
fn activate_license_key(email: Option<String>, key: String) -> Result<LicenseSummary, String> {
    let cat = catalog::load_catalog()?;
    license::activate_license_key(&cat, email.as_deref(), &key)
}

#[tauri::command]
fn request_friend_license(email: String) -> Result<String, String> {
    license::request_friend_license_email(&email)
}

#[tauri::command]
fn start_trial(product_id: String) -> Result<LicenseSummary, String> {
    let cat = catalog::load_catalog()?;
    license::start_trial(&cat, &product_id)
}

#[tauri::command]
fn deactivate_machine() -> Result<(), String> {
    license::deactivate_machine()
}

#[tauri::command]
fn dev_set_entitlements(
    entitlements: Vec<DevEntitlement>,
    owner_email: Option<String>,
) -> Result<LicenseSummary, String> {
    let cat = catalog::load_catalog()?;
    license::dev_set_entitlements(&cat, &entitlements, owner_email)
}

#[tauri::command]
fn dev_generate_serial(scope: String) -> Result<String, String> {
    license::dev_generate_serial(&scope)
}

#[tauri::command]
fn reveal_in_finder(target: FinderTarget) -> Result<(), String> {
    presets::reveal_in_finder(target)
}

#[tauri::command]
fn list_presets() -> Result<Vec<PresetPluginSummary>, String> {
    let cat = catalog::load_catalog()?;
    Ok(presets::list_presets_summary(&cat))
}

#[tauri::command]
fn export_presets_zip(plugin_id: Option<String>, dest_path: String) -> Result<String, String> {
    let cat = catalog::load_catalog()?;
    presets::export_presets_zip(&cat, plugin_id.as_deref(), &dest_path)
}

#[tauri::command]
async fn run_auval(plugin_id: String) -> Result<AuvalReport, String> {
    let cat = catalog::load_catalog()?;
    let plugin = cat
        .plugins
        .iter()
        .find(|p| p.id == plugin_id)
        .cloned()
        .ok_or_else(|| format!("Unknown plugin: {plugin_id}"))?;
    tauri::async_runtime::spawn_blocking(move || diagnostics::run_auval(&plugin))
        .await
        .map_err(|e| format!("auval task error: {e}"))?
}

#[tauri::command]
async fn build_plugin_local(plugin_id: Option<String>) -> Result<BuildReport, String> {
    let cat = catalog::load_catalog()?;
    tauri::async_runtime::spawn_blocking(move || {
        diagnostics::build_plugin_local(&cat, plugin_id.as_deref())
    })
    .await
    .map_err(|e| format!("cmake task error: {e}"))?
}

/// Downloads plug-ins published since this Hub was released. Returns how many are new.
#[tauri::command]
async fn fetch_plugin_updates() -> Result<usize, String> {
    let cat = catalog::load_catalog()?;
    tauri::async_runtime::spawn_blocking(move || updates::fetch(&cat.plugins))
        .await
        .map_err(|e| format!("update task error: {e}"))?
}

/// Opens the version the updater just swapped in.
#[tauri::command]
fn restart_hub(app: tauri::AppHandle) {
    app.restart();
}

fn parse_activate_plugin_from_url(url_str: &str) -> Option<String> {
    // Handles chainedup://activate?plugin=velvet
    let lower = url_str.to_ascii_lowercase();
    if !lower.starts_with("chainedup://") {
        return None;
    }
    let query = url_str.split('?').nth(1)?;
    for pair in query.split('&') {
        let mut kv = pair.splitn(2, '=');
        if kv.next() == Some("plugin") {
            return kv.next().map(|v| v.trim().to_ascii_lowercase());
        }
    }
    None
}

#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
    tauri::Builder::default()
        .plugin(tauri_plugin_deep_link::init())
        .plugin(tauri_plugin_dialog::init())
        .plugin(tauri_plugin_updater::Builder::new().build())
        .setup(|app| {
            let handle = app.handle().clone();
            app.deep_link().on_open_url(move |event| {
                for url in event.urls() {
                    let s = url.to_string();
                    if let Some(plugin_id) = parse_activate_plugin_from_url(&s) {
                        let _ = handle.emit("deep-link-activate", plugin_id);
                    } else {
                        let _ = handle.emit("deep-link-open", s);
                    }
                    if let Some(win) = handle.get_webview_window("main") {
                        let _ = win.set_focus();
                    }
                }
            });
            Ok(())
        })
        .invoke_handler(tauri::generate_handler![
            get_suite_state,
            install_plugin,
            uninstall_plugin,
            refresh_au_cache,
            activate_license_key,
            request_friend_license,
            start_trial,
            deactivate_machine,
            dev_set_entitlements,
            dev_generate_serial,
            reveal_in_finder,
            list_presets,
            export_presets_zip,
            run_auval,
            build_plugin_local,
            fetch_plugin_updates,
            restart_hub,
        ])
        .run(tauri::generate_context!())
        .expect("error while running Chained Up Audio Hub");
}
