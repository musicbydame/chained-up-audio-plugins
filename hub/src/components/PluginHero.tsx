import { ChevronLeft, ChevronRight, Trash2 } from "lucide-react";
import { Formats, type FormatProps } from "./Formats";
import { displayName } from "./PluginLogo";
import { EditorPreview } from "./EditorPreview";

const highlights: Record<string, string[]> = {
  umbra: ["Dynamic resonance suppression", "Adjustable low and high cuts"],
  tranzit: ["Draw your own ducking curve", "Trigger from the sidechain or tempo"],
  fuzion: ["Linked compression and phase alignment", "Harmonic bridge with a cohesion meter"],
  implozion: ["Seven reverb spaces", "Tempo-synced swells and accelerating tremolo"],
  starburzt: ["Adaptive attack detection by frequency band", "Cut clicks or boost punch"],
  chronoz: ["Automatic tempo detection", "Drag the aligned WAV into your DAW"],
  vaultz: ["Splice, iCloud Drive and local folders", "Tempo-synced audition and drag to DAW"],
};

const summaries: Record<string, string> = {
  chronoz: "Aligns a vocal to your project tempo while preserving the attack of each syllable.",
  vaultz: "Organizes your samples by pack, type and subtype so you can audition loops in time with your session.",
};

interface Props extends FormatProps {
  busy: boolean;
  onInstall: () => void;
  onUninstall: () => void;
  onActivate: () => void;
  onPreview: () => void;
  onRevealPresets: () => void;
  onStep?: (direction: number) => void;
  paused: boolean;
  logo?: string;
  release?: { date: string; size: string };
}

export function PluginHero(props: Props) {
  const { plugin, selectedFormats, busy, onStep, release } = props;
  const { catalog, vst3, au, entitlement, updateAvailable, presetCount } = plugin;
  const { id, category, role, formats } = catalog;
  const name = displayName(id);
  const installed = formats.filter(fmt => plugin[fmt].installed);
  const removable = selectedFormats.filter(fmt => plugin[fmt].installed);
  const missing = selectedFormats.some(fmt => !plugin[fmt].installed);
  const activate = !updateAvailable && !missing && entitlement.tier !== "owned";
  const action = updateAvailable ? "Update" : missing ? "Install" : activate ? "Activate" : "Reinstall";
  const license = {
    owned: "Lifetime", locked: "Not owned", expired: "Trial ended",
    trial: `Trial · ${entitlement.daysRemaining ?? 14}d left`,
  }[entitlement.tier];

  const kind = id === "umbra" ? "EQ / Resonance" : category;

  return (
    <article className="plugin-hero" aria-label={name}>
      <div key={id} className="hero-info">
        <div className="hero-heading">
          <span className="hero-mark" aria-hidden="true">
            <img src={props.logo ?? `/assets/brand/${name.toLowerCase()}.svg`} alt="" />
          </span>
          <div>
            <h2>{name} <small>V{vst3.version ?? au.version ?? catalog.version}</small></h2>
            <div className="hero-category">
              <span>{kind} · {role}</span>
              <span className="hero-license">{license}</span>
            </div>
          </div>
        </div>
        <p>{summaries[id] ?? catalog.description}</p>
        <dl>
          <div><dt>{release ? "Released" : "Status"}</dt>
            <dd>{release?.date ?? (updateAvailable ? "Update available" : installed.length ? "Installed" : "Not installed")}</dd></div>
          <div><dt>{release ? "Size" : "Formats"}</dt>
            <dd>{release?.size ?? formats.join(" + ")}</dd></div>
          <div><dt>Presets</dt><dd>{catalog.supportsPresets ? `${presetCount} ${release ? "included" : "local"}` : "—"}</dd></div>
        </dl>
        <h3>Highlights</h3>
        <ul>{highlights[id]?.map(item => <li key={item}>{item}</li>)}</ul>
        <div className="hero-actions">
          <Formats {...props} />
          {catalog.supportsPresets && (
            <button className="hero-presets" onClick={props.onRevealPresets}>
              {presetCount} {presetCount === 1 ? "preset" : "presets"}
            </button>
          )}
          <span className="hero-spacer" />
          {!!removable.length && (
            <button className="hero-remove" disabled={busy} onClick={props.onUninstall}
              aria-label={`Uninstall ${name} ${removable.join(" and ")}`} title="Uninstall selected formats">
              <Trash2 size={15} />
            </button>
          )}
          <button className={`btn btn-sm ${action === "Reinstall" ? "" : "btn-primary"}`}
            disabled={busy} onClick={activate ? props.onActivate : props.onInstall}>{action}</button>
        </div>
      </div>
      <div className="hero-stage">
        <button className="hero-zoom" aria-label={`Enlarge ${name} preview`} onClick={props.onPreview}>
          <EditorPreview key={id} plugin={plugin} paused={props.paused} />
        </button>
        {onStep && <>
          <button className="hero-prev" aria-label="Previous featured plugin" onClick={() => onStep(-1)}><ChevronLeft size={18} /></button>
          <button className="hero-next" aria-label="Next featured plugin" onClick={() => onStep(1)}><ChevronRight size={18} /></button>
        </>}
      </div>
    </article>
  );
}
