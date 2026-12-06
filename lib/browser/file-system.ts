import { windowsPath } from "./windows-path";

export type FileContents = Blob | Uint8Array;

export interface ExecuteFileSystem {
  /** Read an absolute Windows path. Return undefined when it does not exist. */
  readFile(
    path: string,
  ): FileContents | undefined | Promise<FileContents | undefined>;
  /** Replace the entire file. Resolve after the new contents are available to readers. */
  writeFile?(path: string, contents: Uint8Array): void | Promise<void>;
}

export function memoryFileSystem(initial: Record<string, FileContents> = {}) {
  const files = new Map<string, FileContents>();
  const key = (path: string) => windowsPath(path).toLowerCase();
  for (const [path, contents] of Object.entries(initial))
    files.set(key(path), contents);
  return {
    readFile: (path: string) => files.get(key(path)),
    writeFile(path: string, contents: FileContents) {
      files.set(key(path), contents);
    },
    removeFile(path: string) {
      files.delete(key(path));
    },
  };
}

export async function readBytes(fs: ExecuteFileSystem, path: string) {
  const contents = await fs.readFile(path);
  return contents instanceof Blob
    ? new Uint8Array(await contents.arrayBuffer())
    : contents;
}
