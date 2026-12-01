import { useEffect, useRef, useState } from "react";
import {
  Check,
  Download,
  FolderOpen,
  MoreHorizontal,
  RefreshCw,
  Trash2,
} from "lucide-react";
import type { PluginFormat, PluginState } from "../lib/types";

interface Props {
  plugin: PluginState;
  busy: boolean;
  onInstall: (pluginId: string, formats: PluginFormat[]) => void;
  onUninstall: (pluginId: string, formats: PluginFormat[]) => void;
  onStartTrial: (licenseProductId: string) => void;
  onOpenActivate: (licenseProductId: string) => void;
  onRevealPresets: (productName: string) => void;
  onPreview: (plugin: PluginState) => void;
}

export function PluginCard({
  plugin,
  busy,
  onInstall,
  onUninstall,
  onStartTrial,
  onOpenActivate,
  onRevealPresets,
  onPreview,
}: Props) {
  const { catalog, vst3, au, entitlement, updateAvailable } = plugin;
  const [selectedFormats, setSelectedFormats] = useState<PluginFormat[]>([
    "vst3",
    "au",
  ]);
  const [menuOpen, setMenuOpen] = useState(false);
  const menuRef = useRef<HTMLDivElement>(null);

  useEffect(() => {
    if (!menuOpen) return;
    const handler = (e: MouseEvent) => {
      if (menuRef.current && !menuRef.current.contains(e.target as Node)) {
        setMenuOpen(false);
      }
    };
    window.addEventListener("mousedown", handler);
    return () => window.removeEventListener("mousedown", handler);
  }, [menuOpen]);

  const anyInstalled = vst3.installed || au.installed;
  const installedVersion = vst3.version ?? au.version;
  const isLocked =
    entitlement.tier === "locked" || entitlement.tier === "expired";

  const toggleFormat = (fmt: PluginFormat) => {
    setSelectedFormats((prev) =>
      prev.includes(fmt)
        ? prev.length > 1
          ? prev.filter((f) => f !== fmt)
          : prev
        : [...prev, fmt]
    );
  };

  const renderStatusPill = () => {
    if (entitlement.tier === "expired") {
      return <span className="tag tag-danger">Expired</span>;
    }
    if (entitlement.tier === "trial") {
      return (
        <span className="tag tag-warn">
          Trial · {entitlement.daysRemaining ?? 14}d
        </span>
      );
    }
    if (entitlement.tier === "locked") {
      return <span className="tag">Not Owned</span>;
    }
    if (updateAvailable && anyInstalled) {
      return <span className="tag tag-accent">v{catalog.version}</span>;
    }
    if (anyInstalled) {
      return (
        <span className="tag tag-ok">
          <Check size={11} />
          v{installedVersion ?? catalog.version}
        </span>
      );
    }
    return <span className="tag">Owned</span>;
  };

  return (
    <article className={`plugin-card ${isLocked && !anyInstalled ? "locked" : ""}`}>
      <div className="plugin-head">
        <img
          src={catalog.iconPath}
          alt={catalog.productName}
          className="plugin-icon"
          onClick={() => onPreview(plugin)}
          style={{ cursor: "pointer" }}
        />
        <div className="plugin-title-wrap">
          <div className="plugin-title-row">
            <h3
              className="plugin-title"
              onClick={() => onPreview(plugin)}
              style={{ cursor: "pointer" }}
            >
              {catalog.productName}
            </h3>
            {renderStatusPill()}
          </div>
          <div className="plugin-cat">{catalog.category}</div>
        </div>
      </div>

      <p className="plugin-tagline">{catalog.tagline}</p>

      <div className="plugin-meta-row">
        <div className="format-toggles" aria-label="Formats">
          <button
            type="button"
            className={`fmt-toggle ${selectedFormats.includes("vst3") ? "selected" : ""}`}
            onClick={() => toggleFormat("vst3")}
          >
            <span className={`fmt-dot ${vst3.installed ? "installed" : ""}`} />
            VST3
          </button>
          <button
            type="button"
            className={`fmt-toggle ${selectedFormats.includes("au") ? "selected" : ""}`}
            onClick={() => toggleFormat("au")}
          >
            <span className={`fmt-dot ${au.installed ? "installed" : ""}`} />
            AU
          </button>
        </div>

        <div className="card-actions">
          {isLocked ? (
            <button
              type="button"
              className="btn btn-primary btn-sm"
              disabled={busy}
              onClick={() => onOpenActivate(catalog.licenseProductId)}
            >
              <Download size={13} />
              Download
            </button>
          ) : updateAvailable ? (
            <button
              type="button"
              className="btn btn-primary btn-sm"
              disabled={busy}
              onClick={() => onInstall(catalog.id, selectedFormats)}
            >
              <RefreshCw size={13} />
              Update
            </button>
          ) : !anyInstalled ? (
            <button
              type="button"
              className="btn btn-primary btn-sm"
              disabled={busy}
              onClick={() => onInstall(catalog.id, selectedFormats)}
            >
              <Download size={13} />
              Install
            </button>
          ) : entitlement.tier === "trial" ? (
            <button
              type="button"
              className="btn btn-primary btn-sm"
              disabled={busy}
              onClick={() => onOpenActivate(catalog.licenseProductId)}
            >
              Activate
            </button>
          ) : (
            <span style={{ fontSize: 12.5, color: "var(--faint)", paddingRight: 4 }}>
              Installed
            </span>
          )}

          {anyInstalled && (
            <div className="menu-wrap" ref={menuRef}>
              <button
                type="button"
                className="btn btn-ghost btn-sm"
                aria-label="More actions"
                onClick={() => setMenuOpen((o) => !o)}
              >
                <MoreHorizontal size={15} />
              </button>
              {menuOpen && (
                <div className="menu-popover">
                  <button
                    type="button"
                    className="menu-item"
                    onClick={() => {
                      setMenuOpen(false);
                      onInstall(catalog.id, selectedFormats);
                    }}
                  >
                    <RefreshCw size={13} />
                    Reinstall
                  </button>
                  {catalog.supportsPresets && (
                    <button
                      type="button"
                      className="menu-item"
                      onClick={() => {
                        setMenuOpen(false);
                        onRevealPresets(catalog.productName);
                      }}
                    >
                      <FolderOpen size={13} />
                      Presets Folder
                    </button>
                  )}
                  <button
                    type="button"
                    className="menu-item danger"
                    onClick={() => {
                      setMenuOpen(false);
                      onUninstall(catalog.id, selectedFormats);
                    }}
                  >
                    <Trash2 size={13} />
                    Uninstall
                  </button>
                </div>
              )}
            </div>
          )}
        </div>
      </div>
    </article>
  );
}
