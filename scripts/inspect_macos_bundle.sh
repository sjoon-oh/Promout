#!/usr/bin/env bash
set -euo pipefail

bundle_path="${1:-build/debug/src/Promout.app}"
info_plist="$bundle_path/Contents/Info.plist"
macos_dir="$bundle_path/Contents/MacOS"

if [[ ! -d "$bundle_path" ]]; then
    echo "Bundle directory does not exist: $bundle_path" >&2
    exit 1
fi

if [[ ! -f "$info_plist" ]]; then
    echo "Info.plist does not exist: $info_plist" >&2
    exit 1
fi

if command -v /usr/libexec/PlistBuddy >/dev/null 2>&1; then
    executable_name="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$info_plist")"
else
    executable_name="$(grep -A1 'CFBundleExecutable' "$info_plist" | tail -n1 | sed -E 's/.*<string>(.*)<\/string>.*/\1/')"
fi

expected_executable="$macos_dir/$executable_name"

echo "Bundle: $bundle_path"
echo "CFBundleExecutable: $executable_name"
echo "Expected executable: $expected_executable"
echo

echo "Contents/MacOS:"
ls -la "$macos_dir" || true
echo

if [[ -x "$expected_executable" ]]; then
    echo "OK: executable exists and is executable."
else
    echo "ERROR: executable is missing or not executable." >&2
    echo "Run: cmake --build build/debug --target Promout --verbose" >&2
    exit 2
fi
