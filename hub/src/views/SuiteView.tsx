import { Archive, FolderOpen, RefreshCw } from "lucide-react";
import { save } from "@tauri-apps/plugin-dialog";
import type { FinderTarget, Finish, InstalledFormatInfo, SuiteState } from "../lib/types";
import { DetailRow, formatDate } from "../components/DetailRow";
import { exportPresetsZip } from "../lib/tauri";

interface Props {
  suite: SuiteState;
  busy: boolean;
  onFinishChange: (finish: Finish) => void;
  onReveal: (target: FinderTarget) => void;
  onRefreshAuCache: () => Promise<void>;
  onNotify: (msg: string) => void;
}

const FINISH_META: {
  id: Finish;
  name: string;
  mark: string;
}[] = [
  { id: "chrome", name: "Chrome", mark: "/assets/finish/mark-chrome.png" },
  { id: "frost", name: "Frost", mark: "/assets/finish/mark-frost.png" },
  { id: "lime", name: "Lime", mark: "/assets/finish/mark-lime.png" },
];

export function SuiteView({
  suite,
  busy,
  onFinishChange,
  onReveal,
  onRefreshAuCache,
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
      </header>

      <section className="card">
        <div className="card-header">
          <h2 className="card-title">Hardware Finish</h2>
        </div>
        <div className="finish-cards">
          {FINISH_META.map((f) => {
            const active = suite.activeFinish === f.id;
            return (
              <button
                key={f.id}
                type="button"
                className={`finish-card ${active ? "active" : ""}`}
                onClick={() => onFinishChange(f.id)}
              >
                <img src={f.mark} alt={f.name} className="finish-mark" />
                <div
                  style={{
                    fontFamily: "var(--font-display)",
                    fontSize: 22,
                    letterSpacing: "0.02em",
                  }}
                >
                  {f.name.toUpperCase()}
                </div>
              </button>
            );
          })}
        </div>
      </section>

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
                <img
                  src={p.catalog.iconPath}
                  alt=""
                  style={{ width: 26, height: 26, borderRadius: 6 }}
                />
                <span style={{ fontWeight: 500 }}>{p.catalog.productName}</span>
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
