import { useEffect, useRef, useState } from "react";
import type { PluginState } from "../lib/types";
import { displayName } from "./PluginLogo";

export function EditorPreview({ plugin, paused = false }: { plugin: PluginState; paused?: boolean }) {
  const video = useRef<HTMLVideoElement>(null);
  const [src, setSrc] = useState<string>();
  const [ready, setReady] = useState(false);
  const { id, previewPath } = plugin.catalog;

  // The app's asset protocol can't serve byte ranges, which WebKit needs for video, so play a blob.
  useEffect(() => {
    const abort = new AbortController();
    let url: string | undefined;
    setReady(false);
    fetch(previewPath.replace(".png", ".mp4"), { signal: abort.signal })
      .then(r => (r.ok ? r.blob() : Promise.reject(r.status)))
      .then(blob => {
        if (!abort.signal.aborted) setSrc(url = URL.createObjectURL(blob));
      })
      .catch(() => {}); // the screenshot stays up
    return () => {
      abort.abort();
      setSrc(undefined);
      if (url) URL.revokeObjectURL(url);
    };
  }, [previewPath]);

  // Play only while the Hub is in front and the preview is on screen.
  useEffect(() => {
    const el = video.current!;
    const reduced = matchMedia("(prefers-reduced-motion: reduce)");
    let visible = false;
    const sync = () => {
      if (visible && !paused && !document.hidden && document.hasFocus() && !reduced.matches) el.play().catch(() => {});
      else el.pause();
    };
    const observer = new IntersectionObserver(([entry]) => {
      visible = entry.isIntersecting;
      sync();
    });
    observer.observe(el);
    const listeners = new AbortController();
    const options = { signal: listeners.signal };
    reduced.addEventListener("change", sync, options);
    document.addEventListener("visibilitychange", sync, options);
    window.addEventListener("blur", sync, options);
    window.addEventListener("focus", sync, options);
    return () => {
      observer.disconnect();
      listeners.abort();
      el.pause();
    };
  }, [src, paused]);

  return (
    <span className="editor-preview">
      <img src={previewPath} alt={displayName(id) + " interface"} />
      <video
        ref={video} src={src} muted loop playsInline aria-hidden="true" tabIndex={-1}
        data-ready={ready || undefined} onPlaying={() => setReady(true)}
      />
    </span>
  );
}
