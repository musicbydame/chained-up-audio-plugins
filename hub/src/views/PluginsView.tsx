import { useMemo, useState } from "react";
import { Search, X } from "lucide-react";
import type { PluginFormat, PluginState, SuiteState } from "../lib/types";
import { PluginCard, finishIcon } from "../components/PluginCard";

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
  const [role, setRole] = useState("all");
  const [query, setQuery] = useState("");
  const [previewPlugin, setPreviewPlugin] = useState<PluginState | null>(null);

  // tabs follow the catalog's roles (Mixing, Writing, …) like the Studio V5 mock-up
  const tabs = useMemo(() => {
    const counts = new Map<string, number>();
    for (const p of suite.plugins) counts.set(p.catalog.role, (counts.get(p.catalog.role) ?? 0) + 1);
    return [["all", "All", suite.plugins.length] as const, ...[...counts].map(([r, n]) => [r, r, n] as const)];
  }, [suite.plugins]);

  const filtered = useMemo(() => {
    const q = query.trim().toLowerCase();
    return suite.plugins.filter((p) => {
      if (role !== "all" && p.catalog.role !== role) return false;
      if (!q) return true;
      return (
        p.catalog.productName.toLowerCase().includes(q) ||
        p.catalog.category.toLowerCase().includes(q) ||
        p.catalog.tagline.toLowerCase().includes(q)
      );
    });
  }, [suite.plugins, role, query]);

  return (
    <div className="plugins-view">
      <div className="hub-subbar">
        <div className="filter-tabs" role="tablist">
          {tabs.map(([id, label, n]) => (
            <button
              key={id}
              type="button"
              role="tab"
              aria-selected={role === id}
              className={`filter-tab ${role === id ? "active" : ""}`}
              onClick={() => setRole(id)}
            >
              {label} ({n})
            </button>
          ))}
        </div>
        <label className="search-wrap">
          <Search size={13} className="search-icon" />
          <input
            type="text"
            className="search-input"
            placeholder="Search"
            aria-label="Search plug-ins"
            value={query}
            onChange={(e) => setQuery(e.target.value)}
          />
        </label>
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
              finish={suite.activeFinish}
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
                  src={finishIcon(previewPlugin.catalog.iconPath, suite.activeFinish)}
                  alt={previewPlugin.catalog.productName}
                  className="plugin-icon"
                />
                <div>
                  <h2 className="hub-card-name" style={{ fontSize: 22 }}>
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
