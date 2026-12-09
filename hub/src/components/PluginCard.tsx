import { useEffect, useRef, useState } from "react";
import { FolderOpen, RefreshCw, Trash2 } from "lucide-react";
import type { Finish, PluginFormat, PluginState } from "../lib/types";

// catalog icons are the Chrome set; Frost/Lime variants live in a same-named subfolder
export const finishIcon = (path: string, finish: Finish) =>
  finish === "chrome" ? path : path.replace("/assets/icons/", `/assets/icons/${finish}/`);

interface Props {
  plugin: PluginState;
  finish: Finish;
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
  finish,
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

  // entitlement note sits top-left, opposite the version
  const entitlementNote =
    entitlement.tier === "expired" ? (
      <span className="hub-card-note tone-danger">Trial ended</span>
    ) : entitlement.tier === "trial" ? (
      <span className="hub-card-note tone-warn">
        Trial · {entitlement.daysRemaining ?? 14} {entitlement.daysRemaining === 1 ? "day" : "days"} left
      </span>
    ) : entitlement.tier === "locked" ? (
      <span className="hub-card-note">Not owned</span>
    ) : null;

  const action = updateAvailable ? (
    <button
      type="button"
      className="btn btn-primary btn-sm"
      disabled={busy}
      onClick={() => onInstall(catalog.id, selectedFormats)}
    >
      Update
    </button>
  ) : !anyInstalled ? (
    <button
      type="button"
      className="btn btn-primary btn-sm"
      disabled={busy}
      onClick={() => onInstall(catalog.id, selectedFormats)}
    >
      Install
    </button>
  ) : isLocked || entitlement.tier === "trial" ? (
    <button
      type="button"
      className="btn btn-sm"
      disabled={busy}
      onClick={() => onOpenActivate(catalog.licenseProductId)}
    >
      Activate
    </button>
  ) : (
    <span className="hub-status tone-ok">Installed</span>
  );

  const fmtChip = (fmt: PluginFormat, label: string, installed: boolean) => (
    <button
      type="button"
      className={`hub-fmt ${selectedFormats.includes(fmt) ? "is-on" : ""}`}
      aria-pressed={selectedFormats.includes(fmt)}
      title={installed ? `${label} installed` : `${label} not installed`}
      onClick={() => toggleFormat(fmt)}
    >
      {installed && <span className="fmt-dot" />}
      {label}
    </button>
  );

  return (
    <article className={`hub-card ${isLocked && !anyInstalled ? "locked" : ""}`}>
      {entitlementNote}
      <span className="hub-card-ver">
        V{updateAvailable && installedVersion ? `${installedVersion} → ${catalog.version}` : installedVersion ?? catalog.version}
      </span>
      <button type="button" className="hub-card-body" onClick={() => onPreview(plugin)}>
        <span className="hub-card-icon">
          <img src={finishIcon(catalog.iconPath, finish)} alt="" />
        </span>
        <span className="hub-card-name">{catalog.productName}</span>
        <span className="hub-card-cat">{catalog.category}</span>
      </button>

      <div className="hub-card-foot">
        <div className="hub-fmt-group" aria-label="Formats">
          {fmtChip("vst3", "VST3", vst3.installed)}
          {fmtChip("au", "AU", au.installed)}
        </div>

        <div className="hub-status-wrap">
          {action}
          {anyInstalled && (
            <div className="menu-wrap" ref={menuRef}>
              <button
                type="button"
                className="hub-more"
                aria-label="More actions"
                aria-expanded={menuOpen}
                onClick={() => setMenuOpen((o) => !o)}
              >
                ···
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
