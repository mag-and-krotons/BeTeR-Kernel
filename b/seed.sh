#!/bin/sh
# Bootstrap B from a store with nothing but a shell and sha256sum: seed.sh STORE RELEASE-PREFIX OUT
set -e
store=$1; want=$2; out=$3
for m in "$store"/*.txt; do
  head -c 12 "$m" | grep -q "^B release 1" || continue
  name=$(sha256sum "$m" | cut -d' ' -f1)
  case "$name" in "$want"*) man=$m; break;; esac
done
[ -n "$man" ] || { echo "no release $want in $store"; exit 1; }
echo "release $name"
mkdir -p "$out"; n=0
grep '^file ' "$man" | while read -r _ hash id size path; do
  mkdir -p "$out/$(dirname "$path")"
  cp "$store/$id.txt" "$out/$path"
  [ "$(sha256sum "$out/$path" | cut -d' ' -f1)" = "$hash" ] || { echo "does not match the manifest: $path"; exit 1; }
done
echo "every file matches its manifest; build with: make -C $out"
