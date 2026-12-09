#!/usr/bin/env bash
# Fail unless a Windows zip is exactly the remake package and nothing else.
# No original game data: no .sar, .bin, .grp, drivers, or a second executable.
set -euo pipefail
ZIP="${1:?zip path}"
[ -f "$ZIP" ] || { echo "missing $ZIP" >&2; exit 1; }

mapfile -t entries < <(unzip -Z1 "$ZIP" | LC_ALL=C sort)
[ "${#entries[@]}" -ge 1 ] || { echo "empty zip" >&2; exit 1; }

# first entry is the directory the build script zips (trailing slash)
dir="${entries[0]}"
case "$dir" in
  */) ;;
  *) echo "zip does not start with a directory: $dir" >&2; exit 1 ;;
esac

want=(
  "${dir}"
  "${dir}LICENSE"
  "${dir}README.txt"
  "${dir}SDL2-LICENSE.txt"
  "${dir}SDL2.dll"
  "${dir}extra.ini"
  "${dir}zeliard.exe"
  "${dir}zeliard.ini"
)
if [ "${#entries[@]}" -ne "${#want[@]}" ]; then
  echo "expected ${#want[@]} entries, found ${#entries[@]}:" >&2
  printf '  %s\n' "${entries[@]}" >&2
  exit 1
fi
for i in "${!want[@]}"; do
  if [ "${entries[$i]}" != "${want[$i]}" ]; then
    echo "entry $i: got ${entries[$i]}, want ${want[$i]}" >&2
    exit 1
  fi
done

# README is the quickstart (CRLF is fine; strip CRs before matching)
readme=$(unzip -p "$ZIP" "${dir}README.txt" | tr -d '\r')
printf '%s\n' "$readme" | grep -q "folder named zeliard next to zeliard.exe" \
  || { echo "README.txt is missing the quickstart" >&2; exit 1; }
ini=$(unzip -p "$ZIP" "${dir}zeliard.ini" | tr -d '\r')
printf '%s\n' "$ini" | grep -q "^# jump_height=" \
  || { echo "zeliard.ini is missing the commented jump_height example" >&2; exit 1; }
printf '%s\n' "$ini" | grep -q "^# upscale=" \
  || { echo "zeliard.ini is missing the commented upscale example" >&2; exit 1; }

echo "zip ok: ${#entries[@]} entries, no game data"
printf '  %s\n' "${entries[@]}"
