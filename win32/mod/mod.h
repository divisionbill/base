#ifndef WIN32_MOD_H
#define WIN32_MOD_H

// Mods: code that lives inside someone else's Windows program (a game) and
// changes what it does, from a DLL the program loads (a proxy such as
// win32/mod/proxy_dinput8.cpp). Two tools: hooking a function (mod_hook)
// and patching bytes (mod_patch). A mod knows the exact build it was made
// for: it names addresses, and the bytes it expects there, and nothing is
// touched when they are not what it expects (another build, or another mod
// got there first).
//
// Do it before the program runs the code being changed: from DllMain, or
// with every other thread of the program stopped. Nothing may be executing
// bytes while they change.
//
// 32-bit programs only for now: the jump a hook writes reaches ±2 GB, which
// in a 64-bit process is not everywhere. 64-bit support (a 14-byte absolute
// jump) comes when a 64-bit game needs it.
//
// Compile win32/mod/mod.cpp once, after os/win32/os.cpp: failures are logged
// with os_logf.

#include "base/core.h"

static_assert(sizeof(void *) == 4, "win32/mod: 32-bit programs only for now");

#define MOD_JUMP_SIZE        5           // jmp rel32: the least a hook takes
#define MOD_HOOK_NO_RELATIVE 0xFFFFFFFFu // no relative call or jump among the stolen bytes

// Hooks the function at `address`: it jumps to `to` from now on. Returns the
// trampoline, which is the original function (call it to run the original),
// or 0 when nothing was hooked.
//
// The function's first `stolen` bytes move to the trampoline, followed by a
// jump back to the rest of the function. They must be whole instructions, at
// least MOD_JUMP_SIZE bytes, equal to `expect`, and none of them may depend
// on where it sits, except one relative call or jump (E8/E9 rel32): give its
// offset among the stolen bytes as `relative_at`, and it is moved along.
void *mod_hook(uptr address, const void *to, const u8 *expect, u32 stolen, u32 relative_at);

// Writes `size` bytes at `address`, code or read-only data alike, when what
// is there now equals `expect`; pass expect 0 to skip that check (a value
// that differs from run to run). False when nothing was written.
b32 mod_patch(uptr address, const void *bytes, const u8 *expect, u32 size);

#endif
