#ifndef HOOK_H
#define HOOK_H

// Hooks: changing what another program does from inside it, for modding,
// reverse engineering, instrumentation. Code gets in as a DLL the program
// loads (a proxy, such as hook/win32/proxy_dinput8.cpp, standing in for a
// system DLL), then changes the program two ways: hook_function (a
// function jumps to ours; the original stays callable) and hook_bytes
// (patching bytes in place). The caller knows the exact build it works on:
// it names addresses and the bytes it expects there, and nothing is touched
// when they are not what it expects (another build, or someone else's hook
// got there first).
//
// Do it before the program runs the code being changed: from DllMain, or
// with every other thread of the program stopped. Nothing may be executing
// bytes while they change.
//
// Windows, 32-bit programs only for now: the jump a hook writes reaches
// ±2 GB, which in a 64-bit process is not everywhere. 64-bit support (a
// 14-byte absolute jump) comes when a 64-bit program needs it.
//
// Compile hook/win32/hook.cpp once, after os/win32/os.cpp: failures are
// logged with os_logf.

#include "base/core.h"

static_assert(sizeof(void *) == 4, "hook: 32-bit programs only for now");

#define HOOK_JUMP_SIZE   5           // jmp rel32: the least a hook takes
#define HOOK_NO_RELATIVE 0xFFFFFFFFu // no relative call or jump among the stolen bytes

// Hooks the function at `address`: it jumps to `to` from now on. Returns the
// trampoline, which is the original function (call it to run the original),
// or 0 when nothing was hooked.
//
// The function's first `stolen` bytes move to the trampoline, followed by a
// jump back to the rest of the function. They must be whole instructions, at
// least HOOK_JUMP_SIZE bytes, equal to `expect`, and none of them may depend
// on where it sits, except one relative call or jump (E8/E9 rel32): give its
// offset among the stolen bytes as `relative_at`, and it is moved along.
void *hook_function(uptr address, const void *to, const u8 *expect, u32 stolen, u32 relative_at);

// Writes `size` bytes at `address`, code or read-only data alike, when what
// is there now equals `expect`; pass expect 0 to skip that check (a value
// that differs from run to run). False when nothing was written.
b32 hook_bytes(uptr address, const void *bytes, const u8 *expect, u32 size);

#endif
