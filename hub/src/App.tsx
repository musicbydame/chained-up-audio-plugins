import { useCallback, useEffect, useLayoutEffect, useState } from "react";
import { flushSync } from "react-dom";
import { getVersion } from "@tauri-apps/api/app";
import { listen } from "@tauri-apps/api/event";
import { getCurrent } from "@tauri-apps/plugin-deep-link";
import type {
  FinderTarget,
  Finish,
  NavScreen,
  PluginFormat,
  SuiteState,
} from "./lib/types";
import {
  activateLicenseKey,
  deactivateMachine,
  getSuiteState,
  installPlugin,
  isTauriRuntime,
  refreshAuCache,
  requestFriendLicense,
  revealInFinder,
  setFinish,
  startTrial,
  uninstallPlugin,
} from "./lib/tauri";
import { LicenseModal } from "./components/LicenseModal";
import { finishIcon } from "./components/PluginCard";
import { PluginsView } from "./views/PluginsView";
import { LicensesView } from "./views/LicensesView";
import { SuiteView } from "./views/SuiteView";

const NAV: [NavScreen, string][] = [
  ["plugins", "Plugins"],
  ["licenses", "Licenses"],
  ["suite", "Settings"],
];

export function App() {
  const [version, setVersion] = useState<string | null>(null);
  const [screen, setScreen] = useState<NavScreen>("plugins");
  const [suite, setSuite] = useState<SuiteState | null>(null);
  const [loading, setLoading] = useState(true);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [toast, setToast] = useState<string | null>(null);

  const [licenseModalOpen, setLicenseModalOpen] = useState(false);
  const [licenseModalPlugin, setLicenseModalPlugin] = useState<string | null>(null);

  const finish: Finish = suite?.activeFinish ?? "frost";
  const lic = suite?.licenseSummary;
  const licensed = !!lic && lic.licensePresent && lic.signatureValid && lic.machineMatch;

  const notify = useCallback((msg: string) => {
    setToast(msg);
  }, []);

  useEffect(() => {
    if (!toast) return;
    const t = window.setTimeout(() => setToast(null), 3000);
    return () => window.clearTimeout(t);
  }, [toast]);

  const loadState = useCallback(async () => {
    try {
      const state = await getSuiteState();
      setSuite(state);
      setError(null);
    } catch (e) {
      setError(String(e));
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    loadState();
    if (isTauriRuntime()) getVersion().then(setVersion).catch(() => {});
  }, [loadState]);

  useLayoutEffect(() => {
    document.documentElement.setAttribute("data-finish", finish);
  }, [finish]);

  useEffect(() => {
    if (!isTauriRuntime()) return;
    let unlisten: (() => void) | undefined;
    listen<string>("deep-link-activate", (event) => {
      setLicenseModalPlugin(event.payload || null);
      setLicenseModalOpen(true);
    }).then((fn) => {
      unlisten = fn;
    });
    // a link that cold-launched the Hub arrives before this listener exists, so read it here
    getCurrent()
      .then((urls) => {
        const url = urls?.map((u) => new URL(u)).find((u) => u.protocol === "chainedup:" && u.host === "activate");
        if (!url) return;
        setLicenseModalPlugin(url.searchParams.get("plugin")?.trim().toLowerCase() || null);
        setLicenseModalOpen(true);
      })
      .catch(() => {});
    return () => {
      unlisten?.();
    };
  }, []);

  useEffect(() => {
    const onKeyDown = (e: KeyboardEvent) => {
      if (!e.metaKey) return;
      if (e.key === "1") {
        e.preventDefault();
        setScreen("plugins");
      } else if (e.key === "2") {
        e.preventDefault();
        setScreen("licenses");
      } else if (e.key === "3") {
        e.preventDefault();
        setScreen("suite");
      } else if (e.key.toLowerCase() === "r") {
        e.preventDefault();
        loadState().then(() => notify("Rescanned"));
      }
    };
    window.addEventListener("keydown", onKeyDown);
    return () => window.removeEventListener("keydown", onKeyDown);
  }, [loadState, notify]);

  const handleFinishChange = async (finish: Finish) => {
    try {
      await setFinish(finish);
      const update = () => setSuite((prev) => (prev ? { ...prev, activeFinish: finish } : prev));
      if (document.startViewTransition && !window.matchMedia("(prefers-reduced-motion: reduce)").matches)
        document.startViewTransition(() => flushSync(update));
      else update();
      notify(`Finish: ${finish.toUpperCase()}`);
    } catch (e) {
      notify(String(e));
    }
  };

  const handleInstall = async (pluginId: string, formats: PluginFormat[]) => {
    setBusy(true);
    notify(`Installing ${pluginId.toUpperCase()}…`);
    try {
      const res = await installPlugin(pluginId, formats, { kind: "localBuild" });
      await loadState();
      notify(res.message);
    } catch (e) {
      notify(String(e));
    } finally {
      setBusy(false);
    }
  };

  const handleUninstall = async (pluginId: string, formats: PluginFormat[]) => {
    setBusy(true);
    try {
      await uninstallPlugin(pluginId, formats);
      await loadState();
      notify(`Uninstalled ${pluginId.toUpperCase()}`);
    } catch (e) {
      notify(String(e));
    } finally {
      setBusy(false);
    }
  };

  const handleStartTrial = async (licenseProductId: string) => {
    setBusy(true);
    try {
      await startTrial(licenseProductId);
      await loadState();
      notify(`14-day trial started`);
    } catch (e) {
      notify(String(e));
    } finally {
      setBusy(false);
    }
  };

  const handleActivateKey = async (email: string, key: string) => {
    setBusy(true);
    try {
      await activateLicenseKey(email, key);
      await loadState();
      notify("Lifetime license activated");
    } finally {
      setBusy(false);
    }
    // came here from a plug-in's Download button: finish what they asked for and install it
    const target = suite?.plugins.find(
      (p) => p.catalog.id === licenseModalPlugin || p.catalog.licenseProductId === licenseModalPlugin,
    );
    if (target && !target.vst3.installed && !target.au.installed) {
      setLicenseModalOpen(false);
      await handleInstall(target.catalog.id, target.catalog.formats);
    }
  };

  const handleRequestCode = async (email: string) => {
    setBusy(true);
    try {
      const msg = await requestFriendLicense(email);
      notify(msg);
    } finally {
      setBusy(false);
    }
  };

  const handleDeactivate = async () => {
    setBusy(true);
    try {
      await deactivateMachine();
      await loadState();
      notify("Deactivated");
    } catch (e) {
      notify(String(e));
    } finally {
      setBusy(false);
    }
  };

  const handleRefreshAuCache = async () => {
    setBusy(true);
    try {
      await refreshAuCache();
      notify("AU cache refreshed");
    } catch (e) {
      notify(String(e));
    } finally {
      setBusy(false);
    }
  };

  const handleReveal = async (target: FinderTarget) => {
    try {
      await revealInFinder(target);
    } catch (e) {
      notify(String(e));
    }
  };

  return (
    <div className="app-shell">
      <div className="chassis-top-edge" />
      <header className="hub-header" data-tauri-drag-region>
        <div className="header-left" data-tauri-drag-region>
          <div className="brand-mark">
            <img src={finishIcon("/assets/icons/hub.png", finish)} alt="" />
          </div>
          <span className="brand-wordmark" data-tauri-drag-region>
            Chained Up Audio Hub
          </span>
        </div>

        <nav className="seg-rocker" aria-label="Primary navigation">
          {NAV.map(([id, label], i) => (
            <button
              key={id}
              type="button"
              className={`seg-btn ${screen === id ? "is-on" : ""}`}
              aria-current={screen === id ? "page" : undefined}
              title={`⌘${i + 1}`}
              onClick={() => setScreen(id)}
            >
              {label}
            </button>
          ))}
        </nav>

        <div className="header-right">
          <button
            type="button"
            className="btn"
            disabled={busy}
            onClick={() => loadState().then(() => notify("Rescanned"))}
          >
            Rescan
          </button>
          <button
            type="button"
            className="btn btn-primary"
            onClick={() => {
              setLicenseModalPlugin(null);
              setLicenseModalOpen(true);
            }}
          >
            Activate Key
          </button>
        </div>
      </header>

      <main className="main-scroll">
        {loading ? (
          <div className="card" style={{ color: "var(--dim)" }}>
            Loading…
          </div>
        ) : error || !suite ? (
          <div className="card" style={{ color: "var(--danger)" }}>
            {error ?? "Unable to load Hub."}
          </div>
        ) : screen === "plugins" ? (
          <PluginsView
            suite={suite}
            busy={busy}
            onInstall={handleInstall}
            onUninstall={handleUninstall}
            onStartTrial={handleStartTrial}
            onOpenActivate={(pid) => {
              setLicenseModalPlugin(pid);
              setLicenseModalOpen(true);
            }}
            onRevealPresets={(productName) =>
              handleReveal({ kind: "pluginPresets", productName })
            }
          />
        ) : screen === "licenses" ? (
          <LicensesView
            suite={suite}
            busy={busy}
            onActivateKey={handleActivateKey}
            onRequestCode={handleRequestCode}
            onDeactivate={handleDeactivate}
            onReveal={handleReveal}
            onNotify={notify}
          />
        ) : (
          <SuiteView
            suite={suite}
            busy={busy}
            onFinishChange={handleFinishChange}
            onReveal={handleReveal}
            onRefreshAuCache={handleRefreshAuCache}
            onNotify={notify}
          />
        )}
      </main>

      <footer className="hub-footer">
        <span className={`telemetry ${licensed ? "is-live" : ""}`}>
          {!suite ? "" : licensed ? "Licensed" : lic?.licensePresent ? "License invalid" : "Not activated"}
        </span>
        <div className="footer-brand">
          <span>CHAINED UP AUDIO</span>
          <svg viewBox="0 0 24 24" aria-hidden="true">
            <path d="M12 1 L13.8 10.2 L23 12 L13.8 13.8 L12 23 L10.2 13.8 L1 12 L10.2 10.2 Z" />
          </svg>
        </div>
        <span className="telemetry footer-right">{version && `Hub v${version}`}</span>
      </footer>

      <LicenseModal
        open={licenseModalOpen}
        initialPluginId={licenseModalPlugin}
        busy={busy}
        onClose={() => setLicenseModalOpen(false)}
        onActivate={handleActivateKey}
        onRequestCode={handleRequestCode}
      />

      {toast && <div className="toast">{toast}</div>}
    </div>
  );
}
