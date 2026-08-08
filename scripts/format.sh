#!/usr/bin/env bash
# Format ofxKit C/C++ sources with the addon .clang-format (same rules as openFrameworks core).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

if ! command -v clang-format >/dev/null 2>&1; then
	echo "clang-format not found. Install LLVM clang-format or add it to PATH." >&2
	exit 1
fi

shopt -s globstar nullglob
files=()
for f in src/**/*.cpp src/**/*.h src/**/*.hpp; do
	[[ -f "$f" ]] || continue
	files+=("$f")
done

if [[ ${#files[@]} -eq 0 ]]; then
	echo "No source files under src/." >&2
	exit 1
fi

clang-format -i -style=file "${files[@]}"
echo "Formatted ${#files[@]} file(s) in ${ROOT}/src"
