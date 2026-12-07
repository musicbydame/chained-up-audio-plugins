import { KeyRound, Layers, Sliders } from "lucide-react";
import type { Finish, NavScreen } from "../lib/types";

interface Props {
  active: NavScreen;
  activeFinish?: Finish;
  onSelect: (screen: NavScreen) => void;
  onFinishChange?: (finish: Finish) => void;
}

const NAV_ITEMS: {
  id: NavScreen;
  label: string;
  kbd: string;
  icon: typeof Layers;
}[] = [
  { id: "plugins", label: "Plugins", kbd: "⌘1", icon: Layers },
  { id: "licenses", label: "Licenses", kbd: "⌘2", icon: KeyRound },
  { id: "suite", label: "Settings", kbd: "⌘3", icon: Sliders },
];

const FINISHES: { id: Finish; label: string; color: string }[] = [
  { id: "chrome", label: "Chrome · Mercury UV", color: "#a288e3" },
  { id: "frost", label: "Frost · Cryo Ice", color: "#a4daff" },
  { id: "lime", label: "Lime · Anodized", color: "#b6ff00" },
];

export function Sidebar({ active, activeFinish = "chrome", onSelect, onFinishChange }: Props) {
  return (
    <aside className="sidebar">
      <div className="sidebar-top" data-tauri-drag-region>
        <div
          className="brand-mark"
          onClick={() => onSelect("plugins")}
          role="button"
          tabIndex={0}
          onKeyDown={(e) => e.key === "Enter" && onSelect("plugins")}
        >
          <img
            src="/assets/dame-logo-white.svg"
            alt="DAME"
            className="brand-logo"
          />
          <span className="brand-sub">Hub</span>
        </div>
      </div>

      <nav className="sidebar-nav" aria-label="Primary navigation">
        {NAV_ITEMS.map((item) => {
          const Icon = item.icon;
          const isActive = active === item.id;
          return (
            <button
              key={item.id}
              type="button"
              className={`nav-item ${isActive ? "active" : ""}`}
              onClick={() => onSelect(item.id)}
            >
              <Icon size={15} strokeWidth={1.75} className="nav-icon" />
              <span className="nav-label">{item.label}</span>
              <span className="nav-kbd">{item.kbd}</span>
            </button>
          );
        })}
      </nav>

      {onFinishChange && (
        <div className="sidebar-finish" aria-label="Global Hardware Finish">
          <div className="sidebar-finish-title">Hardware Finish</div>
          {FINISHES.map((f) => (
            <button
              key={f.id}
              type="button"
              className={`sidebar-finish-opt ${activeFinish === f.id ? "active" : ""}`}
              onClick={() => onFinishChange(f.id)}
            >
              <span className="sidebar-finish-swatch" style={{ background: f.color }} />
              <span>{f.label}</span>
            </button>
          ))}
        </div>
      )}
    </aside>
  );
}
