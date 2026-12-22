import type { CatalogPlugin } from "../lib/types";

export function displayName(id: string) {
  return id.charAt(0).toUpperCase() + id.slice(1);
}

export function PluginLogo({ catalog }: { catalog: CatalogPlugin }) {
  return <img className="plugin-logo" src={`/assets/brand/${catalog.id}.svg`} alt={catalog.productName} />;
}
