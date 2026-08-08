#!/usr/bin/env bash
# Ensure ofKitty-stack examples include platform-safe compile flags in config.make.
#
# Adds -include to scripts/ofkitty_example_flags.mk (fext-numeric-literals;
# -mbig-obj only on MinGW/MSYS). Safe on Linux/WSL/macOS/MSYS2.
#
# Usage (from openFrameworks root or any cwd):
#   addons/ofxKit/scripts/patch_ofkitty_config_flags.sh
#   addons/ofxKit/scripts/patch_ofkitty_config_flags.sh --dry-run
#   addons/ofxKit/scripts/patch_ofkitty_config_flags.sh --all-examples
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OFXKIT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
OF_ROOT="${OF_ROOT:-$(cd "$OFXKIT_ROOT/../.." && pwd)}"
ADDONS_ROOT="$OF_ROOT/addons"
FLAGS_MK="$OFXKIT_ROOT/scripts/ofkitty_example_flags.mk"
MARKER='ofkitty_example_flags.mk'

DRY_RUN=0
ALL_EXAMPLES=0

usage() {
	cat <<'EOF'
Usage: patch_ofkitty_config_flags.sh [options]

Patch config.make in ofKitty-stack examples to -include ofkitty_example_flags.mk.
Removes legacy unconditional -Wa,-mbig-obj lines if present.

Options:
  --dry-run       Print changes without writing
  --all-examples  Also patch any example-* with addons.make (not just EnTT stack)
  -h, --help
EOF
}

while [[ $# -gt 0 ]]; do
	case "$1" in
		--dry-run) DRY_RUN=1; shift ;;
		--all-examples) ALL_EXAMPLES=1; shift ;;
		-h|--help) usage; exit 0 ;;
		*) echo "Unknown option: $1" >&2; usage >&2; exit 1 ;;
	esac
done

if [[ ! -f "$FLAGS_MK" ]]; then
	echo "Missing $FLAGS_MK" >&2
	exit 1
fi

relative_include() {
	local example_dir=$1
	python3 -c "
import os, sys
ex = os.path.normpath(sys.argv[1])
target = os.path.normpath(sys.argv[2])
print(os.path.relpath(target, ex).replace(os.sep, '/'))
" "$example_dir" "$FLAGS_MK"
}

needs_ofkitty_flags() {
	local addons_make=$1
	if [[ $ALL_EXAMPLES -eq 1 ]]; then
		return 0
	fi
	grep -qE 'ofx(EnTTKit|EnTTInspector|Kit|VectorKit|DocumentKit|ImGui)' "$addons_make" 2>/dev/null
}

strip_legacy_mbig_block() {
	local file=$1
	local tmp
	tmp="$(mktemp)"
	awk '
	/^[[:space:]]*PROJECT_CFLAGS \+= -fext-numeric-literals -Wa,-mbig-obj/ { next }
	/^[[:space:]]*PROJECT_CFLAGS \+= -Wa,-mbig-obj[[:space:]]*$/ { next }
	/^[[:space:]]*_OF_UNAME_S :=/ { skip=1; next }
	skip && /^[[:space:]]*ifneq/ { next }
	skip && /^[[:space:]]*PROJECT_CFLAGS \+= -Wa,-mbig-obj/ { next }
	skip && /^[[:space:]]*endif[[:space:]]*$/ { skip=0; next }
	skip { next }
	/ofxkit_build_examples_msys2_patches/ { next }
	{ print }
	' "$file" > "$tmp"
	if [[ $DRY_RUN -eq 1 ]]; then
		if ! cmp -s "$file" "$tmp"; then
			echo "  would strip legacy mbig-obj block"
		fi
	else
		mv "$tmp" "$file"
	fi
	rm -f "$tmp" 2>/dev/null || true
}

patch_config() {
	local config=$1
	local example_dir
	example_dir="$(dirname "$config")"

	if grep -q "$MARKER" "$config" 2>/dev/null; then
		strip_legacy_mbig_block "$config"
		return 0
	fi

	local rel
	rel="$(relative_include "$example_dir")"
	local block="# ofKitty heavy-stack compile flags
-include $rel"

	if [[ $DRY_RUN -eq 1 ]]; then
		echo "  would append:"
		echo "$block" | sed 's/^/    /'
		return 0
	fi

	strip_legacy_mbig_block "$config"
	{
		echo ""
		echo "$block"
	} >> "$config"
}

patched=0
skipped=0

while IFS= read -r -d '' addons_make; do
	example_dir="$(dirname "$addons_make")"
	config="$example_dir/config.make"

	if ! needs_ofkitty_flags "$addons_make"; then
		((skipped++)) || true
		continue
	fi

	if [[ ! -f "$config" ]]; then
		if [[ $DRY_RUN -eq 1 ]]; then
			echo "SKIP (no config.make): $example_dir"
		else
			touch "$config"
			patch_config "$config"
			echo "CREATED: $config"
		fi
		((patched++)) || true
		continue
	fi

	if grep -q "$MARKER" "$config" && ! grep -q 'Wa,-mbig-obj' "$config" 2>/dev/null; then
		((skipped++)) || true
		continue
	fi

	echo "PATCH: $config"
	patch_config "$config"
	((patched++)) || true
done < <(find "$ADDONS_ROOT" -name addons.make -print0)

echo "Done: patched=$patched skipped=$skipped (addons root: $ADDONS_ROOT)"
