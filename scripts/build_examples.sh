#!/usr/bin/env bash
# Build all ofxKit examples (example-* directories).
#
# Copies platform Makefile/config.make from openFrameworks templates, then runs
# make for each example. Safe to run locally or from GitHub Actions.
#
# Usage:
#   ./scripts/build_examples.sh
#   OF_ROOT=/path/to/openFrameworks TARGET=linux64 ./scripts/build_examples.sh
#   ./scripts/build_examples.sh --target msys2 --jobs 8
#   ./scripts/build_examples.sh --keep-going
#   ./scripts/build_examples.sh --compile-of
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OFXKIT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

OF_ROOT="${OF_ROOT:-$(cd "$OFXKIT_ROOT/../.." && pwd)}"
TARGET="${TARGET:-}"
JOBS="${JOBS:-}"
GOAL="${GOAL:-DebugNoOF}"
KEEP_GOING=0
COPY_TEMPLATES=1
COMPILE_OF=0

usage() {
	cat <<'EOF'
Usage: build_examples.sh [options]

Build every example-* directory under the ofxKit addon root.

Options:
  --of-root PATH       openFrameworks root (default: ../../ from addon)
  --target TARGET      Platform template name (linux64, msys2, macos, …)
                       Default: auto-detect from uname / MSYSTEM
  --jobs, -j N         Parallel make jobs (default: nproc or 4)
  --goal GOAL          make target (default: DebugNoOF)
  --compile-of         Build openFrameworks core once (Debug) before examples
  --keep-going         Continue after a failed example; exit 1 at the end
  --no-copy-templates  Do not overwrite Makefile/config.make from OF templates
  -h, --help           Show this help

Environment (override flags):
  OF_ROOT, TARGET, JOBS, GOAL
EOF
}

while [[ $# -gt 0 ]]; do
	case "$1" in
		--of-root)
			OF_ROOT="$(cd "$2" && pwd)"
			shift 2
			;;
		--target)
			TARGET="$2"
			shift 2
			;;
		--jobs|-j)
			JOBS="$2"
			shift 2
			;;
		--goal)
			GOAL="$2"
			shift 2
			;;
		--keep-going)
			KEEP_GOING=1
			shift
			;;
		--compile-of)
			COMPILE_OF=1
			shift
			;;
		--no-copy-templates)
			COPY_TEMPLATES=0
			shift
			;;
		-h|--help)
			usage
			exit 0
			;;
		*)
			echo "Unknown option: $1" >&2
			usage >&2
			exit 1
			;;
	esac
done

detect_target() {
	if [[ -n "$TARGET" ]]; then
		return
	fi

	if [[ -n "${MSYSTEM:-}" ]]; then
		TARGET=msys2
		return
	fi

	case "$(uname -s)" in
		Linux*) TARGET=linux64 ;;
		Darwin*) TARGET=macos ;;
		MINGW*|MSYS*|CYGWIN*) TARGET=msys2 ;;
		*)
			echo "Cannot detect TARGET; set TARGET explicitly." >&2
			exit 1
			;;
	esac
}

detect_jobs() {
	if [[ -n "$JOBS" ]]; then
		return
	fi
	if command -v nproc >/dev/null 2>&1; then
		JOBS="$(nproc)"
	elif [[ -n "${NUMBER_OF_PROCESSORS:-}" ]]; then
		JOBS="$NUMBER_OF_PROCESSORS"
	else
		JOBS=4
	fi
}

detect_target
detect_jobs

TEMPLATE_DIR="$OF_ROOT/scripts/templates/$TARGET"
if [[ ! -d "$TEMPLATE_DIR" ]]; then
	echo "Template directory not found: $TEMPLATE_DIR" >&2
	echo "Set TARGET to a valid scripts/templates/<platform> name." >&2
	exit 1
fi

if [[ ! -f "$OF_ROOT/libs/openFrameworksCompiled/project/makefileCommon/compile.project.mk" ]]; then
	echo "OF_ROOT does not look like openFrameworks: $OF_ROOT" >&2
	exit 1
fi

compile_of_core() {
	echo "##[group]Compiling openFrameworks core (Debug)"
	local -a extra_args=()
	if [[ "$TARGET" == "msys2" ]]; then
		extra_args+=(
			'PLATFORM_CFLAGS+= -Wa,-mbig-obj'
			'PLATFORM_CXXFLAGS+= -fext-numeric-literals -Wa,-mbig-obj'
		)
	fi
	make -j"$JOBS" -C "$OF_ROOT/libs/openFrameworksCompiled/project" Debug "${extra_args[@]}"
	echo "##[endgroup]"
}

patch_example_config_make() {
	local example=$1
	if grep -q 'ofkitty_example_flags.mk' "$example/config.make" 2>/dev/null; then
		return
	fi
	cat >> "$example/config.make" <<'EOF'

# ofKitty heavy-stack compile flags
-include ../scripts/ofkitty_example_flags.mk
EOF
}

if [[ $COMPILE_OF -eq 1 ]]; then
	compile_of_core
fi

cd "$OFXKIT_ROOT"

shopt -s nullglob
examples=(example-*)
if [[ ${#examples[@]} -eq 0 ]]; then
	echo "No example-* directories under $OFXKIT_ROOT" >&2
	exit 1
fi

echo "##[group]Building ofxKit examples (TARGET=$TARGET GOAL=$GOAL JOBS=$JOBS)"
echo "OF_ROOT=$OF_ROOT"
echo "OFXKIT_ROOT=$OFXKIT_ROOT"

total=0
built=0
skipped=0
failed=0
failed_list=()

copy_templates() {
	local example=$1
	if [[ $COPY_TEMPLATES -eq 0 ]]; then
		patch_example_config_make "$example"
		return
	fi
	cp "$TEMPLATE_DIR/Makefile" "$example/"
	cp "$TEMPLATE_DIR/config.make" "$example/"
	patch_example_config_make "$example"
}

should_skip_example() {
	local example=$1
	if [[ ! -f "$example/addons.make" ]]; then
		echo "Skipping $example (no addons.make)"
		return 0
	fi
	if [[ ! -f "$example/src/main.cpp" ]]; then
		echo "Skipping $example (no src/main.cpp)"
		return 0
	fi
	return 1
}

run_make() {
	local example=$1
	if [[ "$TARGET" == "emscripten" ]]; then
		(
			cd "$example"
			if command -v emmake >/dev/null 2>&1; then
				emmake make -j"$JOBS" "$GOAL"
			else
				make -j"$JOBS" "$GOAL"
			fi
		)
	else
		make -j"$JOBS" -C "$example" "$GOAL"
	fi
}

for example in "${examples[@]}"; do
	[[ -d "$example" ]] || continue
	((total++)) || true

	echo "##[group]$example"

	if should_skip_example "$example"; then
		((skipped++)) || true
		echo "##[endgroup]"
		continue
	fi

	copy_templates "$example"

	if run_make "$example"; then
		((built++)) || true
		echo "OK: $example"
	else
		((failed++)) || true
		failed_list+=("$example")
		echo "FAILED: $example" >&2
		if [[ $KEEP_GOING -eq 0 ]]; then
			echo "##[endgroup]"
			echo "##[endgroup]"
			echo "Build stopped after failure in $example (use --keep-going to continue)" >&2
			exit 1
		fi
	fi

	echo "##[endgroup]"
done

echo "##[endgroup]"
echo "Done: built=$built skipped=$skipped failed=$failed total=$total"

if [[ $failed -gt 0 ]]; then
	echo "Failed examples:" >&2
	for ex in "${failed_list[@]}"; do
		echo "  - $ex" >&2
	done
	exit 1
fi
