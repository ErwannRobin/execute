import type { WorkerKernel } from "../vendor/unkernel/js/web";
import { guestCommand } from "./imports";

const diskName = "execute-wine";
const migrated = "execute.migratedDisk";

export function runtimeAsset(name: string) {
  const base = import.meta.env.VITE_RUNTIME_BASE_URL || "runtime/";
  return new URL(name, new URL(base.replace(/\/?$/, "/"), document.baseURI));
}

async function lock(name: string) {
  await new Promise<void>((resolve, reject) => {
    navigator.locks.request(name, () => {
      resolve();
      return new Promise<void>(() => {});
    }).catch(reject);
  });
}

export async function diskSpecs() {
  await lock(diskName);
  const disk = { kind: "data", backend: "opfs", template: "bundled", name: diskName } as const;
  if (localStorage.getItem(migrated)) return [disk];

  // Old installations stored only changed blocks, keyed by the original URL and ETag.
  const url = new URL("runtime/wine.ext4", document.baseURI).href;
  const prefix = "execute:" + url + ":";
  const stores = await indexedDB.databases();
  if (!stores.some(({ name }) => name?.startsWith("kwdisk:" + prefix))) return [disk];
  const probe = await fetch(url, { headers: { Range: "bytes=0-15" }, cache: "no-cache" });
  await probe.body?.cancel();
  const persist = prefix + probe.headers.get("etag");
  if (probe.status !== 206 || !stores.some(({ name }) => name === "kwdisk:" + persist))
    throw Error("The original wine.ext4 is required to migrate the saved disk.");
  await lock(persist);
  return [disk, { kind: "http", url, persist, chunkSize: 1024 * 1024 } as const];
}

type ReportProgress = (percent?: number) => void;

async function downloadArchive(name: string, report: (fraction: number) => void) {
  const response = await fetch(runtimeAsset(name));
  if (!response.ok || !response.body) throw Error("Could not download " + name);
  const size = Number(response.headers.get("Content-Length"));
  if (!size || response.headers.get("Content-Encoding")) {
    return response.arrayBuffer();
  }
  let received = 0;
  report(0);
  const stream = response.body.pipeThrough(new TransformStream<Uint8Array, Uint8Array>({
    transform(chunk, controller) {
      received += chunk.length;
      report(received / size);
      controller.enqueue(chunk);
    },
  }));
  return new Response(stream).arrayBuffer();
}

async function extractArchive(vm: WorkerKernel, bytes: ArrayBuffer, destination: string, strip: string, report: (fraction: number) => void) {
  const { XzReadableStream } = await import("xz-decompress");
  const tar = await vm.spawn("tar", ["-xpf", "-", "-C", destination, "--strip-components", strip], { pty: false });
  let offset = 0;
  const input = new ReadableStream<Uint8Array>({
    pull(controller) {
      if (offset === bytes.byteLength) {
        controller.close();
        return;
      }
      const length = Math.min(65536, bytes.byteLength - offset);
      controller.enqueue(new Uint8Array(bytes, offset, length));
      offset += length;
      report(offset / bytes.byteLength);
    },
  });
  try {
    const [, stderr, , end] = await Promise.all([
      tar.stdout.cancel(),
      new Response(tar.stderr).text(),
      new XzReadableStream(input).pipeTo(tar.stdin),
      tar.ended,
    ]);
    if (end.type !== "exit" || end.code !== 0) throw Error(stderr.trim() || "Could not extract the archive.");
  } finally {
    await tar.close();
  }
}

async function installArchives(vm: WorkerKernel, report: ReportProgress) {
  const sums = await fetch(runtimeAsset("archives.sha256"));
  if (!sums.ok) throw Error("Could not load the runtime archive checksums.");
  const manifest = (await sums.text()).trim().split(/\r?\n/);
  const archives = [
    ["debian.tar.xz", "/data/.execute-install", "0"],
    ["wine-11.23.tar.xz", "/data/.execute-install/wine", "1"],
  ];
  // Each archive has two measurable operations: fetching and feeding its decoder.
  let completed = 0;
  function progress(fraction: number) {
    const installed = (completed + Math.min(fraction, 1)) / (2 * archives.length);
    report(Math.min(99, Math.floor(100 * installed)));
  }
  for (const [name, destination, strip] of archives) {
    const bytes = await downloadArchive(name, progress);
    completed++;
    progress(0);
    const hash = new Uint8Array(await crypto.subtle.digest("SHA-256", bytes));
    const hex = Array.from(hash, byte => byte.toString(16).padStart(2, "0")).join("");
    if (!manifest.includes(hex + "  " + name)) throw Error("Checksum mismatch for " + name);
    await guestCommand(vm, "mkdir", ["-p", destination]);
    await extractArchive(vm, bytes, destination, strip, progress);
    completed++;
  }
}

export async function prepareDisk(vm: WorkerKernel, legacy: boolean, report: ReportProgress) {
  await guestCommand(vm, "mountpoint", ["-q", "/data"]);
  if (!vm.disks[0]?.persistent) throw Error("Persistent browser storage is unavailable.");
  if ((await vm.exec("test", ["-d", "/data/execute"])).exitCode !== 0) {
    // A partial installation is never used as a Wine prefix.
    await guestCommand(vm, "rm", ["-rf", "/data/.execute-install"]);
    await guestCommand(vm, "mkdir", ["/data/.execute-install"]);
    if (legacy) {
      await guestCommand(vm, "mkdir", ["-p", "/previous"]);
      await guestCommand(vm, "mount", ["-t", "ext4", "-o", "ro", "/dev/wdb", "/previous"]);
      try {
        await guestCommand(vm, "cp", ["-a", "/previous/.", "/data/.execute-install/"]);
      } finally {
        await guestCommand(vm, "umount", ["/previous"]);
      }
    } else {
      report(0);
      await installArchives(vm, report);
    }
    await guestCommand(vm, "sync", []);
    await guestCommand(vm, "mv", ["/data/.execute-install", "/data/execute"]);
    await guestCommand(vm, "sync", []);
    if (!legacy) report(100);
  }
  if (legacy) {
    // Unmount commits the destination journal. Restart with only the new disk attached.
    await guestCommand(vm, "umount", ["/data"]);
    await vm.stop();
    localStorage.setItem(migrated, "1");
    location.reload();
  }
}
