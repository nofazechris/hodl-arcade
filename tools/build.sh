#!/usr/bin/env bash
# Build the 20-game emulator. Run this from an MSYS2 UCRT64 shell.
# Expects the MAME source in ./mame. Extra arguments are passed on to make.
# With --test as the first argument, build hodltest.exe (adds the free games).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
test_flag=()
if [ "${1:-}" = "--test" ]; then test_flag=(--test); shift; fi
# Keep GPL code out: Donkey Kong 3 shares a driver with Donkey Kong. Safe to repeat.
python "$root/tools/remove_dkong3.py" "$root/mame"
# Without this, games sharing a file with such a clone fail MAME's self-check and will not start.
python "$root/tools/remove_orphan_clones.py" "$root/mame" "${test_flag[@]}"
read -r -a command <<< "$(python "$root/tools/build_command.py" "${test_flag[@]}" | tr -d '\r')"
cd "$root/mame"
"${command[@]}" "$@"
