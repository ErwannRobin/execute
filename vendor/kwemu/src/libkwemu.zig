// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Pooya Parsa <pooya@pi0.io>
//! Root of the kwemu library build (static archive + relocatable object).
//! The contract is include/kw_emu.h: the A64 C ABI is exported from
//! a64/run.zig and the x86 one (kw_x64_*) from x64/run.zig, both on top of
//! the MMU and block cache in emu/kwemu.zig.

comptime {
    @import("a64/run.zig").exportAbi();
    @import("x64/run.zig").exportAbi();
}

/// Safety checks are compiled out in release builds; anything that still
/// panics just traps (no formatting, no imports from the embedding kernel).
pub const panic = @import("std").debug.no_panic;

export fn lock_guest_atomic() void { @import("x64/ctrl.zig").lockPair(); }
export fn unlock_guest_atomic() void { @import("x64/ctrl.zig").unlockPair(); }

// kwemu keeps the RDTSC sub-instruction offset in its execution cache.
// Carry it with the Windows thread when the cache runs a different context.
export fn execute_x64_run(cpu: *@import("emu/kwemu.zig").Cpu, regs: *@import("x64/state.zig").Regs, offset: *u64) u32 {
    cpu.priv.x64.tsc_off = offset.*;
    const event = @import("x64/run.zig").run(cpu, regs);
    offset.* = cpu.priv.x64.tsc_off;
    return event;
}
