import { diskSpecs, prepareDisk, runtimeAsset } from "./disk";
import { bindInput, paintFrames, viewport } from "./display";
import {
  unpack,
  installedPackages,
  guestCommand,
  installPackage,
  removePackage,
  publishIcons,
} from "./imports.ts";
import * as library from "./library.ts";
import {
  createKernel,
  createAudioOut,
  domCodeToLinux,
} from "../vendor/unkernel/js/web.ts";
import type { WorkerKernel } from "../vendor/unkernel/js/web.ts";

const bootSteps = [
  "Start the Linux kernel",
  "Prepare the virtual disk",
  "Start the X server",
  "Start the Wine desktop",
  "Load the desktop launcher",
] as const;

const restartSteps = ["Stop Wine", "Save the disk"] as const;

export interface LoadingProgress {
  step: number;
  steps: readonly string[];
  percent?: number;
}

export function bootProgress(step: 1 | 2 | 3 | 4 | 5, percent?: number): LoadingProgress {
  return { step, steps: bootSteps, percent };
}

interface DesktopView {
  loading(value: LoadingProgress | null): void;
  importing(value: boolean): void;
  restarting(value: boolean): void;
  sound(value: boolean): void;
}

export function createDesktop(canvas: HTMLCanvasElement, view: DesktopView) {
  const audio = createAudioOut();
  let vm: WorkerKernel,
    active = false,
    ready = false;
  const installed = new Set<number>();
  const updates = new BroadcastChannel("wine-preview-attachments");
  let queue = Promise.resolve();
  let resolveReady!: () => void, rejectReady!: (reason: unknown) => void;
  const desktopReady = new Promise<void>((resolve, reject) => {
    resolveReady = resolve;
    rejectReady = reject;
  });
  desktopReady.catch(() => {});
  function schedule(task: () => Promise<void>) {
    queue = queue.then(task).catch((e) => {
      console.error(e);
    });
    return queue;
  }

  async function flushDisk() {
    // Finish guest writeback before waiting for the block device to commit.
    await guestCommand(vm, "sync", []);
    if (!(await vm.sync({ timeout: 15000 })))
      throw Error("Could not confirm the disk was saved. Please try again.");
  }

  async function restoreLibrary() {
    const packages = await library.packages();
    const icons: string[] = [];
    for (const pkg of packages) {
      if (!installed.has(pkg.id)) {
        const file = await library.sourceFile(pkg.id);
        if (!file) continue; // Another tab removed it during the read.
        const { tree } = await unpack(file);
        await installPackage(vm, pkg.id, tree);
        installed.add(pkg.id);
      }
      for (const app of pkg.apps) icons.push("Import-" + pkg.id + "\\" + app);
    }
    await publishIcons(vm, icons);
    const live = new Set(packages.map((p) => p.id));
    for (const id of installed) {
      if (live.has(id)) continue;
      await removePackage(vm, id);
      installed.delete(id);
    }
    await flushDisk();
  }

  updates.onmessage = () => {
    if (ready) schedule(restoreLibrary);
  };
  async function attach(selected: File[]) {
    if (!selected.length) return;
    view.importing(true);
    try {
      await desktopReady;
      await schedule(async () => {
        for (const file of selected) {
          try {
            const { tree, apps } = await unpack(file);
            const id = await library.save(file, apps);
            updates.postMessage("changed");
            await installPackage(vm, id, tree);
            installed.add(id);
            await restoreLibrary();
          } catch (e) {
            console.error("Could not import", file.name, e);
          }
        }
      });
    } catch (e) {
      console.error(e);
    } finally {
      view.importing(false);
    }
  }

  async function deleteIcon(path: string) {
    const match = /^Import-(\d+)\\(.+)$/.exec(path);
    if (!match || !(await library.forget(Number(match[1]), match[2]))) return;
    updates.postMessage("changed");
    await restoreLibrary();
  }

  async function watchMenuDeletes() {
    const proc = await vm.spawn(
      "tail",
      ["-n", "+1", "-f", "/r/tmp/preview-deletions"],
      { pty: false },
    );
    const errors = new Response(proc.stderr).text();
    let pending = "";
    const decoder = new TextDecoder();
    for await (const chunk of proc.stdout) {
      const text = decoder.decode(chunk, { stream: true });
      const lines = (pending + text).split("\n");
      pending = lines.pop()!;
      for (const path of lines) await schedule(() => deleteIcon(path));
    }
    throw Error(
      (await errors).trim() || "The desktop delete menu disconnected.",
    );
  }

  function deleteSelected() {
    return schedule(async () => {
      const path = await guestCommand(vm, "sh", [
        "-c",
        "cat /r/root/.wine/drive_c/preview-selected 2>/dev/null || true",
      ]);
      if (path) await deleteIcon(path);
      else {
        const key = domCodeToLinux("Delete")!;
        vm.evdev?.key(key, true);
        vm.evdev?.key(key, false);
      }
    });
  }
  function clearDesktopSelection() {
    if (ready)
      void vm
        .exec("touch", ["/r/root/.wine/drive_c/preview-clear"])
        .catch(() => {});
  }
  async function toggleSound() {
    active = !active;
    audio.muted = !active;
    if (active) await audio.resume();
    view.sound(active);
    canvas.focus();
  }
  audio.muted = true;
  let restarting = false;
  let saving = false;
  async function autosave() {
    if (!ready || restarting || saving) return;
    saving = true;
    try {
      await flushDisk();
    } catch (e) {
      console.error(e);
    } finally {
      saving = false;
    }
  }
  document.addEventListener("visibilitychange", () => {
    if (document.hidden) void autosave();
  });
  function restart() {
    if (!ready) {
      location.reload();
      return;
    }
    if (restarting) return;
    restarting = true;
    view.restarting(true);
    view.importing(true);
    schedule(async () => {
      try {
        view.loading({ step: 1, steps: restartSteps });
        await guestCommand(vm, "sh", [
          "-ec",
          "export HOME=/root WINEPREFIX=/root/.wine; chroot /r /wine/bin/wineserver -k15; chroot /r /wine/bin/wineserver -w",
        ]);
        view.loading({ step: 2, steps: restartSteps });
        await flushDisk();
        location.reload();
      } catch (e) {
        view.loading(null);
        console.error(e);
      } finally {
        view.restarting(false);
        view.importing(false);
        restarting = false;
      }
    });
  }
  let appliedSize = "",
    resizeTimer: ReturnType<typeof setTimeout> | undefined,
    resizing = false;
  async function resizeDesktop() {
    if (!ready || resizing || restarting) return;
    resizing = true;
    try {
      for (;;) {
        const { width, height } = viewport(canvas);
        const key = width + " " + height;
        if (key === appliedSize) break;
        await guestCommand(vm, "sh", [
          "-ec",
          'DISPLAY=:0 chroot /r /tmp/composer --resize "$1" "$2" "$(cat /r/tmp/preview-desktop-id)"; echo "$1 $2" > /r/tmp/preview-size.new; mv /r/tmp/preview-size.new /r/tmp/preview-size',
          "resize",
          String(width),
          String(height),
        ]);
        appliedSize = key;
      }
    } catch (e) {
      console.error(e);
    } finally {
      resizing = false;
    }
  }
  new ResizeObserver(() => {
    clearTimeout(resizeTimer);
    resizeTimer = setTimeout(resizeDesktop, 180);
  }).observe(canvas);
  const decoder = new TextDecoder();
  let recent = "";
  function output(bytes: Uint8Array) {
    const s = decoder.decode(bytes, { stream: true });
    console.debug(s);
    recent = (recent + s).slice(-12000);
    for (const [marker, step] of [
      ["EXECUTE_WINE_STARTING", 4],
      ["EXECUTE_DESKTOP_VISIBLE", 5],
    ] as const) {
      const at = recent.indexOf(marker);
      if (at >= 0 && !ready) {
        recent = recent.slice(at + marker.length);
        view.loading(bootProgress(step));
      }
    }
    if (!ready && recent.includes("EXECUTE_DESKTOP_READY")) {
      ready = true;
      void resizeDesktop();
      schedule(async () => {
        try {
          for (const id of await installedPackages(vm)) installed.add(id);
          await restoreLibrary();
          void watchMenuDeletes().catch((e) => {
            console.error(e);
          });
          setInterval(autosave, 5000);
          view.loading(null);
          resolveReady();
        } catch (e) {
          view.loading(null);
          console.error(e);
          rejectReady(e);
        }
      });
      canvas.style.cursor = "none";
      canvas.focus();
    }
    if (!restarting && /EXECUTE_DESKTOP_STOPPED/.test(s)) {
      canvas.style.cursor = "";
      const error = new Error("The desktop session ended.");
      view.loading(null);
      console.error(error);
      rejectReady(error);
    }
  }
  async function boot(locale: "ko_KR" | "ja_JP" | "zh_CN" | "zh_TW") {
    try {
      if (typeof WebAssembly.Suspending !== "function")
        throw Error(
          "This browser does not support WebAssembly JSPI. Open the preview in the latest version of Chrome.",
        );
      function progressFor(step: 1 | 2) {
        let previous: number | undefined;
        return (percent?: number) => {
          if (percent === previous) return;
          previous = percent;
          view.loading(bootProgress(step, percent));
        };
      }
      const kernelProgress = progressFor(1);
      const disks = await diskSpecs();
      const initial = viewport(canvas);
      vm = await createKernel({
        worker: true,
        kernel: runtimeAsset("kernel.wasm"),
        memoryMiB: 2400,
        jit: true,
        disks,
        display: initial,
        sound: audio,
        onDiskError: (_i, e) => {
          console.error("Could not save the virtual disk", e);
        },
        onProgress(event) {
          if (event.stage === "download" && event.what === "kernel") {
            kernelProgress(event.total > 0 && !event.done
              ? Math.min(100, Math.floor(100 * event.loaded / event.total))
              : undefined);
          }
        },
        onOutput: output,
      });
      bindInput(canvas, vm, () => ready, deleteSelected, clearDesktopSelection);
      paintFrames(canvas, vm);
      view.loading(bootProgress(2));
      await prepareDisk(vm, disks.length > 1, progressFor(2));
      if (disks.length > 1) return;
      view.loading(bootProgress(3));
      appliedSize = initial.width + " " + initial.height;
      vm.write(
        `sh /desktop.sh ${initial.width} ${initial.height} ${locale}; echo EXECUTE_DESKTOP_''STOPPED\n`,
      );
    } catch (e) {
      rejectReady(e);
      view.loading(null);
      console.error(e);
    }
  }
  return { boot, attach, toggleSound, restart };
}
