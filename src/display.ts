import {
  domButtonToLinux,
  domCodeToLinux,
  type WorkerKernel,
} from "../vendor/unkernel/js/web.ts";

export function viewport(canvas: HTMLCanvasElement) {
  const { clientWidth, clientHeight } = canvas;
  const scale = Math.min(
    1,
    4096 / clientWidth,
    4096 / clientHeight,
  );
  return {
    width: Math.max(64, Math.round(clientWidth * scale)),
    height: Math.max(64, Math.round(clientHeight * scale)),
  };
}

export function bindInput(
  canvas: HTMLCanvasElement,
  vm: WorkerKernel,
  ready: () => boolean,
  deleteSelected: () => Promise<void>,
  clearDesktopSelection: () => void,
) {
  function releaseInput() {
    vm.evdev?.releaseAll();
  }
  document.addEventListener("pointerdown", (e) => {
    if (e.target !== canvas) clearDesktopSelection();
  });
  canvas.addEventListener("blur", releaseInput);
  window.addEventListener("blur", releaseInput);
  document.addEventListener("visibilitychange", () => {
    if (document.hidden) releaseInput();
  });
  canvas.onkeydown = canvas.onkeyup = (e) => {
    if (
      ready() &&
      e.code === "Delete" &&
      !e.ctrlKey &&
      !e.altKey &&
      !e.shiftKey &&
      !e.metaKey
    ) {
      e.preventDefault();
      if (e.type === "keydown" && !e.repeat) void deleteSelected();
      return;
    }
    const k = domCodeToLinux(e.code);
    if (k && vm.evdev?.key(k, e.type === "keydown")) e.preventDefault();
  };
  function aim(e: PointerEvent) {
    const rect = canvas.getBoundingClientRect();
    const scale = Math.min(
      rect.width / canvas.width,
      rect.height / canvas.height,
    );
    const width = canvas.width * scale,
      height = canvas.height * scale;
    const x = (e.clientX - rect.left - (rect.width - width) / 2) / width;
    const y = (e.clientY - rect.top - (rect.height - height) / 2) / height;
    if (
      !canvas.hasPointerCapture(e.pointerId) &&
      (x < 0 || x > 1 || y < 0 || y > 1)
    )
      return false;
    // Target pixel centers so quantizing tablet coordinates cannot round down to the previous pixel.
    const px = Math.min(
      canvas.width - 1,
      Math.max(0, Math.floor(x * canvas.width + 1e-8)),
    );
    const py = Math.min(
      canvas.height - 1,
      Math.max(0, Math.floor(y * canvas.height + 1e-8)),
    );
    return vm.evdev?.moveTo(
      (px + 0.5) / canvas.width,
      (py + 0.5) / canvas.height,
    );
  }
  canvas.addEventListener("pointermove", (e) => {
    if (e.isPrimary) aim(e);
  });
  canvas.addEventListener("pointerdown", (e) => {
    if (!e.isPrimary) return;
    canvas.focus({ preventScroll: true });
    const button = domButtonToLinux(e.button);
    if (button === undefined || !aim(e)) return;
    e.preventDefault();
    canvas.setPointerCapture(e.pointerId);
    vm.evdev?.tabletButton(button, true);
  });
  canvas.addEventListener("pointerup", (e) => {
    if (!e.isPrimary) return;
    aim(e);
    const button = domButtonToLinux(e.button);
    if (button !== undefined) vm.evdev?.tabletButton(button, false);
  });
  canvas.addEventListener("pointercancel", releaseInput);
  canvas.addEventListener("lostpointercapture", () => {
    for (const b of [0, 1, 2])
      vm.evdev?.tabletButton(domButtonToLinux(b)!, false);
  });
  canvas.addEventListener("contextmenu", (e) => e.preventDefault());
  canvas.addEventListener(
    "wheel",
    (e) => {
      if (e.deltaY && vm.evdev?.tabletWheel(-Math.sign(e.deltaY)))
        e.preventDefault();
    },
    { passive: false },
  );
}

export function paintFrames(canvas: HTMLCanvasElement, vm: WorkerKernel) {
  const ctx = canvas.getContext("2d", { alpha: true })!;
  let seq = -1;
  let pixels = new ImageData(canvas.width, canvas.height);
  function draw() {
    vm.requestFrame();
    if (vm.frameSeq !== seq) {
      seq = vm.frameSeq;
      const f = vm.frame(pixels.data);
      if (f) {
        if (
          f.data !== pixels.data ||
          f.width !== pixels.width ||
          f.height !== pixels.height
        )
          pixels = new ImageData(
            f.data as Uint8ClampedArray<ArrayBuffer>,
            f.width,
            f.height,
          );
        if (canvas.width !== f.width || canvas.height !== f.height) {
          canvas.width = f.width;
          canvas.height = f.height;
        }
        ctx.putImageData(pixels, 0, 0);
      }
    }
    requestAnimationFrame(draw);
  }
  draw();
}
