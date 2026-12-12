import { memo } from "react";

// A compact signature for each processor, sampled once per card.
function sample(id: string, x: number, layer: number) {
  const { sin, cos, exp, PI } = Math;
  const peak = (center: number, width: number) => exp(-(((x - center) / width) ** 2));
  const wave = (cycles: number) => sin(2 * PI * cycles * x + layer * 2.1);
  switch (id) {
    case "umbra":
      return 1.45 * peak(.29,.055) + 1.15 * peak(.43,.033) + .93 * peak(.52,.026)
        + .81 * peak(.59,.023) + .72 * peak(.73,.09) + .14 * peak(.67,.16) * wave(18) - .53;
    case "tranzit":
      // Start at the downbeat and drop from the click into the sub tail.
      return Math.exp(-4.35 * x) * sin(2 * PI * (23.23 * x + 2.8 * (1 - exp(-19.35 * x))) + layer);
    case "fuzion":
      return (wave(2.1 + layer * .55) * .68 + cos(x * 19 - layer * 2) * .43) * peak(.5,.4);
    case "implozion":
      return (x < .75 ? x * x * 1.45 : exp(-19 * (x - .75))) * sin(290 * x + layer * 3);
    case "starburzt":
      return (peak(.26,.05) + .72 * peak(.48,.06) + .52 * peak(.7,.06)) * wave(14 + layer * .4);
    case "chronoz":
      return (peak(.21,.055) + .75 * peak(.34,.04) + .88 * peak(.55,.08) + peak(.76,.06)) * wave(54 + layer);
    default:
      return exp(-5 * ((x * 8) % 1)) * wave(48 + layer);
  }
}

export const CardWaveform = memo(function CardWaveform({ id }: { id: string }) {
  return (
    <svg className="card-wave" data-plugin={id} aria-hidden="true" viewBox="0 0 280 60" preserveAspectRatio="none" fill="none" stroke="currentColor">
      <path opacity=".24" d="M0 30H280" />
      {Array.from({ length: 10 }, (_, i) => {
        const points = Array.from({ length: 281 }, (_, x) => {
          const y = 30 - 21 * sample(id, x / 280, i / 9) * (1 - i * .04);
          return `${x},${y.toFixed(2)}`;
        });
        return (
          <polyline key={i} points={points.join(" ")} vectorEffect="non-scaling-stroke"
            stroke={i ? "currentColor" : "var(--acc)"} strokeWidth={i ? .85 : 1.35}
            opacity={i ? .47 - i * .038 : .96} style={{ animationDelay: `${i * 15}ms` }} />
        );
      })}
    </svg>
  );
});
