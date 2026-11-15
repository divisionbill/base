# base

The C++ foundation every one of my C/C++ projects is built on: games, mods
and reverse-engineering tools (DLLs inside someone else's program),
libraries, tools, and Godot extensions. It
is reviewed and tested. **A project uses it; it does not write its own types,
arena, strings or OS calls.** When something general is missing, read
"Changing the library" below: ask first, never just add it.

## Layout

```
base/           pure code, no OS
  core.h          u8..u64, s8..s64, f32/f64, b32, usize, uptr; KB/MB/GB; ARRAY_COUNT;
                  MIN/MAX/CLAMP; UNUSED; ASSERT; align_up; hash_bytes; BASE_FORMAT
  arena.h         Arena, arena_push<T>, ArenaMark, arena_sub, FixedArray<T>
  str.h           Str (pointer + size, not owned): compare, slice, cut, trim, copy and printf into an arena
  args.h          "--name value" and "--flag" command lines
  math.h          v2/v3/v4 with operators, dot/cross/length/lerp/normalize_or/limit_length;
                  lerpf, clampf, minf, maxf, damp, lerp_angle, deg_to_rad; PI32, TAU32
  rng.h           Rng: deterministic random numbers (PCG32) for content, replays, simulations
os/             what a program asks of the system (os_*)
  os.h            clock, sleep, log, random, memory, files, data folder, dynamic libraries
  linux/os.cpp    the Linux backend
  win32/os.cpp    the Windows backend
net/            the network (net_*)
  net.h           NetAddress, resolving; UDP sockets as handles (net_udp_*) with simulated
                  lag, jitter and loss for tests; TCP (net_tcp_*); waiting on many (net_wait)
  simulate.h      the lag/jitter/loss queue both backends share (internal)
  linux/net.cpp   the Linux backend
  win32/net.cpp   the Windows backend (link ws2_32)
hook/           changing a program from inside it (hook_*): mods, reverse engineering
  hook.h          hook_function (a function jumps to ours, the original stays callable),
                  hook_bytes (patching bytes, checked against what the build has)
  win32/hook.cpp  the Windows backend, 32-bit programs for now
  win32/proxy_dinput8.cpp  the DLL a program loads, standing in for dinput8.dll
godot/          for GDExtensions, needs godot-cpp's headers
  convert.h       to_v3/to_vector3 (and v2, v4): the library's vectors <-> Godot's
tests/          base_test, os_test, net_test, hook_test; build.sh builds and runs them on every target
```

Each folder is a layer with its own prefix on what it defines (`arena_`,
`str_`, `os_`), and depends only on the layers above it in this list.

## Using it in a project

Point the compiler at this folder and include by layer. A project that is
shipped or built elsewhere keeps a copy inside its own repository, at
`third/base` with `-I third/base`: arcade's `update_base.sh` copies a commit
of the library there and records it in `third/base/COMMIT` (a submodule
would be left out of `git archive`). The copy is never edited in place.

```cpp
#include "base/core.h"
#include "base/arena.h"
#include "base/str.h"
#include "os/os.h"

#include "os/linux/os.cpp"   // exactly one backend, once per program
```

A program that uses the network adds `net/net.h`, and once the backend
next to its OS one (`net/linux/net.cpp` or `net/win32/net.cpp`, which needs
`-lws2_32`).

A DLL that lives in a 32-bit Windows program (a mod, a reverse-engineering
tool) adds `hook/hook.h`, and once `os/win32/os.cpp`, `hook/win32/hook.cpp`
and the proxy for the DLL the program loads (`hook/win32/proxy_dinput8.cpp`).
Build it with i686 MinGW, `-shared -static -Wl,--kill-at`. Its own `DllMain`
installs the hooks.

Headers are all `inline`: they can be included in any number of translation
units, so this works in unity builds (one `main.cpp` that includes
everything) and in CMake/SCons builds (godot-cpp) alike. A backend `.cpp` is
compiled once: included by the unity build, or listed as a source file.

A Godot extension keeps its game code on the library's vectors and converts
explicitly where it talks to Godot (`godot/convert.h`): the conversions mark
the boundary and cost nothing. Code that is all about Godot's renderer may
use Godot's types throughout instead.

Memory: a program gets its memory up front (`os_arena(MB(64))`, a static
array, or what a host gives it) and hands arenas down. Nothing in base calls
malloc.

## The rules the library keeps

- **C++17**, and must also build as C++20. GCC or Clang (MinGW on Windows).
- **Targets:** Linux x86_64, Windows i686 (mod DLLs for 32-bit games),
  Windows x86_64, and inside a godot-cpp GDExtension.
- **No exceptions, no RTTI, no STL containers, no global constructors**, no
  namespaces. `<type_traits>` for compile-time checks is fine.
- **Templates and operators where they earn their place**: typed pushes
  (`arena_push<T>`), `FixedArray<T>`, `Str ==`. Not class hierarchies.
- **Asserts stay in release builds.** A failed ASSERT logs file, line and
  condition through `base_assert_log`, then traps. Running out of an arena is
  an assert, not a return value to check.
- **Warnings are errors** under `-Wall -Wextra -Wpedantic -Wconversion
  -Wsign-conversion -Wshadow -Wformat=2 -Wmissing-declarations`.
- **Floats give the same bits everywhere**, with these flags in every
  project: `-ffp-contract=off` always (no fused multiply-adds, which
  `-march=native` would bring), `-msse2 -mfpmath=sse` for 32-bit Windows
  (the x87 unit rounds differently), and never `-ffast-math`. A simulation
  that replays or rolls back across Linux and Windows depends on it. The C
  library's `sinf`, `expf`... may still differ in the last bit: see
  base/math.h.
- `./build.sh` passes on every target before a change is done.

## Style (the same in every project)

Formatting is `.clang-format` in this folder: 4 spaces, braces on their own
line (Allman), a single statement after `if`/`for` without braces, no
column limit (lines break where they read best), aligned declarations and
macros. Copy it into each project.

- **Names:** `snake_case` functions and variables, prefixed by their layer
  or module (`arena_push`, `os_now_us`, `usf4_root`); `PascalCase` types;
  `UPPER_CASE` macros and constants. No `typedef struct`: C++ names structs.
  Math is the exception: vector types are lowercase like `u32` (`v2`, `v3`,
  `v4`), and vector functions are unprefixed overloads (`dot`, `length`);
  scalar ones end in `f` (`lerpf`, `clampf`).
- **Functions:** a function that computes a value puts it in `result` and
  returns it once at the end, after a blank line. Early returns are for
  bailing out at the top (`if (!file) return;`).
- **State:** plain structs, zero-initialized with `= {}`; a module's state is
  one struct (`static Win32State win32;`), not loose globals.
- **Sizes and counts** of memory are `usize`; protocol and file fields have
  fixed widths (`u32`); booleans in structs that are saved or sent are `b32`.
- **Comments** say what something is for and why it is that way, in plain
  sentences: a block above a file, a type or a non-obvious function, and
  short trailing comments on fields. They do not narrate the code.
- **Headers** are guarded with `#ifndef LAYER_NAME_H`, include exactly what
  they use, and compile on their own.
- **Platform code** lives in a layer's `<platform>/` folder (`os/linux/`,
  `hook/win32/`), and nowhere else; the layer's header is the same for
  every platform. A backend's own internal names carry its
  folder (`os_win32_wide`, `os_linux_is_folder`), so they never meet a
  project's platform code.

## Changing the library

Every project depends on this code, so it changes only by agreement. **An
agent working in a project never edits this library on its own**: not to
add a function, not to fix a bug, not to change a signature. It stops and
asks me first, saying:

- what it needs, and the project and task it needs it for
- why the project cannot reasonably do it with what is already here
- what it proposes: the function or type, with its signature, and which
  layer it goes in
- whether existing callers in other projects would change

Then we plan it together, and only then is it written. Until we agree, the
project goes on without it, or keeps a local stand-in in its own code (named
for the project, marked as a candidate for the library).

What we look for when deciding: something belongs here when more than one
project needs it and it has nothing of any one project in it; a small,
general API beats one shaped around today's caller. Once agreed, it goes in
the right layer with checks in `tests/`, and `./build.sh` passes on every
target. Bigger, optional pieces get their own folder.

Considered and left out, until a second project needs them: matrices and quaternions, noise,
and a Godot shell (the node that forwards Godot's callbacks to plain game
functions: iso and shooter each have their own, and too little of it is
the same).
