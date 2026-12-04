# Execute

Run Windows executables in a browser with unmodified Wine 11.23, kwemu x86 and unkernel. The interface uses Solid 2, TypeScript and Vite.

```sh
git submodule update --init
mise install
mise exec -- pnpm install --frozen-lockfile
# Build guest/bin on Linux once per checkout.
./scripts/build-kernel.sh
./scripts/build-helpers.sh
# Create public/runtime/wine.ext4.
./scripts/disk-container.sh
mise exec -- pnpm dev
```

The disk builder uses Docker. On Debian or Ubuntu, run `sudo ./scripts/build-disk.sh` directly with apt, the Debian archive keyring, curl, xz, and e2fsprogs. It verifies the [stock Wine archive](https://github.com/Kron4ek/Wine-Builds/releases/tag/11.23) before extraction.

Open the Vite URL in a browser with WebAssembly JSPI. Add an EXE or ZIP, then double-click a desktop icon. Attachments and disk changes persist in IndexedDB on that origin. Wine defaults to Korean. Choosing Japanese, Simplified Chinese, or Traditional Chinese in the toolbar restarts Wine with the selected locale.

`pnpm build` produces `dist/`. For deployment, serve the disk with byte ranges and a stable ETag. Send COOP `same-origin` and COEP `require-corp`. `pnpm preview` supplies these headers locally.

The kernel build uses unkernel’s Linux toolchain. The helpers require arm64 X11 development libraries, i686 MinGW, curl, and glibc locale definitions. For development on macOS, copy the generated `guest/bin/` from your Linux build.
