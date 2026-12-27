#!/bin/sh
# Builds and runs opp-probe, state-probe and hash-probe against the YM2151 / YM2164 of a given tree.
#
#   sh build-probe.sh <blueMSX/Src of the tree under test> <Nuked-OPM checkout> [output directory]
#
# The output directory defaults to a fresh temporary one, so nothing is left in the working tree.
# Exit status is non-zero if a build or a check fails. hash-probe only prints; compare its lines
# between two trees.
#
# CORE_C, if set, names a MameYM2151.c to build instead of the tree's own, for running the probes on
# a deliberately broken copy kept outside the tree.
#
# OLD=1 is for a tree from before YM2151Variant: state-probe is left out, because it needs the
# variant, and opp-probe is expected to fail there.
set -e

if [ -z "$2" ]; then
    echo "usage: $0 <blueMSX/Src> <Nuked-OPM> [outdir]" >&2
    exit 2
fi

winpath() { (cd "$1" && (pwd -W 2>/dev/null || pwd)); }

here=$(winpath "$(dirname "$0")")
src=$(winpath "$1")
nuked=$(winpath "$2")
stub="$(winpath "$(dirname "$0")/../../y8960/tests")/opl2ex-host-stub.c"
out=${3:-$(mktemp -d)}
mkdir -p "$out"
out=$(winpath "$out")

vswhere="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
vsdir=$("$vswhere" -products '*' -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | head -1 | tr -d '\r')
if [ -z "$vsdir" ]; then
    echo "no Visual Studio with the C++ tools found" >&2
    exit 2
fi

cc="cl /nologo /W3 /wd4100 /O2 /TC /D_CRT_SECURE_NO_WARNINGS"
for d in SoundChips Memory Common Board Arch Utils Media VideoChips Emulator Debugger Language IoDevice Z80; do
    cc="$cc /I\"$src/$d\""
done
core=${CORE_C:-$src/SoundChips/MameYM2151.c}
core="\"$(winpath "$(dirname "$core")")/$(basename "$core")\""

bat="$out/build.bat"
{
    printf '@echo off\r\n'
    printf 'call "%s/VC/Auxiliary/Build/vcvars64.bat" >nul || exit /b 1\r\n' "$vsdir"
    printf 'cd /d "%s" || exit /b 1\r\n' "$out"
    printf '%s /I"%s" "%s/opp-probe.c" "%s/SoundChips/ym2151.c" %s "%s" "%s/opm.c" /Fe:opp-probe.exe || exit /b 1\r\n' \
        "$cc" "$nuked" "$here" "$src" "$core" "$stub" "$nuked"
    printf '%s %s "%s/hash-probe.c" %s /Fe:hash-probe.exe || exit /b 1\r\n' "$cc" "${OLD:+/DOLD}" "$here" "$core"
    if [ -z "$OLD" ]; then
        printf '%s "%s/state-probe.c" %s /Fe:state-probe.exe || exit /b 1\r\n' "$cc" "$here" "$core"
    fi
} > "$bat"

cmd //c "$(cygpath -w "$bat")" > "$out/build.log" 2>&1 || { cat "$out/build.log"; exit 2; }

status=0
"$out/opp-probe.exe" || status=1
[ -n "$OLD" ] || "$out/state-probe.exe" || status=1
"$out/hash-probe.exe" || status=1
exit $status
