#!/bin/bash
# The compiler for a Linux release: clang and ld.lld, the libraries they need and their licences, copied from a Debian or
# Ubuntu system (or a root folder of one) that has the packages clang-<version> and lld-<version>.
#   scripts/bundle_clang.sh <root, / for this system> <llvm version> <new folder>
# Then configure with -DXBE_BUNDLE_CLANG=<new folder>. Take the oldest system the release is for: the tools need its glibc.
set -euo pipefail
root=${1%/} version=$2 out=$3
[ ! -e "$out" ] || { echo "$out exists already"; exit 1; }
mkdir -p "$out/bin" "$out/lib" "$out/licenses"
cp -L "$root/usr/lib/llvm-$version/bin/clang" "$out/bin/clang"
cp -L "$root/usr/lib/llvm-$version/bin/lld" "$out/bin/ld.lld"

needs() { readelf -d "$1" | sed -n 's/.*(NEEDED).*\[\(.*\)\].*/\1/p'; }
queue=$(needs "$out/bin/clang"; needs "$out/bin/ld.lld")
while [ -n "$queue" ]; do
    next=
    for name in $queue; do
        case $name in libc.so.*|libm.so.*|libstdc++.so.*|libgcc_s.so.*|ld-linux*) continue ;; esac  # the game needs these too
        [ ! -e "$out/lib/$name" ] || continue
        found=
        for dir in "usr/lib/llvm-$version/lib" usr/lib/x86_64-linux-gnu lib/x86_64-linux-gnu; do
            if [ -e "$root/$dir/$name" ]; then found=$root/$dir/$name; break; fi
        done
        [ -n "$found" ] || { echo "$name not found"; exit 1; }
        cp -L "$found" "$out/lib/$name"
        next+=" $(needs "$out/lib/$name")"
    done
    queue=${next# }
done

for package in "clang-$version" libedit2 libbsd0 libmd0 libffi8 libtinfo6 libxml2 libicu70 liblzma5 zlib1g; do
    if [ -e "$root/usr/share/doc/$package/copyright" ]; then
        cp -L "$root/usr/share/doc/$package/copyright" "$out/licenses/$package.txt"
    else
        echo "no licence text for $package: check which package its library is from"
    fi
done
chmod 755 "$out"/bin/*
du -sh "$out"
