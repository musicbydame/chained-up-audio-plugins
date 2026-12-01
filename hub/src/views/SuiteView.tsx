import { Archive, FolderOpen, RefreshCw } from "lucide-react";
import { save } from "@tauri-apps/plugin-dialog";
import type { FinderTarget, Finish, SuiteState } from "../lib/types";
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
        <div className="row-item" style={{ borderTop: "none", padding: 0, minHeight: 0 }}>
          <span style={{ fontWeight: 500 }}>Audio Unit Cache</span>
          <button
            type="button"
            className="btn btn-sm"
            disabled={busy}
            onClick={onRefreshAuCache}
          >
            <RefreshCw size={13} />
            Refresh
          </button>
        </div>
      </section>
    </div>
  );
}
