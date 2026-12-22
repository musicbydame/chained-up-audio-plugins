import type { PluginFormat, PluginState } from "../lib/types";

export interface FormatProps {
  plugin: PluginState;
  selectedFormats: PluginFormat[];
  onToggle: (format: PluginFormat) => void;
}

export function Formats({ plugin, selectedFormats, onToggle }: FormatProps) {
  return (
    <div className="hub-fmt-group" role="group" aria-label="Formats">
      {plugin.catalog.formats.map(fmt => {
        const active = selectedFormats.includes(fmt);
        const installed = plugin[fmt].installed;
        return (
          <button key={fmt} type="button" className={`hub-fmt ${active ? "is-on" : ""}`}
            aria-pressed={active} title={`${fmt.toUpperCase()} ${installed ? "installed" : "not installed"}`}
            onClick={() => onToggle(fmt)}>
            {installed && <span className="fmt-dot" />}
            {fmt.toUpperCase()}
          </button>
        );
      })}
    </div>
  );
}
