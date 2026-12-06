import { onSettled } from "solid-js";
import type { SurfaceOpen } from "./launch";

interface ThumbnailProps {
  surface: SurfaceOpen;
  title: string;
  icon?: string;
  select: () => void;
  close: () => void;
  peek: (enabled: boolean) => void;
}

export function WindowThumbnail(props: ThumbnailProps) {
  let thumbnail!: HTMLCanvasElement;
  onSettled(() => {
    const source = props.surface.canvas;
    const context = thumbnail.getContext("2d")!;
    let frame = 0;
    function draw() {
      frame = 0;
      const scale =
        Math.min(192 / source.width, 112 / source.height) * devicePixelRatio;
      const width = Math.max(1, Math.round(source.width * scale));
      const height = Math.max(1, Math.round(source.height * scale));
      if (width !== thumbnail.width || height !== thumbnail.height) {
        thumbnail.width = width;
        thumbnail.height = height;
      }
      context.clearRect(0, 0, width, height);
      context.drawImage(source, 0, 0, width, height);
    }
    draw();
    const unsubscribe = props.surface.onPaint(() => {
      frame ||= requestAnimationFrame(draw);
    });
    return () => {
      unsubscribe();
      cancelAnimationFrame(frame);
    };
  });
  return (
    <div
      class="execute-thumbnail"
      onPointerEnter={() => props.peek(true)}
      onPointerLeave={() => props.peek(false)}
    >
      <button
        class="execute-thumbnail-select"
        aria-label={props.title}
        onClick={props.select}
      >
        <span class="execute-thumbnail-title">
          <span class="execute-app-icon" aria-hidden="true">
            {props.icon ? <img src={props.icon} alt="" /> : <i />}
          </span>
          <span>{props.title}</span>
        </span>
        <span class="execute-thumbnail-image">
          <canvas ref={thumbnail} />
        </span>
      </button>
      <button
        class="execute-thumbnail-close"
        aria-label={`Close ${props.title}`}
        onClick={props.close}
      >
        ×
      </button>
    </div>
  );
}
