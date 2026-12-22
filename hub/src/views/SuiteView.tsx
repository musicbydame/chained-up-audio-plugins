import { Archive, FolderOpen, RefreshCw } from "lucide-react";
import { save } from "@tauri-apps/plugin-dialog";
import type { FinderTarget, InstalledFormatInfo, SuiteState } from "../lib/types";
import { DetailRow, formatDate } from "../components/DetailRow";
import { PluginLogo } from "../components/PluginLogo";
import { exportPresetsZip } from "../lib/tauri";

interface Props {
  suite: SuiteState;
  busy: boolean;
  onReveal: (target: FinderTarget) => void;
  onRefreshAuCache: () => Promise<void>;
  version: string | null;
  updateStatus: string | null;
  onCheckForUpdates: () => void;
  onNotify: (msg: string) => void;
}

export function SuiteView({
  suite,
  busy,
  onReveal,
  onRefreshAuCache,
  version,
  updateStatus,
  onCheckForUpdates,
  onNotify,
}: Props) {
  const handleExportZip = async () => {
    try {
      const dest = await save({
        defaultPath: "chained-up-presets.zip",
        filters: [{ name: "ZIP Archive", extensions: ["zip"] }],
      });
      if (!dest) return;
      const msg = await exportPresetsZip(null, dest);
      onNotify(msg);
    } catch (e) {
      onNotify(String(e));
    }
  };

  const totalPresets = suite.plugins.reduce((n, p) => n + p.presetCount, 0);
  const locations: { label: string; path: string; target: FinderTarget }[] = [
    { label: "VST3", path: suite.paths.vst3Dir, target: { kind: "vst3Dir" } },
    { label: "Audio Unit", path: suite.paths.auDir, target: { kind: "auDir" } },
    { label: "Presets", path: suite.paths.presetsDir, target: { kind: "presetsDir" } },
    { label: "App Support", path: suite.paths.appSupportDir, target: { kind: "appSupportDir" } },
  ];

  const formatTag = (name: string, f: InstalledFormatInfo) =>
    f.installed ? (
      <span className={`tag ${f.systemConflict ? "tag-warn" : "tag-ok"}`} title={f.path ?? undefined}>
        {name} {f.version ?? ""}
      </span>
    ) : (
      <span className="tag" style={{ opacity: 0.5 }}>{name}</span>
    );

  return (
    <div style={{ display: "flex", flexDirection: "column", gap: 18 }}>
      <header className="screen-header" style={{ marginBottom: 4 }}>
        <h1 className="screen-title">Settings</h1>
        <div style={{ display: "flex", alignItems: "center", gap: 10 }}>
          <span className="card-meta">{version && `Hub v${version}`}</span>
          <button
            type="button"
            className="btn"
            disabled={busy || updateStatus !== null}
            onClick={onCheckForUpdates}
          >
            <RefreshCw size={14} />
            {updateStatus ?? "Check for Updates"}
          </button>
        </div>
      </header>

      <section className="card">
        <div className="card-header">
          <h2 className="card-title">Presets</h2>
          <span className="card-meta">{totalPresets} total</span>
        </div>
        <div style={{ display: "flex", gap: 10 }}>
          <button type="button" className="btn" onClick={handleExportZip}>
            <Archive size={14} />
            Backup Presets
          </button>
          <button
            type="button"
            className="btn"
            onClick={() => onReveal({ kind: "presetsDir" })}
          >
            <FolderOpen size={14} />
            Open Folder
          </button>
        </div>
      </section>

      <section className="card">
        <div className="card-header">
          <h2 className="card-title">Installed Plugins</h2>
          <span className="card-meta">
            {suite.plugins.filter((p) => p.vst3.installed || p.au.installed).length} of {suite.plugins.length}
          </span>
        </div>
        <div className="row-list">
          {suite.plugins.map((p) => (
            <div className="row-item" key={p.catalog.id}>
              <div style={{ display: "flex", alignItems: "center", gap: 10 }}>
                <PluginLogo catalog={p.catalog} />
                <span className="mono" style={{ fontSize: 12, color: "var(--faint)" }}>
                  v{p.catalog.version}
                </span>
              </div>
              <div style={{ display: "flex", alignItems: "center", gap: 6 }}>
                {p.hasConflict && <span className="tag tag-warn">Conflict</span>}
                {p.updateAvailable && <span className="tag tag-accent">Update</span>}
                {p.catalog.supportsPresets && (
                  <span style={{ fontSize: 12.5, color: "var(--dim)", marginRight: 4 }}>
                    {p.presetCount} presets
                  </span>
                )}
                {formatTag("VST3", p.vst3)}
                {formatTag("AU", p.au)}
              </div>
            </div>
          ))}
        </div>
      </section>

      <section className="card">
        <div className="card-header">
          <h2 className="card-title">Locations</h2>
        </div>
        <div className="row-list">
          {locations.map((l) => (
            <DetailRow key={l.label} label={l.label} mono>
              {l.path}
              <button
                type="button"
                className="btn btn-ghost btn-sm"
                onClick={() => onReveal(l.target)}
                aria-label={`Open ${l.label} folder`}
              >
                <FolderOpen size={13} />
              </button>
            </DetailRow>
          ))}
        </div>
      </section>

      <section className="card">
        <div className="card-header">
          <h2 className="card-title">System</h2>
        </div>
        <div className="row-list">
          <DetailRow label="Suite">{suite.suiteName}</DetailRow>
          <DetailRow label="Last Scan">
            {formatDate(suite.scannedAt)}{" "}
            {new Date(suite.scannedAt).toLocaleTimeString(undefined, { hour: "numeric", minute: "2-digit" })}
          </DetailRow>
          {suite.devModeEnabled && (
            <DetailRow label="Developer Mode">
              <span className="tag tag-warn">On</span>
            </DetailRow>
          )}
          <DetailRow label="Audio Unit Cache">
            <button
              type="button"
              className="btn btn-sm"
              disabled={busy}
              onClick={onRefreshAuCache}
            >
              <RefreshCw size={13} />
              Refresh
            </button>
          </DetailRow>
        </div>
      </section>
    </div>
  );
}
