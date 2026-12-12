import { useEffect, useRef } from "react";
import type { PluginState } from "../lib/types";
import { displayName } from "./PluginLogo";
import { animateEditor } from "../lib/editorMotion";

export function EditorPreview({ plugin, paused = false }: { plugin: PluginState; paused?: boolean }) {
  const canvas = useRef<HTMLCanvasElement>(null);
  const image = useRef<HTMLImageElement>(null);
  const { id, previewPath } = plugin.catalog;
  useEffect(() => {
    if (!paused) return animateEditor(canvas.current!, image.current!, id);
  }, [id, previewPath, paused]);

  return (
    <span className="editor-preview">
      <img ref={image} src={previewPath} alt={displayName(id) + " interface"} />
      <canvas ref={canvas} aria-hidden="true" />
    </span>
  );
}
