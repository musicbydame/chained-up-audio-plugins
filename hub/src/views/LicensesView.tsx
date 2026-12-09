import { useMemo, useState } from "react";
import { CheckCircle2, Copy, FolderOpen, Mail, ShieldAlert } from "lucide-react";
import type { FinderTarget, SuiteState } from "../lib/types";
import { DetailRow, formatDate } from "../components/DetailRow";
import { finishIcon } from "../components/PluginCard";

interface Props {
  suite: SuiteState;
  busy: boolean;
  onActivateKey: (email: string, key: string) => Promise<void>;
  onRequestCode: (email: string) => Promise<void>;
  onDeactivate: () => Promise<void>;
  onReveal: (target: FinderTarget) => void;
  onNotify: (msg: string) => void;
}

export function LicensesView({
  suite,
  busy,
  onActivateKey,
  onRequestCode,
  onDeactivate,
  onReveal,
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

  const copy = async (value: string, label: string) => {
    try {
      await navigator.clipboard.writeText(value);
      onNotify(`Copied ${label}`);
    } catch {
      onNotify(value);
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

      <div className="kpi-grid" style={{ marginBottom: 0 }}>
        {[
          ["Owned", lic.ownedCount],
          ["Trial", lic.trialCount],
          ["Trial Ended", lic.expiredCount],
          ["Locked", lic.lockedCount],
        ].map(([label, n]) => (
          <div className="kpi-card" key={label}>
            <div className="kpi-label">{label}</div>
            <div className="kpi-value">{n}</div>
          </div>
        ))}
      </div>

      <div style={{ display: "grid", gridTemplateColumns: "1fr 1fr", gap: 14, alignItems: "start" }}>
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
            <DetailRow label="Email">{lic.ownerEmail ?? "—"}</DetailRow>
            <DetailRow label="License ID" mono>
              {lic.licenseId ?? "—"}
              {lic.licenseId && (
                <button
                  type="button"
                  className="btn btn-ghost btn-sm"
                  onClick={() => copy(lic.licenseId!, "License ID")}
                  aria-label="Copy License ID"
                >
                  <Copy size={13} />
                </button>
              )}
            </DetailRow>
            <DetailRow label="Issued">{formatDate(lic.issuedAt)}</DetailRow>
            <DetailRow label="Signature">
              {!lic.licensePresent ? "—" : lic.signatureValid ? (
                <span className="tag tag-ok">Valid</span>
              ) : (
                <span className="tag tag-danger">Invalid</span>
              )}
            </DetailRow>
            <DetailRow label="Bound to this Mac">
              {!lic.licensePresent ? "—" : lic.machineMatch ? (
                <span className="tag tag-ok">Yes</span>
              ) : (
                <span className="tag tag-danger">No</span>
              )}
            </DetailRow>
            <DetailRow label="Machine ID" mono>
              {suite.machineIdShort}
              <button
                type="button"
                className="btn btn-ghost btn-sm"
                onClick={() => copy(suite.machineId, "Machine ID")}
                aria-label="Copy Machine ID"
              >
                <Copy size={13} />
              </button>
            </DetailRow>
            <DetailRow label="License File" mono>
              {lic.licensePath}
              {lic.licensePresent && (
                <button
                  type="button"
                  className="btn btn-ghost btn-sm"
                  onClick={() => onReveal({ kind: "path", path: lic.licensePath })}
                  aria-label="Show license file in Finder"
                >
                  <FolderOpen size={13} />
                </button>
              )}
            </DetailRow>
            {lic.error && (
              <DetailRow label="Error">
                <span style={{ color: "var(--danger)" }}>{lic.error}</span>
              </DetailRow>
            )}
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
              placeholder="CUAP-..."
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
                  src={finishIcon(p.catalog.iconPath, suite.activeFinish)}
                  alt={p.catalog.productName}
                  className="row-icon"
                />
                <span style={{ fontWeight: 500 }}>{p.catalog.productName}</span>
                <span className="mono" style={{ fontSize: 12, color: "var(--faint)" }}>
                  v{p.catalog.version}
                </span>
              </div>
              <div style={{ display: "flex", alignItems: "center", gap: 10 }}>
                {p.entitlement.expiresAt && (
                  <span style={{ fontSize: 12.5, color: "var(--dim)" }}>
                    {p.entitlement.tier === "expired" ? "Ended" : "Ends"} {formatDate(p.entitlement.expiresAt)}
                  </span>
                )}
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
            </div>
          ))}
        </div>
      </section>
    </div>
  );
}
