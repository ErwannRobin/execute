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

async function installArchives(vm: WorkerKernel) {
  const sums = await fetch(runtimeAsset("archives.sha256"));
  if (!sums.ok) throw Error("Could not load the runtime archive checksums.");
  const manifest = (await sums.text()).trim().split(/\r?\n/);
  for (const [name, destination, strip] of [
    ["debian.tar.xz", "/data/.execute-install", "0"],
    ["wine-11.23.tar.xz", "/data/.execute-install/wine", "1"],
  ]) {
    const response = await fetch(runtimeAsset(name));
    if (!response.ok) throw Error("Could not download " + name);
    const bytes = new Uint8Array(await response.arrayBuffer());
    const hash = new Uint8Array(await crypto.subtle.digest("SHA-256", bytes));
    const hex = Array.from(hash, byte => byte.toString(16).padStart(2, "0")).join("");
    if (!manifest.includes(hex + "  " + name)) throw Error("Checksum mismatch for " + name);
    const share = await vm.mount("/installer", { archive: bytes });
    try {
      await guestCommand(vm, "mkdir", ["-p", destination]);
      await guestCommand(vm, "tar", ["-xJpf", "/installer/archive", "-C", destination, "--strip-components", strip]);
    } finally {
      await share.unmount();
    }
  }
}

export async function prepareDisk(vm: WorkerKernel, legacy: boolean) {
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
      await installArchives(vm);
    }
    await guestCommand(vm, "sync", []);
    await guestCommand(vm, "mv", ["/data/.execute-install", "/data/execute"]);
    await guestCommand(vm, "sync", []);
  }
  if (legacy) {
    // Unmount commits the destination journal. Restart with only the new disk attached.
    await guestCommand(vm, "umount", ["/data"]);
    await vm.stop();
    localStorage.setItem(migrated, "1");
    location.reload();
  }
}
