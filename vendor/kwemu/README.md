# kwemu

Vendored from pithings/unkernel via disjukr/unkernel at `e8c0072ad95459ce358959ec5aa7770ec45efd02`, with Execute's shared x86-64 decode cache, process-wide block JIT, and runtime bridge. The Linux-based runtime uses the separate unkernel submodule.

Build with Zig 0.16 using `zig build`. C callers must define `KW_SHARED_X64_DECODE`.

In browser workers, the broker compiles each hot block once per generation. Each worker installs the module in its own function table and executes it with its own CPU state and TLB. The synchronous runner uses the interpreter.
