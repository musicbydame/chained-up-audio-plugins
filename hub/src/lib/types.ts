export type Finish = "chrome" | "frost" | "lime";
export type PluginFormat = "vst3" | "au";
export type EntitlementTier = "owned" | "trial" | "expired" | "locked";
export type NavScreen = "plugins" | "licenses" | "suite" | "diagnostics";

export interface CatalogPlugin {
  id: string;
  licenseProductId: string;
  productName: string;
  bundleId: string;
  auType: string;
  auSubType: string;
  manufacturer: string;
  version: string;
  category: string;
  role: string;
  tagline: string;
  description: string;
  formats: PluginFormat[];
  supportsPresets: boolean;
  cmakeTarget: string;
  buildArtifactSubpath: string;
  auBuildArtifactSubpath?: string | null;
  iconPath: string;
  previewPath: string;
}

export interface InstalledFormatInfo {
  format: PluginFormat;
  installed: boolean;
  path: string | null;
  version: string | null;
  buildVersion: string | null;
  systemConflict: boolean;
  systemConflictPath: string | null;
  localBuildAvailable: boolean;
  localBuildPath: string | null;
}

export interface EntitlementInfo {
  tier: EntitlementTier;
  expiresAt: string | null;
  daysRemaining: number | null;
}

export interface PluginState {
  catalog: CatalogPlugin;
  vst3: InstalledFormatInfo;
  au: InstalledFormatInfo;
  updateAvailable: boolean;
  hasConflict: boolean;
  presetCount: number;
  entitlement: EntitlementInfo;
}

export interface LicenseSummary {
  licensePresent: boolean;
  signatureValid: boolean;
  machineMatch: boolean;
  error: string | null;
  licenseId: string | null;
  ownerEmail: string | null;
  issuedAt: string | null;
  licensePath: string;
  ownedCount: number;
  trialCount: number;
  expiredCount: number;
  lockedCount: number;
}

export interface SuitePathsInfo {
  vst3Dir: string;
  auDir: string;
  presetsDir: string;
  appSupportDir: string;
  finishFile: string;
  licenseFile: string;
  repoRoot: string | null;
}

export interface SuiteState {
  suiteName: string;
  plugins: PluginState[];
  activeFinish: Finish;
  machineId: string;
  machineIdShort: string;
  licenseSummary: LicenseSummary;
  devModeEnabled: boolean;
  paths: SuitePathsInfo;
  scannedAt: string;
}

export type InstallSource =
  | { kind: "localBuild" }
  | { kind: "customPath"; path: string };

export interface InstallResult {
  pluginId: string;
  installedFormats: PluginFormat[];
  auCacheRefreshed: boolean;
  message: string;
}

export interface DevEntitlement {
  productId: string;
  tier: EntitlementTier;
  trialDays?: number | null;
}

export type FinderTarget =
  | { kind: "vst3Dir" }
  | { kind: "auDir" }
  | { kind: "presetsDir" }
  | { kind: "appSupportDir" }
  | { kind: "pluginPresets"; productName: string }
  | { kind: "path"; path: string };

export interface AuvalReport {
  pluginId: string;
  productName: string;
  command: string;
  passed: boolean;
  exitCode: number;
  durationMs: number;
  output: string;
}

export interface BuildReport {
  target: string | null;
  command: string;
  succeeded: boolean;
  exitCode: number;
  durationMs: number;
  output: string;
}

export interface PresetPluginSummary {
  pluginId: string;
  productName: string;
  supportsPresets: boolean;
  folderPath: string;
  folderExists: boolean;
  presetFiles: string[];
}
