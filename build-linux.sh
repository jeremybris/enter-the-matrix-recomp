#!/usr/bin/env bash
# Regenerates src/recomp/gen from the XBE, then builds build/etm (Linux, x86-64).
#   ./build-linux.sh              regenerate + build
#   ./build-linux.sh --build-only build without regenerating
#   ./build-linux.sh --analyze    redo the analysis first (after seeds.json changes)
#   ./build-linux.sh --package v1.2.3   also pack dist/EnterTheMatrixRecomp-v1.2.3-Linux-x64.tar.gz
#   ./build-linux.sh --rev0       the same for the first USA release: its disc is
#                                 game_files_rev0/, its analysis analysis_rev0/, its
#                                 code src/recomp/gen_rev0 and its program build_rev0/etm_rev0.
#                                 --package puts build_rev0/etm_rev0 in the archive when it is there.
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
build_only=0; analyze=0; version=""; rev0=0
while [ $# -gt 0 ]; do
    case "$1" in
        --build-only) build_only=1 ;;
        --analyze) analyze=1 ;;
        --rev0) rev0=1 ;;
        --package) version="${2:?--package needs a version like v1.2.3}"; shift ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
    shift
done

if [ "$rev0" = 1 ]; then
    files=game_files_rev0; build="$etm/build_rev0"; gen="$etm/src/recomp/gen_rev0"; exe=etm_rev0
    an="$root/analysis_rev0"; disasm="$an/disasm"
    dirs=(--disasm-dir "$an/disasm" --func-id-dir "$an/func_id" --abi-dir "$an/abi")
else
    files=game_files; build="$etm/build"; gen="$etm/src/recomp/gen"; exe=etm
    disasm="$root/xboxrecomp/tools/disasm/output"; dirs=()
fi

if [ "$build_only" = 0 ]; then
    xbe="$(find -L "$root/$files/" -maxdepth 1 -iname default.xbe | head -1)"
    [ -n "$xbe" ] || { echo "$files/Default.xbe is missing" >&2; exit 1; }
    # The analysis half (disassembly, function classification, ABI recovery)
    # is kept inside the toolkit folder and names the XBE it was made from.
    # Run it when asked, and when there is none for this XBE yet.
    summary="$disasm/summary.json"
    if [ "$analyze" = 0 ] && ! python3 - "$summary" "$xbe" <<'PY'
import json, sys
try:
    sys.exit(0 if json.load(open(sys.argv[1]))["binary"] == sys.argv[2] else 1)
except Exception:
    sys.exit(1)
PY
    then analyze=1; fi
    if [ "$analyze" = 1 ]; then
        mkdir -p "$build"
        if [ "$rev0" = 1 ]; then
            # The disassembler reads the layout from <name>_analysis.json beside
            # the XBE, and finds Rev 1's seeded function by itself in this one.
            (cd "$root/xboxrecomp" \
                && python3 -m tools.xbe_parser "$xbe" --json "$(dirname "$xbe")/etm_analysis.json" \
                && python3 -m tools.disasm "$xbe" --force -o "$an/disasm" \
                && python3 -m tools.func_id "$xbe" --functions "$an/disasm/functions.json" \
                       --strings "$an/disasm/strings.json" --xrefs "$an/disasm/xrefs.json" -o "$an/func_id" \
                && python3 -m tools.abi_analysis "$xbe" --disasm-dir "$an/disasm" \
                       --func-id-dir "$an/func_id" --output-dir "$an/abi") \
                > "$build/analyze.log" 2>&1 \
                || { tail -20 "$build/analyze.log"; echo "analysis failed" >&2; exit 1; }
        else
            (cd "$root/xboxrecomp" \
                && python3 -m tools.disasm "$xbe" --force --seed-functions "$etm/seeds.json" \
                && python3 -m tools.func_id "$xbe" && python3 -m tools.abi_analysis "$xbe") \
                > "$build/analyze.log" 2>&1 \
                || { tail -20 "$build/analyze.log"; echo "analysis failed" >&2; exit 1; }
        fi
        grep -E 'Total functions|functions detected|seed' "$build/analyze.log" || true
    fi
    # Generate into a staging folder and copy over only the files whose content
    # changed, so the build recompiles a handful of chunks instead of all of them.
    stage="$build/gen_stage"
    mkdir -p "$gen" "$stage"
    [ -f "$gen/recomp_types.h" ] && cp "$gen/recomp_types.h" "$stage/"
    # The hooks are written for Rev 1; the first release gets a copy with every
    # address moved to where that release has it (src/rev0_map.txt).
    manual="$etm/src/etm_overrides.c"
    if [ "$rev0" = 1 ]; then
        manual="$stage/etm_overrides_rev0.c"
        python3 "$etm/tools/rev0_overrides.py" "$etm/src/etm_overrides.c" "$etm/src/rev0_map.txt" "$manual"
    fi
    (cd "$root/xboxrecomp" && python3 -m tools.recomp "$xbe" --all --split 250 \
        --game-name 'Enter the Matrix' \
        --exclude-manual "$manual" "${dirs[@]}" \
        --gen-dir "$stage") > "$build/recomp.log" 2>&1 \
        || { tail -20 "$build/recomp.log"; echo "recomp failed" >&2; exit 1; }
    grep -E 'Excluding|functions \(|unresolved|failed' "$build/recomp.log" || true
    changed=0
    for f in "$stage"/*; do
        [ -f "$f" ] || continue
        if ! cmp -s "$f" "$gen/$(basename "$f")"; then cp "$f" "$gen/"; changed=$((changed + 1)); fi
    done
    echo "generated files changed: $changed"
fi

cmake -S "$etm" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DETM_REV0="$rev0" \
      -DXBOXRECOMP_DIR="$root/xboxrecomp" > "${build}_configure.log" 2>&1 \
    || { tail -30 "${build}_configure.log"; exit 1; }
cmake --build "$build" > "$build.log" 2>&1 \
    || { grep -E 'error|undefined reference|FAILED|Killed' "$build.log" | head -30; exit 1; }
echo "built $build/$exe"

if [ -n "$version" ]; then
    case "$version" in v[0-9]*.[0-9]*.[0-9]*) ;; *) echo "version looks like v1.2.3" >&2; exit 2 ;; esac
    name="EnterTheMatrixRecomp-$version-Linux-x64"
    stage="$etm/dist/$name"
    rm -rf "$stage"; mkdir -p "$stage/licenses"
    cp "$etm/build/etm" "$etm/README.md" "$stage/"
    strip "$stage/etm"
    # The program for the first USA release goes beside it: etm starts it for that disc.
    if [ -f "$etm/build_rev0/etm_rev0" ]; then
        cp "$etm/build_rev0/etm_rev0" "$stage/"; strip "$stage/etm_rev0"
    else
        echo "warning: build_rev0/etm_rev0 is missing, so this archive plays Rev 1 only" >&2
    fi
    cp "$root/xboxrecomp/LICENSE" "$stage/licenses/xboxrecomp-MIT.txt"
    cp "$root/xboxrecomp/LICENSES/"* "$stage/licenses/"
    tar -C "$etm/dist" -czf "$etm/dist/$name.tar.gz" "$name"
    rm -rf "$stage"
    ls -la "$etm/dist/$name.tar.gz"
fi
