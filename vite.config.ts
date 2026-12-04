import { access, stat, utimes } from "node:fs/promises";
import { resolve } from "node:path";
import { defineConfig, type Plugin } from "vite";
import solid from "@solidjs/vite-plugin";

const headers = {
  "Cross-Origin-Opener-Policy": "same-origin",
  "Cross-Origin-Embedder-Policy": "require-corp",
};

// The pinned SDK reads this opt-in from a Node environment, including in its browser worker.
function browserJit(): Plugin {
  return {
    name: "execute-kwemu-jit",
    enforce: "pre",
    transform(code, id) {
      if (id.endsWith("/unkernel/js/core/jit.ts"))
        return code.replace('hostEnv("KW_JIT_V2")', '"1"');
    },
  };
}

export default defineConfig({
  plugins: [
    solid(),
    browserJit(),
    {
      name: "execute-runtime-disk",
      async buildStart() {
        try {
          await access("public/runtime/wine.ext4");
        } catch {
          this.error(
            "Missing public/runtime/wine.ext4. Run scripts/build-disk.sh on Linux.",
          );
        }
      },
      async writeBundle(options) {
        // Vite serves file-size/mtime ETags. Retain the disk identity across UI builds.
        const source = await stat("public/runtime/wine.ext4");
        await utimes(
          resolve(options.dir ?? "dist", "runtime/wine.ext4"),
          source.atime,
          source.mtime,
        );
      },
    },
  ],
  worker: { format: "es", plugins: () => [browserJit()] },
  build: { target: "esnext" },
  server: { headers, hmr: false },
  preview: { headers },
});
