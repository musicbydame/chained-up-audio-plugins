import { useMemo, useState } from "react";
import { Search, X } from "lucide-react";
import type { PluginFormat, PluginState, SuiteState } from "../lib/types";
import { PluginCard } from "../components/PluginCard";

type FilterKind = "all" | "installed" | "available";

interface Props {
  suite: SuiteState;
  busy: boolean;
  onInstall: (pluginId: string, formats: PluginFormat[]) => void;
  onUninstall: (pluginId: string, formats: PluginFormat[]) => void;
  onStartTrial: (licenseProductId: string) => void;
  onOpenActivate: (licenseProductId: string | null) => void;
  onRevealPresets: (productName: string) => void;
}

export function PluginsView({
  suite,
  busy,
  onInstall,
  onUninstall,
  onStartTrial,
  onOpenActivate,
  onRevealPresets,
}: Props) {
  const [filter, setFilter] = useState<FilterKind>("all");
  const [query, setQuery] = useState("");
  const [previewPlugin, setPreviewPlugin] = useState<PluginState | null>(null);

  const installedCount = useMemo(
    () => suite.plugins.filter((p) => p.vst3.installed || p.au.installed).length,
    [suite.plugins]
  );

  const filtered = useMemo(() => {
    const q = query.trim().toLowerCase();
    return suite.plugins.filter((p) => {
      const isInstalled = p.vst3.installed || p.au.installed;
      if (filter === "installed" && !isInstalled) return false;
      if (filter === "available" && isInstalled) return false;
      if (!q) return true;
      return (
        p.catalog.productName.toLowerCase().includes(q) ||
        p.catalog.category.toLowerCase().includes(q) ||
        p.catalog.tagline.toLowerCase().includes(q)
      );
    });
  }, [suite.plugins, filter, query]);

  return (
    <div>
      <header className="screen-header">
        <h1 className="screen-title">Plugins</h1>
        <div className="search-wrap">
          <Search size={14} className="search-icon" />
          <input
            type="text"
            className="search-input"
            placeholder="Search…"
            value={query}
            onChange={(e) => setQuery(e.target.value)}
          />
        </div>
      </header>

      <div className="toolbar">
        <div className="filter-tabs" role="tablist">
          {(
            [
              ["all", `All (${suite.plugins.length})`],
              ["installed", `Installed (${installedCount})`],
              ["available", `Not Installed (${suite.plugins.length - installedCount})`],
            ] as [FilterKind, string][]
          ).map(([id, label]) => (
            <button
              key={id}
              type="button"
              role="tab"
              aria-selected={filter === id}
              className={`filter-tab ${filter === id ? "active" : ""}`}
              onClick={() => setFilter(id)}
            >
              {label}
            </button>
          ))}
        </div>
      </div>

      {filtered.length === 0 ? (
        <div className="card" style={{ textAlign: "center", padding: "36px 20px", color: "var(--dim)" }}>
          No plugins found.
        </div>
      ) : (
        <div className="plugin-grid">
          {filtered.map((plugin) => (
            <PluginCard
              key={plugin.catalog.id}
              plugin={plugin}
              busy={busy}
              onInstall={onInstall}
              onUninstall={onUninstall}
              onStartTrial={onStartTrial}
              onOpenActivate={(pid) => onOpenActivate(pid)}
              onRevealPresets={onRevealPresets}
              onPreview={setPreviewPlugin}
            />
          ))}
        </div>
      )}

      {previewPlugin && (
        <div className="modal-backdrop" onClick={() => setPreviewPlugin(null)}>
          <div
            className="modal-panel"
            style={{ maxWidth: 740 }}
            onClick={(e) => e.stopPropagation()}
          >
            <div className="card-header" style={{ marginBottom: 12 }}>
              <div style={{ display: "flex", alignItems: "center", gap: 12 }}>
                <img
                  src={previewPlugin.catalog.iconPath}
                  alt={previewPlugin.catalog.productName}
                  className="plugin-icon"
                  style={{ width: 36, height: 36 }}
                />
                <div>
                  <h2 className="plugin-title" style={{ fontSize: 22 }}>
                    {previewPlugin.catalog.productName}
                  </h2>
                  <div style={{ fontSize: 12, color: "var(--faint)" }}>
                    {previewPlugin.catalog.category}
                  </div>
                </div>
              </div>
              <button
                type="button"
                className="btn btn-ghost btn-sm"
                onClick={() => setPreviewPlugin(null)}
              >
                <X size={16} />
              </button>
            </div>
            <img
              src={previewPlugin.catalog.previewPath}
              alt={previewPlugin.catalog.productName}
              className="preview-img"
            />
            <p style={{ margin: "14px 0 0", fontSize: 13.5, color: "var(--dim)" }}>
              {previewPlugin.catalog.tagline}
            </p>
          </div>
        </div>
      )}
    </div>
  );
}
