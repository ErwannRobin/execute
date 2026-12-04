import { copyFile, mkdir } from "node:fs/promises";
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
      async writeBundle(options) {
        if (process.env.VITE_RUNTIME_BASE_URL) return;
        const out = resolve(options.dir ?? "dist", "runtime");
        await mkdir(out, { recursive: true });
        for (const name of ["kernel.wasm", "debian.tar.xz", "wine-11.23.tar.xz", "archives.sha256"])
          await copyFile(resolve("public/runtime", name), resolve(out, name));
      },
    },
  ],
  worker: { format: "es", plugins: () => [browserJit()] },
  build: { copyPublicDir: false, target: "esnext" },
  server: { headers, hmr: false },
  preview: { headers },
});
