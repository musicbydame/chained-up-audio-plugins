import { KeyRound, Layers, Sliders } from "lucide-react";
import type { Finish, NavScreen } from "../lib/types";

interface Props {
  active: NavScreen;
  finish: Finish;
  onSelect: (screen: NavScreen) => void;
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

export function Sidebar({ active, finish, onSelect }: Props) {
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
            src={`/assets/finish/mark-${finish}.png`}
            alt=""
            className="brand-logo"
          />
          <span className="brand-name">Chained Up Audio Hub</span>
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
    </aside>
  );
}
