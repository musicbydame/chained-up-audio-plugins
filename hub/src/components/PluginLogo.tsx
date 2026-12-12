import type { CatalogPlugin } from "../lib/types";

// productName is also the on-disk bundle and preset directory. Keep it stable.
const displayNames: Record<string, string> = {
  starburzt: "Bite",
  chronoz: "Cadence",
  implozion: "Inhale",
  tranzit: "Recoil",
  vaultz: "Stash",
  umbra: "Velvet",
  fuzion: "Weld",
};

export function displayName(id: string) {
  return displayNames[id] ?? id.toUpperCase();
}

export function PluginLogo({ catalog }: { catalog: CatalogPlugin }) {
  const name = displayNames[catalog.id];
  if (!name) return <span>{catalog.productName}</span>;
  return <img className="plugin-logo" src={`/assets/brand/${name.toLowerCase()}.svg`} alt={name} />;
}
