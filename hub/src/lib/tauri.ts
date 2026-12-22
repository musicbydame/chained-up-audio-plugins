import { invoke } from "@tauri-apps/api/core";
import type {
  AuvalReport,
  BuildReport,
  DevEntitlement,
  FinderTarget,
  InstallResult,
  InstallSource,
  LicenseSummary,
  PluginFormat,
  PresetPluginSummary,
  SuiteState,
} from "./types";

export function isTauriRuntime(): boolean {
  return typeof window !== "undefined" && "__TAURI_INTERNALS__" in window;
}

export async function getSuiteState(): Promise<SuiteState> {
  return invoke<SuiteState>("get_suite_state");
}

export async function installPlugin(
  pluginId: string,
  formats: PluginFormat[],
  source: InstallSource
): Promise<InstallResult> {
  return invoke<InstallResult>("install_plugin", { pluginId, formats, source });
}

export async function uninstallPlugin(
  pluginId: string,
  formats: PluginFormat[]
): Promise<void> {
  return invoke<void>("uninstall_plugin", { pluginId, formats });
}

/** Downloads plug-ins newer than the Hub's own; resolves to how many are new. */
export async function fetchPluginUpdates(): Promise<number> {
  return invoke<number>("fetch_plugin_updates");
}

export async function restartHub(): Promise<void> {
  return invoke<void>("restart_hub");
}

export async function refreshAuCache(): Promise<void> {
  return invoke<void>("refresh_au_cache");
}

export async function activateLicenseKey(
  email: string,
  key: string
): Promise<LicenseSummary> {
  return invoke<LicenseSummary>("activate_license_key", { email, key });
}

export async function requestFriendLicense(email: string): Promise<string> {
  return invoke<string>("request_friend_license", { email });
}

export async function startTrial(productId: string): Promise<LicenseSummary> {
  return invoke<LicenseSummary>("start_trial", { productId });
}

export async function deactivateMachine(): Promise<void> {
  return invoke<void>("deactivate_machine");
}

export async function devSetEntitlements(
  entitlements: DevEntitlement[],
  ownerEmail?: string
): Promise<LicenseSummary> {
  return invoke<LicenseSummary>("dev_set_entitlements", {
    entitlements,
    ownerEmail: ownerEmail ?? null,
  });
}

export async function devGenerateSerial(scope: string): Promise<string> {
  return invoke<string>("dev_generate_serial", { scope });
}

export async function revealInFinder(target: FinderTarget): Promise<void> {
  return invoke<void>("reveal_in_finder", { target });
}

export async function listPresets(): Promise<PresetPluginSummary[]> {
  return invoke<PresetPluginSummary[]>("list_presets");
}

export async function exportPresetsZip(
  pluginId: string | null,
  destPath: string
): Promise<string> {
  return invoke<string>("export_presets_zip", { pluginId, destPath });
}

export async function runAuval(pluginId: string): Promise<AuvalReport> {
  return invoke<AuvalReport>("run_auval", { pluginId });
}

export async function buildPluginLocal(
  pluginId: string | null
): Promise<BuildReport> {
  return invoke<BuildReport>("build_plugin_local", { pluginId });
}
