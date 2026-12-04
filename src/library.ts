// Each import owns its original file and a separate, mutable list of desktop entries.
// IndexedDB commits the last entry's removal and the payload deletion together.
interface Package {
  id: number;
  apps: string[];
}
const database = new Promise<IDBDatabase>((resolve, reject) => {
  const request = indexedDB.open("wine-preview-attachments", 1);
  request.onupgradeneeded = () => {
    request.result.createObjectStore("packages", {
      keyPath: "id",
      autoIncrement: true,
    });
    request.result.createObjectStore("files");
  };
  request.onsuccess = () => resolve(request.result);
  request.onerror = () => reject(request.error);
});
database.catch(() => {});

function result<T>(req: IDBRequest<T>): Promise<T> {
  return new Promise((resolve, reject) => {
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error);
  });
}
function committed(tx: IDBTransaction): Promise<void> {
  return new Promise((resolve, reject) => {
    tx.oncomplete = () => resolve();
    tx.onabort = () => reject(tx.error ?? new Error("The save was canceled."));
  });
}
export async function packages(): Promise<Package[]> {
  return result(
    (await database).transaction("packages").objectStore("packages").getAll(),
  );
}
export async function sourceFile(id: number): Promise<File | undefined> {
  return result(
    (await database).transaction("files").objectStore("files").get(id),
  );
}
export async function save(file: File, apps: string[]): Promise<number> {
  const tx = (await database).transaction(["packages", "files"], "readwrite");
  const request = tx.objectStore("packages").add({ apps });
  request.onsuccess = () => tx.objectStore("files").add(file, request.result);
  await committed(tx);
  return Number(request.result);
}
export async function forget(id: number, path: string): Promise<boolean> {
  const tx = (await database).transaction(["packages", "files"], "readwrite");
  const store = tx.objectStore("packages");
  const get = store.get(id);
  let removed = false;
  get.onsuccess = () => {
    const pkg: Package | undefined = get.result;
    if (!pkg || !pkg.apps.includes(path)) return;
    removed = true;
    const apps = pkg.apps.filter((p) => p !== path);
    if (apps.length) store.put({ id, apps });
    else {
      store.delete(id);
      tx.objectStore("files").delete(id);
    }
  };
  await committed(tx);
  return removed;
}
