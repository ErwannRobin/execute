import { render } from "@solidjs/web";
import { ExecuteDesktop, memoryFileSystem } from "../browser/index";
import "../browser/style.css";

const bits = location.search === "?32" ? 32 : 64;
const directory = `D:\\Apps\\Writer ${bits}\\`;
const path = directory + "writer.exe";
const response = await fetch(`./Writer ${bits}.exe`);
if (!response.ok) throw Error("Missing writer fixture");
const exe = await response.blob();
const storage = memoryFileSystem({ [path]: exe });
const fileSystem = {
  readFile: storage.readFile,
  async writeFile(path: string, bytes: Uint8Array) {
    await new Promise((resolve) => setTimeout(resolve, 10));
    storage.writeFile(path, bytes);
    const saved = document.querySelector<HTMLOutputElement>("#saved")!;
    saved.value = JSON.stringify({ path, bytes: Array.from(bytes) });
  },
};
render(
  () => (
    <ExecuteDesktop
      assetsURL="../assets/"
      fileSystem={fileSystem}
      shortcuts={[{ path }]}
    />
  ),
  document.getElementById("desktop")!,
);
