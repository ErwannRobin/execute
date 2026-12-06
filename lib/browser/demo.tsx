import { render } from "@solidjs/web";
import { createSignal } from "solid-js";
import {
  ExecuteDesktop,
  memoryFileSystem,
  type DesktopShortcut,
} from "./index";

function Demo() {
  const fs = memoryFileSystem();
  const [shortcuts, setShortcuts] = createSignal<DesktopShortcut[]>([]);
  let picker!: HTMLInputElement;
  function add(files: FileList | null) {
    for (const file of Array.from(files ?? [])) {
      const path = "C:\\Apps\\" + file.name;
      fs.writeFile(path, file);
      if (/\.exe$/i.test(file.name))
        setShortcuts((list) => [
          ...list.filter(
            (item) => item.path.toLowerCase() !== path.toLowerCase(),
          ),
          { path },
        ]);
    }
  }
  return (
    <div
      style={{ height: "100%" }}
      onDragOver={(e) => e.preventDefault()}
      onDrop={(e) => {
        e.preventDefault();
        add(e.dataTransfer?.files ?? null);
      }}
    >
      <ExecuteDesktop
        assetsURL={import.meta.env.DEV ? "./" : "./assets/"}
        fileSystem={fs}
        shortcuts={shortcuts()}
        onShortcutRemove={(path) =>
          setShortcuts((list) => list.filter((item) => item.path !== path))
        }
        onShortcutRename={(path, label) =>
          setShortcuts((list) =>
            list.map((item) => (item.path === path ? { path, label } : item)),
          )
        }
        desktopMenuItems={[
          { label: "Add files…", onSelect: () => picker.click() },
        ]}
        taskbarStart={
          <>
            <button
              class="execute-add"
              aria-label="Add files"
              title="Add files"
              onClick={() => picker.click()}
            >
              ＋
            </button>
            <input
              type="file"
              ref={picker}
              hidden
              multiple
              onChange={(e) => {
                add(e.currentTarget.files);
                e.currentTarget.value = "";
              }}
            />
          </>
        }
      />
    </div>
  );
}
render(() => <Demo />, document.getElementById("desktop")!);
