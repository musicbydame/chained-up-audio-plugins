import { useMemo, useState } from "react";
import { CheckCircle2, Copy, Mail, ShieldAlert } from "lucide-react";
import type { SuiteState } from "../lib/types";

interface Props {
  suite: SuiteState;
  busy: boolean;
  onActivateKey: (email: string, key: string) => Promise<void>;
  onRequestCode: (email: string) => Promise<void>;
  onDeactivate: () => Promise<void>;
  onNotify: (msg: string) => void;
}

export function LicensesView({
  suite,
  busy,
  onActivateKey,
  onRequestCode,
  onDeactivate,
  onNotify,
}: Props) {
  const [emailInput, setEmailInput] = useState("");
  const [serialInput, setSerialInput] = useState("");

  const uniqueProducts = useMemo(() => {
    const seen = new Set<string>();
    return suite.plugins.filter((p) => {
      if (seen.has(p.catalog.licenseProductId)) return false;
      seen.add(p.catalog.licenseProductId);
      return true;
    });
  }, [suite.plugins]);

  const handleCopyMachineId = async () => {
    try {
      await navigator.clipboard.writeText(suite.machineIdShort);
      onNotify("Copied Machine ID");
    } catch {
      onNotify(suite.machineIdShort);
    }
  };

  const handleRedeem = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!emailInput.trim() || !serialInput.trim()) {
      onNotify("Enter your email and license code");
      return;
    }
    try {
      await onActivateKey(emailInput.trim(), serialInput.trim());
      setSerialInput("");
    } catch (err) {
      onNotify(String(err));
    }
  };

  const handleRequest = async () => {
    if (!emailInput.trim()) {
      onNotify("Enter your email address first");
      return;
    }
    try {
      await onRequestCode(emailInput.trim());
    } catch (err) {
      onNotify(String(err));
    }
  };

  const lic = suite.licenseSummary;
  const active = lic.licensePresent && lic.signatureValid && lic.machineMatch;

  return (
    <div style={{ display: "flex", flexDirection: "column", gap: 18 }}>
      <header className="screen-header" style={{ marginBottom: 4 }}>
        <h1 className="screen-title">Licenses</h1>
        {lic.licensePresent && (
          <button
            type="button"
            className="btn btn-danger btn-sm"
            disabled={busy}
            onClick={onDeactivate}
          >
            Deactivate Mac
          </button>
        )}
      </header>

      <div style={{ display: "grid", gridTemplateColumns: "1fr 1fr", gap: 14 }}>
        <section className="card">
          <div className="card-header">
            <h2 className="card-title">This Mac</h2>
            {active ? (
              <span className="tag tag-ok">
                <CheckCircle2 size={12} />
                Lifetime
              </span>
            ) : lic.licensePresent ? (
              <span className="tag tag-danger">
                <ShieldAlert size={12} />
                Invalid
              </span>
            ) : (
              <span className="tag">Not Activated</span>
            )}
          </div>

          <div className="row-list">
            <div className="row-item">
              <span style={{ color: "var(--dim)" }}>Email</span>
              <span>{lic.ownerEmail ?? "—"}</span>
            </div>
            <div className="row-item">
              <span style={{ color: "var(--dim)" }}>Machine ID</span>
              <div style={{ display: "flex", alignItems: "center", gap: 6 }}>
                <span className="mono" style={{ fontSize: 12.5 }}>
                  {suite.machineIdShort}
                </span>
                <button
                  type="button"
                  className="btn btn-ghost btn-sm"
                  onClick={handleCopyMachineId}
                  aria-label="Copy Machine ID"
                >
                  <Copy size={13} />
                </button>
              </div>
            </div>
          </div>
        </section>

        <section className="card">
          <div className="card-header">
            <h2 className="card-title">Activate</h2>
          </div>
          <form onSubmit={handleRedeem} style={{ display: "flex", flexDirection: "column", gap: 10 }}>
            <input
              type="email"
              className="input"
              placeholder="you@email.com"
              value={emailInput}
              onChange={(e) => setEmailInput(e.target.value)}
            />
            <input
              type="text"
              className="input mono"
              placeholder="CUA2-..."
              value={serialInput}
              onChange={(e) => setSerialInput(e.target.value)}
            />
            <div style={{ display: "flex", gap: 8 }}>
              <button type="submit" className="btn btn-primary" disabled={busy}>
                Activate
              </button>
              <button type="button" className="btn" disabled={busy} onClick={handleRequest}>
                <Mail size={13} />
                Request Code
              </button>
            </div>
          </form>
        </section>
      </div>

      <section className="card">
        <div className="card-header">
          <h2 className="card-title">Entitlements</h2>
        </div>
        <div className="row-list">
          {uniqueProducts.map((p) => (
            <div className="row-item" key={p.catalog.licenseProductId}>
              <div style={{ display: "flex", alignItems: "center", gap: 10 }}>
                <img
                  src={p.catalog.iconPath}
                  alt={p.catalog.productName}
                  style={{ width: 26, height: 26, borderRadius: 6 }}
                />
                <span style={{ fontWeight: 500 }}>{p.catalog.productName}</span>
              </div>
              {p.entitlement.tier === "owned" ? (
                <span className="tag tag-ok">Owned</span>
              ) : p.entitlement.tier === "trial" ? (
                <span className="tag tag-warn">Trial · {p.entitlement.daysRemaining} days left</span>
              ) : p.entitlement.tier === "expired" ? (
                <span className="tag tag-danger">Trial ended</span>
              ) : (
                <span className="tag">Locked</span>
              )}
            </div>
          ))}
        </div>
      </section>
    </div>
  );
}
