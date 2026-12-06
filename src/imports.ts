const maxBytes = 256 * 1024 * 1024;

export function partsOf(name: string): string[] {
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
  const files = new Map<string, Uint8Array>();
  const apps: string[] = [];
  const directories = new Set<string>();
  const names = new Map<string, string>();
  function put(parts: string[], data?: Uint8Array) {
    let path = "";
    for (const [i, part] of parts.entries()) {
      path = path ? path + "\\" + part : part;
      const key = path.toLowerCase();
      if (names.has(key) && names.get(key) !== path)
        throw Error("Paths differ only by case: " + path);
      names.set(key, path);
      if (i === parts.length - 1 && data) {
        if (files.has(path) || directories.has(path))
          throw Error("Duplicate file path: " + path);
        files.set(path, data);
        if (/\.exe$/i.test(part)) apps.push(parts.join("\\"));
      } else {
        if (files.has(path))
          throw Error("A file and a folder share this path: " + path);
        directories.add(path);
      }
    }
  }
  if (file.size > maxBytes) throw Error("Choose a file of 256 MiB or less.");
  if (/\.exe$/i.test(file.name)) {
    put(partsOf(file.name), new Uint8Array(await file.arrayBuffer()));
  } else if (/\.zip$/i.test(file.name)) {
    const { BlobReader, ZipReader, Uint8ArrayWriter } = await import("@zip.js/zip.js");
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
  return { files, apps };
}
