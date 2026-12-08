import type { ReactNode } from "react";

interface Props {
  label: string;
  children: ReactNode;
  mono?: boolean;
}

export function DetailRow({ label, children, mono }: Props) {
  return (
    <div className="row-item">
      <span style={{ color: "var(--dim)", flexShrink: 0 }}>{label}</span>
      <div
        className={mono ? "mono" : undefined}
        style={{
          display: "flex",
          alignItems: "center",
          gap: 6,
          minWidth: 0,
          fontSize: mono ? 12.5 : undefined,
          overflowWrap: "anywhere",
          textAlign: "right",
        }}
      >
        {children}
      </div>
    </div>
  );
}

export function formatDate(iso: string | null | undefined): string {
  if (!iso) return "—";
  const d = new Date(iso);
  return Number.isNaN(d.getTime())
    ? iso
    : d.toLocaleDateString(undefined, { year: "numeric", month: "short", day: "numeric" });
}
