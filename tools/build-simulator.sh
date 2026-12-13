#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
# Builds the browser simulator (build/web/simulator.wasm) on macOS or Linux.
# It uses the same sources and flags as tools/Build-Web.ps1 but skips its cache.
# Set FM1_WASI_SDK to an extracted WASI SDK 27 folder (default: build/tools/wasi-sdk-27.0-*).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
sdk="${FM1_WASI_SDK:-$(ls -d "$root"/build/tools/wasi-sdk-27.0-* 2>/dev/null | head -1)}"
if [ -z "$sdk" ] || [ ! -x "$sdk/bin/clang" ]; then
	echo "Set FM1_WASI_SDK to an extracted WASI SDK 27 folder." >&2
	exit 1
fi
mkdir -p "$root/build/web"
sources=$(cd "$root" && find app web third_party/synth -name '*.c' -not -path 'app/board/*' | LC_ALL=C sort)
includes=""
for dir in web/engine web/synth third_party/synth sdk/include app/synth app; do includes="$includes -I$root/$dir"; done
cd "$root"
# shellcheck disable=SC2086
"$sdk/bin/clang" --sysroot="$sdk/share/wasi-sysroot" \
	-std=c11 -O2 -fwrapv -fno-fast-math -ffp-contract=off \
	-DFM1_HOST_TEST -DFM1_OPEN_WEB -Wall -Wextra -Werror \
	-Wno-unused-function -Wno-array-parameter -mexec-model=reactor \
	$includes $sources \
	-Wl,--strip-all -Wl,-z,stack-size=131072 -Wl,--initial-memory=4194304 -Wl,--max-memory=33554432 \
	-o "$root/build/web/simulator.wasm"
echo "Built build/web/simulator.wasm"
