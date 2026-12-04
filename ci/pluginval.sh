#!/usr/bin/env bash
# Runs pluginval (Tracktion) on a built plug-in; fails if any test fails.
# usage: ci/pluginval.sh <path to .vst3 / .component> [strictness, default 10]
set -euo pipefail
plugin="$1"; level="${2:-10}"
case "${RUNNER_OS:-$(uname -s)}" in
    macOS|Darwin)          asset=pluginval_macOS.zip;   exe=pluginval.app/Contents/MacOS/pluginval ;;
    Windows*|MINGW*|MSYS*) asset=pluginval_Windows.zip; exe=pluginval.exe ;;
    *)                     asset=pluginval_Linux.zip;   exe=pluginval ;;
esac
dir="${PLUGINVAL_DIR:-$(mktemp -d)}"
if [ ! -e "$dir/$exe" ]; then
    curl -sSL -o "$dir/$asset" "https://github.com/Tracktion/pluginval/releases/download/v1.0.4/$asset"
    unzip -q -o "$dir/$asset" -d "$dir"
    chmod +x "$dir/$exe"
fi
"$dir/$exe" --strictness-level "$level" --validate-in-process --timeout-ms 300000 --validate "$plugin"
