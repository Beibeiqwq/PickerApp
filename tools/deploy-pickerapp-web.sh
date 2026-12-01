#!/usr/bin/env bash
set -euo pipefail
umask 077

fail() {
  printf '%s\n' "$*" >&2
  exit 1
}

release_id=${1:-}
[[ $release_id =~ ^[0-9]{8}-[0-9]{6}-[0-9a-f]{8}$ ]] || fail 'Invalid release ID.'
project_dir="$HOME/picker-robot-server"
archive="$HOME/pickerapp-stage/$release_id/picker-h5.tar.gz"
local_url=http://127.0.0.1:8080
public_url=https://applet.alzg.cn

server_dir=$(pm2 jlist | python3 -c '
import json
import sys

apps = [app["pm2_env"] for app in json.load(sys.stdin) if app["name"] == "picker-status-server"]
if len(apps) != 1 or apps[0]["status"] != "online":
    sys.exit("Expected one online PickerApp PM2 process.")
print(apps[0]["pm_cwd"])
')
release_dir=$(dirname -- "$server_dir")
web_dir="$release_dir/web"
[[ "$release_dir" == "$project_dir"/releases/* && "$server_dir" == "$release_dir/server" &&
   -s "$web_dir/index.html" && ! -L "$web_dir" ]] ||
  fail 'Could not find the Web directory for the active PickerApp release.'

http_get() {
  curl -fsS --connect-timeout 5 --max-time 10 -H 'Accept: text/html' -H 'Cache-Control: no-cache' "$1"
}

matches_url() {
  local disk http
  disk=$(sha256sum < "$1") && http=$(http_get "$2" | sha256sum) && [[ "$disk" == "$http" ]]
}

# Confirm the running server reads the directory before touching it.
matches_url "$web_dir/index.html" "$local_url/" || fail 'The live Web root differs from the active release directory.'
http_get "$public_url/health" > /dev/null

exchange_web_dirs() {
  python3 - "$1" "$2" <<'PY'
import ctypes
import os
import sys

# Linux renameat2 exchanges two populated directories in a single operation.
rename = ctypes.CDLL(None, use_errno=True).renameat2
rename.argtypes = (ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint)
if rename(-100, os.fsencode(sys.argv[1]), -100, os.fsencode(sys.argv[2]), 2) != 0:
    error = ctypes.get_errno()
    raise OSError(error, os.strerror(error))
PY
}

previous_web="$release_dir/.web-previous-$release_id"
mkdir -- "$previous_web"
swapped=0
finish() {
  local result=$?
  trap - EXIT HUP INT TERM
  if (( result != 0 )); then
    if (( swapped )); then
      if ! exchange_web_dirs "$web_dir" "$previous_web"; then
        fail "Web rollback failed. Previous version: $previous_web"
      fi
      printf 'Previous Web release restored.\n' >&2
    fi
    rm -rf -- "$previous_web"
  fi
  exit "$result"
}
trap finish EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM

tar -xzf "$archive" -C "$previous_web"
chmod --reference="$web_dir" "$previous_web"
index="$previous_web/index.html"
test -s "$index" || fail 'Missing Web index.html.'
assets=$(grep -oE '(src|href)="(\./|/)?assets/[A-Za-z0-9._/-]+\.(m?js|css)"' "$index" |
  sed -E 's/^[^=]+="(\.\/|\/)?//; s/"$//' | sort -u)
grep -qE '\.m?js$' <<< "$assets" && grep -qE '\.css$' <<< "$assets" || fail 'Missing Web entry assets.'
while IFS= read -r asset; do
  test -s "$previous_web/$asset" || fail "Missing Web build asset: $asset"
done <<< "$assets"

exchange_web_dirs "$web_dir" "$previous_web"
swapped=1
matches_url "$web_dir/index.html" "$local_url/" || fail 'Local server did not serve the new Web index.'
matches_url "$web_dir/index.html" "$public_url/" || fail 'Public site did not serve the new Web index.'
while IFS= read -r asset; do
  matches_url "$web_dir/$asset" "$public_url/$asset" || fail "Public asset check failed: $asset"
done <<< "$assets"
printf 'Web release %s is active. Previous version: %s\n' "$release_id" "$previous_web"
