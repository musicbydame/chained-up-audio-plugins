import { useEffect, useState } from "react";
import { Copy, Mail, X } from "lucide-react";

// must match ISSUER_EMAIL and the subject in license.rs; the code mailer searches for this subject
const REQUEST_TO = "musicbydame.us@gmail.com";
const REQUEST_SUBJECT = "Chained Up Audio Lifetime License Request";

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
  const [copied, setCopied] = useState(false);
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
              placeholder="CUAP-..."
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

            <p style={{ margin: 0, fontSize: 12.5, lineHeight: 1.5, color: "var(--dim)" }}>
              This opens your mail app with the request ready to send. No mail app (Gmail in a
              browser)? Copy the request and email it to <b style={{ color: "var(--ink)" }}>{REQUEST_TO}</b>{" "}
              with the subject “{REQUEST_SUBJECT}”.
            </p>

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
              <button
                type="button"
                className="btn"
                onClick={async () => {
                  const who = email.trim().toLowerCase();
                  const text = `To: ${REQUEST_TO}\nSubject: ${REQUEST_SUBJECT}\n\nPlease send my Chained Up Audio lifetime license code for this email:\n\nEmail: ${who || "you@email.com"}\n`;
                  try {
                    await navigator.clipboard.writeText(text);
                    setErr(null);
                    setCopied(true);
                  } catch {
                    setErr(`Couldn't copy. Email ${REQUEST_TO} with the subject above and "Email: ${who}".`);
                  }
                }}
              >
                <Copy size={13} />
                {copied ? "Copied" : "Copy Request"}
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
