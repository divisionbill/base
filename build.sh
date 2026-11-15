#!/bin/sh
# Builds and runs the tests on every target the library promises to work on,
# with every warning an error. A change to the library is done when this
# passes.
#
#   ./build.sh          every target that has a compiler here
#   ./build.sh linux    one: linux (C++17, sanitizers), linux20 (C++20), win32 (i686), win64 (x86_64)
#
# godot/ needs godot-cpp's headers: GODOT_CPP=<a godot-cpp checkout> and
# GODOT_CPP_GEN=<its generated include folder> (a project's build/godot-cpp/gen/include)
# check it against them; without them it is skipped.
set -e
cd "$(dirname "$0")"
mkdir -p build

# The strictest flags any project builds with. No exceptions, no RTTI: the
# library must fit in a godot-cpp extension and a DLL inside another program.
# -ffp-contract=off (and SSE on 32-bit Windows, below): floats give the same
# bits on every target, see base/math.h.
FLAGS="-g -Wall -Wextra -Wpedantic -Werror -Wconversion -Wsign-conversion -Wshadow -Wformat=2
       -Wmissing-declarations -fno-exceptions -fno-rtti -ffp-contract=off -I."
ONLY="$*"

wanted() {
    [ -z "$ONLY" ] && return 0
    case " $ONLY " in *" $1 "*) return 0 ;; esac
    return 1
}

# Runs a test program, its output marked with the target; fails when it does.
run() {   # name, command...
    name="$1"
    shift
    status=0
    "$@" >build/run.txt 2>&1 || status=$?
    tr -d '\r' <build/run.txt | sed "s/^/$name: /"
    return $status
}

target() {   # name, compiler, standard, runner (empty: run directly), extra flags, "hook" for 32-bit Windows
    wanted "$1" || return 0
    if ! command -v "$2" >/dev/null; then
        echo "skipped $1: no $2"
        return 0
    fi

    # Every header compiles alone: it includes what it needs.
    for h in base/*.h os/*.h net/*.h; do
        $2 $FLAGS -std=$3 -x c++ -fsyntax-only "$h"
    done

    suffix=""
    [ -n "$4" ] && suffix=".exe"
    base_test="build/base_test_$1$suffix"
    os_test="build/os_test_$1$suffix"
    net_test="build/net_test_$1$suffix"
    net_libs=""
    [ -n "$4" ] && net_libs="-lws2_32" # the Windows targets
    $2 $FLAGS -std=$3 $5 tests/base_test.cpp tests/second.cpp -o "$base_test"
    $2 $FLAGS -std=$3 $5 tests/os_test.cpp -o "$os_test"
    $2 $FLAGS -std=$3 $5 tests/net_test.cpp -o "$net_test" $net_libs
    rm -rf "build/files_$1"
    if [ "$6" = "hook" ]; then
        $2 $FLAGS -std=$3 -x c++ -fsyntax-only hook/hook.h
        $2 $FLAGS -std=$3 $5 -shared -Wl,--kill-at tests/hook_proxy.cpp -o "build/hook_proxy_$1.dll"
        $2 $FLAGS -std=$3 $5 tests/hook_test.cpp -o "build/hook_test_$1.exe"
    fi

    if [ -z "$4" ]; then
        run "$1" "./$base_test"
        run "$1" "./$os_test" "build/files_$1"
        run "$1" "./$net_test"
    elif command -v "$4" >/dev/null; then
        run "$1" env WINEDEBUG=-all "$4" "$base_test"
        run "$1" env WINEDEBUG=-all "$4" "$os_test" "build/files_$1"
        run "$1" env WINEDEBUG=-all "$4" "$net_test"
        if [ "$6" = "hook" ]; then
            run "$1" env WINEDEBUG=-all "$4" "build/hook_test_$1.exe" "build/files_$1" "build/hook_proxy_$1.dll"
        fi
    else
        echo "built $1 (no $4 to run it)"
    fi
}

target linux   g++                    c++17 ""   "-O1 -fsanitize=address,undefined -fno-omit-frame-pointer"
target linux20 g++                    c++20 ""   "-O2"
target win32   i686-w64-mingw32-g++   c++17 wine "-O2 -static -msse2 -mfpmath=sse" hook
target win64   x86_64-w64-mingw32-g++ c++17 wine "-O2 -static"

# hook/ is 32-bit only for now: a 64-bit build must refuse it.
if wanted win64 && command -v x86_64-w64-mingw32-g++ >/dev/null; then
    if x86_64-w64-mingw32-g++ $FLAGS -std=c++17 -x c++ -fsyntax-only hook/hook.h 2>/dev/null; then
        echo "win64: hook/hook.h compiled in a 64-bit build"
        exit 1
    fi
fi

# godot/convert.h, against a real godot-cpp.
if wanted godot; then
    if [ -n "$GODOT_CPP" ] && [ -n "$GODOT_CPP_GEN" ]; then
        g++ $FLAGS -std=c++17 \
            -isystem "$GODOT_CPP/include" -isystem "$GODOT_CPP/gdextension" -isystem "$GODOT_CPP_GEN" \
            -x c++ -fsyntax-only godot/convert.h
        for standard in c++17 c++20; do
            g++ $FLAGS -std=$standard \
                -isystem "$GODOT_CPP/include" -isystem "$GODOT_CPP/gdextension" -isystem "$GODOT_CPP_GEN" \
                -fsyntax-only tests/godot_test.cpp
        done
        echo "godot: convert.h and the library inside a GDExtension ok"
    else
        echo "skipped godot: set GODOT_CPP and GODOT_CPP_GEN"
    fi
fi
