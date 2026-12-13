#!/usr/bin/env bash
# Regenerates src/recomp/gen from the XBE, then builds build/etm (Linux, x86-64).
#   ./build-linux.sh              regenerate + build
#   ./build-linux.sh --build-only build without regenerating
#   ./build-linux.sh --analyze    redo the analysis first (after seeds.json changes)
#   ./build-linux.sh --package v1.2.3   also pack dist/EnterTheMatrixRecomp-v1.2.3-Linux-x64.tar.gz
#
# Layout, side by side:  xboxrecomp/ (v0.19.0 + patches/xboxrecomp-etm.patch),
# game_files/ (your extracted disc, with Default.xbe), etm/ (this repository).
#
# Needs: gcc or clang, cmake, ninja, python3 with the capstone module, and the
# SDL2 and OpenSSL development packages (Debian/Ubuntu: build-essential cmake
# ninja-build python3 python3-capstone libsdl2-dev libssl-dev).
set -euo pipefail
etm="$(cd "$(dirname "$0")" && pwd)"
root="$(dirname "$etm")"
build_only=0; analyze=0; version=""
while [ $# -gt 0 ]; do
    case "$1" in
        --build-only) build_only=1 ;;
        --analyze) analyze=1 ;;
        --package) version="${2:?--package needs a version like v1.2.3}"; shift ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
    shift
done

if [ "$build_only" = 0 ]; then
    xbe="$(find -L "$root/game_files/" -maxdepth 1 -iname default.xbe | head -1)"
    [ -n "$xbe" ] || { echo "game_files/Default.xbe is missing" >&2; exit 1; }
    # The analysis half (disassembly, function classification, ABI recovery)
    # is kept inside the toolkit folder and names the XBE it was made from.
    # Run it when asked, and when there is none for this XBE yet.
    summary="$root/xboxrecomp/tools/disasm/output/summary.json"
    if [ "$analyze" = 0 ] && ! python3 - "$summary" "$xbe" <<'PY'
import json, sys
try:
    sys.exit(0 if json.load(open(sys.argv[1]))["binary"] == sys.argv[2] else 1)
except Exception:
    sys.exit(1)
PY
    then analyze=1; fi
    if [ "$analyze" = 1 ]; then
        mkdir -p "$etm/build"
        (cd "$root/xboxrecomp" \
            && python3 -m tools.disasm "$xbe" --force --seed-functions "$etm/seeds.json" \
            && python3 -m tools.func_id "$xbe" && python3 -m tools.abi_analysis "$xbe") \
            > "$etm/build/analyze.log" 2>&1 \
            || { tail -20 "$etm/build/analyze.log"; echo "analysis failed" >&2; exit 1; }
        grep -E 'Total functions|functions detected|seed' "$etm/build/analyze.log" || true
    fi
    # Generate into a staging folder and copy over only the files whose content
    # changed, so the build recompiles a handful of chunks instead of all of them.
    gen="$etm/src/recomp/gen"; stage="$etm/build/gen_stage"
    mkdir -p "$gen" "$stage"
    [ -f "$gen/recomp_types.h" ] && cp "$gen/recomp_types.h" "$stage/"
    (cd "$root/xboxrecomp" && python3 -m tools.recomp "$xbe" --all --split 250 \
        --game-name 'Enter the Matrix' \
        --exclude-manual "$etm/src/etm_overrides.c" \
        --gen-dir "$stage") > "$etm/build/recomp.log" 2>&1 \
        || { tail -20 "$etm/build/recomp.log"; echo "recomp failed" >&2; exit 1; }
    grep -E 'Excluding|functions \(|unresolved|failed' "$etm/build/recomp.log" || true
    changed=0
    for f in "$stage"/*; do
        [ -f "$f" ] || continue
        if ! cmp -s "$f" "$gen/$(basename "$f")"; then cp "$f" "$gen/"; changed=$((changed + 1)); fi
    done
    echo "generated files changed: $changed"
fi

cmake -S "$etm" -B "$etm/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DXBOXRECOMP_DIR="$root/xboxrecomp" > "$etm/build_configure.log" 2>&1 \
    || { tail -30 "$etm/build_configure.log"; exit 1; }
cmake --build "$etm/build" > "$etm/build.log" 2>&1 \
    || { grep -E 'error|undefined reference|FAILED|Killed' "$etm/build.log" | head -30; exit 1; }
echo "built $etm/build/etm"

if [ -n "$version" ]; then
    case "$version" in v[0-9]*.[0-9]*.[0-9]*) ;; *) echo "version looks like v1.2.3" >&2; exit 2 ;; esac
    name="EnterTheMatrixRecomp-$version-Linux-x64"
    stage="$etm/dist/$name"
    rm -rf "$stage"; mkdir -p "$stage/licenses"
    cp "$etm/build/etm" "$etm/README.md" "$stage/"
    strip "$stage/etm"
    cp "$root/xboxrecomp/LICENSE" "$stage/licenses/xboxrecomp-MIT.txt"
    cp "$root/xboxrecomp/LICENSES/"* "$stage/licenses/"
    tar -C "$etm/dist" -czf "$etm/dist/$name.tar.gz" "$name"
    rm -rf "$stage"
    ls -la "$etm/dist/$name.tar.gz"
fi
