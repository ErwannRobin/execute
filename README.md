# Execute

Run Windows executables in a browser with Wine 11.23, kwemu x86 and unkernel. The interface uses Solid 2, TypeScript and Vite.

![Pikachu Volleyball running in a Wine window on the Execute desktop](docs/execute.png)

```sh
git submodule update --init
mise install
mise exec -- pnpm install --frozen-lockfile
# Build guest/bin on Linux once per checkout.
./scripts/build-kernel.sh
./scripts/build-helpers.sh
# Package the Debian and Wine archives.
./scripts/rootfs-container.sh
mise exec -- pnpm dev
```

The archive builder uses Docker. On Debian or Ubuntu, run `sudo ./scripts/build-rootfs.sh` directly with apt, the Debian archive keyring, curl, and xz. It verifies the [Wine archive](https://github.com/Kron4ek/Wine-Builds/releases/tag/11.23).

Open the Vite URL in a browser with WebAssembly JSPI. First boot creates a private ext4 disk in browser storage (OPFS) and installs Debian and Wine from the compressed archives. Later boots reuse the disk. EXE and ZIP attachments stay in IndexedDB. For an existing installation, keep the original `runtime/wine.ext4` available at its original URL and ETag until migration finishes.

Wine defaults to Korean. Choosing another locale in the toolbar restarts Wine.

`pnpm build` produces a static `dist/` with the kernel, archives and checksums. Serve it with COOP `same-origin` and COEP `require-corp`. Pushes to `main` build the runtime and deploy to Vercel through GitHub Actions. The workflow uses the `VERCEL_TOKEN` secret and the `VERCEL_ORG_ID` and `VERCEL_PROJECT_ID` repository variables.

The kernel build uses unkernel’s Linux toolchain and e2fsprogs. The helpers require arm64 X11 development libraries, i686 MinGW, curl, and glibc locale definitions. For development on macOS, copy the generated `guest/bin/` from your Linux build.
