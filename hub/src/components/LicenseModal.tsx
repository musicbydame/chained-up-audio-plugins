import { useEffect, useState } from "react";
import { Mail, X } from "lucide-react";

interface Props {
  open: boolean;
  initialPluginId: string | null;
  busy: boolean;
  onClose: () => void;
  onActivate: (email: string, key: string) => Promise<void>;
  onRequestCode: (email: string) => Promise<void>;
}

export function LicenseModal({
  open,
  initialPluginId,
  busy,
  onClose,
  onActivate,
  onRequestCode,
}: Props) {
  const [tab, setTab] = useState<"activate" | "request">("activate");
  const [email, setEmail] = useState("");
  const [key, setKey] = useState("");
  const [err, setErr] = useState<string | null>(null);

  useEffect(() => {
    if (open) {
      setErr(null);
      setKey("");
    }
  }, [open, initialPluginId]);

  if (!open) return null;

  const handleActivate = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!email.trim() || !key.trim()) {
      setErr("Enter both your email and license code.");
      return;
    }
    setErr(null);
    try {
      await onActivate(email.trim(), key.trim());
      onClose();
    } catch (error) {
      setErr(String(error));
    }
  };

  const handleRequest = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!email.trim()) {
      setErr("Enter your email address.");
      return;
    }
    setErr(null);
    try {
      await onRequestCode(email.trim());
      onClose();
    } catch (error) {
      setErr(String(error));
    }
  };

  return (
    <div className="modal-backdrop" onClick={onClose}>
      <div className="modal-panel" onClick={(e) => e.stopPropagation()}>
        <div className="card-header" style={{ marginBottom: 14 }}>
          <h2 className="card-title" style={{ fontSize: 16 }}>
            {tab === "activate" ? "Activate License" : "Request License"}
          </h2>
          <button type="button" className="btn btn-ghost btn-sm" onClick={onClose}>
            <X size={15} />
          </button>
        </div>

        <div className="filter-tabs" style={{ marginBottom: 14 }}>
          <button
            type="button"
            className={`filter-tab ${tab === "activate" ? "active" : ""}`}
            onClick={() => {
              setTab("activate");
              setErr(null);
            }}
          >
            Have a Code
          </button>
          <button
            type="button"
            className={`filter-tab ${tab === "request" ? "active" : ""}`}
            onClick={() => {
              setTab("request");
              setErr(null);
            }}
          >
            Request Code
          </button>
        </div>

        {tab === "activate" ? (
          <form onSubmit={handleActivate} style={{ display: "flex", flexDirection: "column", gap: 10 }}>
            <input
              type="email"
              className="input"
              placeholder="you@email.com"
              value={email}
              onChange={(e) => setEmail(e.target.value)}
              autoFocus
            />
            <input
              type="text"
              className="input mono"
              placeholder="CUA2-..."
              value={key}
              onChange={(e) => setKey(e.target.value)}
              style={{ width: "100%" }}
            />

            {err && (
              <div
                style={{
                  padding: "9px 12px",
                  borderRadius: 7,
                  background: "var(--danger-tint)",
                  border: "1px solid var(--danger-border)",
                  color: "var(--danger)",
                  fontSize: 12.5,
                }}
              >
                {err}
              </div>
            )}

            <div style={{ display: "flex", justifyContent: "flex-end", gap: 8, marginTop: 4 }}>
              <button type="button" className="btn" onClick={onClose}>
                Cancel
              </button>
              <button type="submit" className="btn btn-primary" disabled={busy}>
                {busy ? "Activating…" : "Activate"}
              </button>
            </div>
          </form>
        ) : (
          <form onSubmit={handleRequest} style={{ display: "flex", flexDirection: "column", gap: 10 }}>
            <input
              type="email"
              className="input"
              placeholder="you@email.com"
              value={email}
              onChange={(e) => setEmail(e.target.value)}
              autoFocus
            />

            {err && (
              <div
                style={{
                  padding: "9px 12px",
                  borderRadius: 7,
                  background: "var(--danger-tint)",
                  border: "1px solid var(--danger-border)",
                  color: "var(--danger)",
                  fontSize: 12.5,
                }}
              >
                {err}
              </div>
            )}

            <div style={{ display: "flex", justifyContent: "flex-end", gap: 8, marginTop: 4 }}>
              <button type="button" className="btn" onClick={onClose}>
                Cancel
              </button>
              <button type="submit" className="btn btn-primary" disabled={busy}>
                <Mail size={13} />
                Request Lifetime Code
              </button>
            </div>
          </form>
        )}
      </div>
    </div>
  );
}
