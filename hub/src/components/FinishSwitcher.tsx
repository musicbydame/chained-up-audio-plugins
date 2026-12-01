import type { Finish } from "../lib/types";

interface Props {
  active: Finish;
  onChange: (finish: Finish) => void;
}

const FINISHES: { id: Finish; label: string }[] = [
  { id: "chrome", label: "Chrome" },
  { id: "frost", label: "Frost" },
  { id: "lime", label: "Lime" },
];

export function FinishSwitcher({ active, onChange }: Props) {
  return (
    <div>
      <div className="finish-block-label">
        <span>Finish</span>
      </div>
      <div className="finish-pills" style={{ marginTop: 8 }}>
        {FINISHES.map((f) => (
          <button
            key={f.id}
            type="button"
            className={`finish-pill ${active === f.id ? "active" : ""}`}
            onClick={() => onChange(f.id)}
          >
            <span className={`swatch-dot swatch-${f.id}`} />
            <span>{f.label}</span>
          </button>
        ))}
      </div>
    </div>
  );
}
