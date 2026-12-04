import { BlobReader, ZipReader, Uint8ArrayWriter } from "@zip.js/zip.js";

import type { WorkerKernel, FsTree } from "../vendor/unkernel/js/web.ts";

interface ImportTree {
  [name: string]: Uint8Array | ImportTree;
}
const drive = "/r/root/.wine/drive_c";
const desktop = drive + "/users/root/Desktop";
const maxBytes = 256 * 1024 * 1024;

function partsOf(name: string): string[] {
  const parts = name.replaceAll("\\", "/").replace(/\/$/, "").split("/");
  if (
    parts.some(
      (p) =>
        !p ||
        /[<>:"|?*\x00-\x1f]/.test(p) ||
        /[. ]$/.test(p) ||
        /^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\.|$)/i.test(p),
    )
  ) {
    throw Error("Invalid Windows path: " + name);
  }
  return parts;
}

export async function unpack(file: File) {
  const tree: ImportTree = Object.create(null);
  const apps: string[] = [];
  const names = new Map<string, string>();
  function put(parts: string[], data?: Uint8Array) {
    let dir = tree,
      path = "";
    for (const [i, part] of parts.entries()) {
      path += "/" + part;
      const key = path.toLowerCase();
      if (names.has(key) && names.get(key) !== path)
        throw Error("Paths differ only by case: " + path);
      names.set(key, path);
      if (i === parts.length - 1 && data) {
        if (Object.hasOwn(dir, part))
          throw Error("Duplicate file path: " + path);
        dir[part] = data;
        if (/\.exe$/i.test(part)) apps.push(parts.join("\\"));
      } else {
        if (dir[part] instanceof Uint8Array)
          throw Error("A file and a folder share this path: " + path);
        dir = (dir[part] ??= Object.create(null)) as ImportTree;
      }
    }
  }
  if (file.size > maxBytes) throw Error("Choose a file of 256 MiB or less.");
  if (/\.exe$/i.test(file.name)) {
    put(partsOf(file.name), new Uint8Array(await file.arrayBuffer()));
  } else if (/\.zip$/i.test(file.name)) {
    const reader = new ZipReader(new BlobReader(file), {
      useWebWorkers: false,
    });
    let total = 0;
    try {
      for await (const entry of reader.getEntriesGenerator()) {
        const parts = partsOf(entry.filename);
        if (parts[0] === "__MACOSX") continue;
        if (entry.symlink || entry.encrypted)
          throw Error(
            "ZIP entries containing links or encrypted data are unsupported.",
          );
        total += entry.uncompressedSize;
        if (total > maxBytes)
          throw Error("The extracted files exceed 256 MiB.");
        if (entry.directory) put(parts);
        else
          put(
            parts,
            await entry.getData(new Uint8ArrayWriter(), {
              checkSignature: true,
            }),
          );
      }
    } finally {
      await reader.close();
    }
  } else throw Error("Choose an EXE or ZIP file.");
  if (!apps.length) throw Error("The ZIP contains no EXE files.");
  if (
    apps.some(
      (path) =>
        ("C:\\users\\root\\Desktop\\Import-9007199254740991\\" + path).length >=
        260,
    )
  )
    throw Error("The executable path is too long.");
  return { tree, apps };
}

export async function guestCommand(
  vm: WorkerKernel,
  file: string,
  args: string[],
  input?: string,
) {
  const result = await vm.exec(file, args, { input });
  if (result.exitCode !== 0)
    throw Error(result.stderr.trim() || "The guest file operation failed.");
  return result.stdout;
}

const installs = "/r/var/lib/preview-imports";

export async function installedPackages(vm: WorkerKernel): Promise<number[]> {
  const markers = await guestCommand(vm, "sh", [
    "-c",
    'mkdir -p "$1" && ls -1 "$1"',
    "installed",
    installs,
  ]);
  return markers
    .split("\n")
    .filter((name) => /^[1-9]\d*$/.test(name))
    .map(Number)
    .filter(Number.isSafeInteger);
}

export async function installPackage(
  vm: WorkerKernel,
  id: number,
  tree: FsTree,
) {
  const mount = "/preview-import-" + id;
  const share = await vm.mount(mount, tree);
  try {
    const script = `set -eu
     if [ ! -d "$2" ]; then
       rm -rf "$3"
       mkdir -p "$3"
       cp -R "$1/." "$3/"
       mkdir -p "$5"
       mv "$3" "$2"
     fi
     touch "$4"`;
    await guestCommand(vm, "sh", [
      "-c",
      script,
      "import",
      mount,
      desktop + "/Import-" + id,
      installs + "/stage-" + id,
      installs + "/" + id,
      desktop,
    ]);
  } finally {
    await share.unmount();
  }
}

export async function removePackage(vm: WorkerKernel, id: number) {
  if (!Number.isSafeInteger(id) || id <= 0)
    throw Error("Invalid attachment ID.");
  await guestCommand(vm, "rm", [
    "-rf",
    desktop + "/Import-" + id,
    installs + "/" + id,
    installs + "/stage-" + id,
  ]);
}

export async function publishIcons(vm: WorkerKernel, paths: string[]) {
  await guestCommand(
    vm,
    "sh",
    [
      "-c",
      'cat > "$1.new" && mv "$1.new" "$1"',
      "icons",
      drive + "/preview-index.txt",
    ],
    paths.map((p) => p + "\n").join(""),
  );
}
