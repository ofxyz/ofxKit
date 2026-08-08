#!/usr/bin/env bash
set -o pipefail
cd /d/repos/openFrameworks/addons/ofxKit/example-pointPicker || exit 99
mingw32-make -j8 Debug 2>&1 | tee /tmp/ppbuild.log | tail -n 12
echo "BUILD_EXIT=${PIPESTATUS[0]}"
