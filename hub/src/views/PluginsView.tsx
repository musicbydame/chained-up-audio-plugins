import { useMemo, useRef, useState } from "react";
import { confirm } from "@tauri-apps/plugin-dialog";
import { PluginHero } from "../components/PluginHero";
import { EditorPreview } from "../components/EditorPreview";
import "../styles/hero.css";
import { ChevronLeft, ChevronRight, Search, X } from "lucide-react";
import type { PluginFormat, PluginState, SuiteState } from "../lib/types";
import { PluginCard } from "../components/PluginCard";
import { displayName, PluginLogo } from "../components/PluginLogo";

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
  const [featureId, setFeatureId] = useState("");
  const [selections, setSelections] = useState<Record<string, PluginFormat[]>>({});
  const view = useRef<HTMLDivElement>(null);
  const preview = useRef<HTMLDialogElement>(null);
  const [previewOpen, setPreviewOpen] = useState(false);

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
        displayName(p.catalog.id).toLowerCase().includes(q) ||
        p.catalog.productName.toLowerCase().includes(q) ||
        p.catalog.category.toLowerCase().includes(q) ||
        p.catalog.tagline.toLowerCase().includes(q)
      );
    });
  }, [suite.plugins, role, query]);

  const featured = filtered.find(p => p.catalog.id === featureId) ?? filtered[0];
  const formatsFor = ({ catalog }: PluginState) => {
    const selectedFormats = selections[catalog.id] ?? catalog.formats;
    return {
      selectedFormats,
      onToggle(fmt: PluginFormat) {
        const next = selectedFormats.includes(fmt)
          ? selectedFormats.filter(f => f !== fmt)
          : [...selectedFormats, fmt];
        if (next.length) setSelections({ ...selections, [catalog.id]: next });
      },
    };
  };

  const selection = featured && formatsFor(featured);
  const step = (direction: number) => {
    if (filtered.length < 2) return;
    const next = (filtered.indexOf(featured) + direction + filtered.length) % filtered.length;
    setFeatureId(filtered[next].catalog.id);
  };

  return (
    <div className="plugins-view" ref={view}>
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

      {featured && (
        <PluginHero
          plugin={featured}
          {...selection}
          busy={busy}
          paused={previewOpen}
          onInstall={() => onInstall(featured.catalog.id, selection.selectedFormats)}
          onUninstall={async () => {
            const formats = selection.selectedFormats.filter(fmt => featured[fmt].installed);
            const name = displayName(featured.catalog.id);
            if (await confirm(`Uninstall ${name} (${formats.join(" + ").toUpperCase()})?`, { kind: "warning" })) {
              onUninstall(featured.catalog.id, formats);
            }
          }}
          onActivate={() => onOpenActivate(featured.catalog.licenseProductId)}
          onRevealPresets={() => onRevealPresets(featured.catalog.productName)}
          onPreview={() => {
            setPreviewOpen(true);
            preview.current?.showModal();
          }}
          onStep={filtered.length > 1 ? step : undefined}
        />
      )}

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
              featured={featured === plugin}
              {...formatsFor(plugin)}
              busy={busy}
              onInstall={onInstall}
              onUninstall={onUninstall}
              onStartTrial={onStartTrial}
              onOpenActivate={(pid) => onOpenActivate(pid)}
              onRevealPresets={onRevealPresets}
              onFeature={() => {
                setFeatureId(plugin.catalog.id);
                view.current?.parentElement?.scrollTo({
                  top: 0,
                  behavior: matchMedia("(prefers-reduced-motion: reduce)").matches ? "instant" : "smooth",
                });
              }}
            />
          ))}
        </div>
      )}

      <dialog
        ref={preview}
        className="modal-panel editor-dialog"
        aria-label="Plugin preview"
        onClose={() => setPreviewOpen(false)}
        onKeyDown={e => {
          if (e.key === "ArrowLeft") step(-1);
          if (e.key === "ArrowRight") step(1);
        }}
        onClick={e => { if (e.target === e.currentTarget) preview.current?.close(); }}
      >
        {previewOpen && featured && (
          <div>
            <div className="card-header" style={{ marginBottom: 12 }}>
              <div>
                <h2 style={{ margin: 0 }}><PluginLogo catalog={featured.catalog} /></h2>
                <div className="hub-card-cat">{featured.catalog.category}</div>
              </div>
              <div className="editor-controls">
                {filtered.length > 1 && <>
                  <span className="mono">{filtered.indexOf(featured) + 1} / {filtered.length}</span>
                  <button className="btn" aria-label="Previous plugin" onClick={() => step(-1)}>
                    <ChevronLeft size={16} />
                  </button>
                  <button className="btn" aria-label="Next plugin" onClick={() => step(1)}>
                    <ChevronRight size={16} />
                  </button>
                </>}
                <button className="btn" autoFocus aria-label="Close preview" onClick={() => preview.current?.close()}>
                  <X size={16} />
                </button>
              </div>
            </div>
            <EditorPreview key={featured.catalog.id} plugin={featured} />
          </div>
        )}
      </dialog>
    </div>
  );
}
