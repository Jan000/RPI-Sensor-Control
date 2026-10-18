#!/usr/bin/env bash
# Baut das Offline-Installationspaket (auf einem Rechner MIT Internet und Docker):
#
#   packaging/build-bundle.sh
#
# Ergebnis: packaging/out/destillator-bundle-<version>.tar.gz
# Auf den Pi kopieren, entpacken und dort (ohne Internet) ausführen:
#   tar xzf destillator-bundle-<version>.tar.gz && sudo ./destillator-bundle-<version>/install.sh
#
# Der ARMv7-Build läuft emuliert (QEMU/binfmt, bei Docker Desktop bereits enthalten)
# und dauert beim ersten Mal entsprechend länger; danach greift der Docker-Cache.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
version="$(sed -nE 's/^ +VERSION ([0-9.]+)$/\1/p' "$root/CMakeLists.txt" | head -1)"
name="destillator-bundle-$version"
out="$root/packaging/out"
stage="$out/$name"

rm -rf "$stage" "$out/$name.tar.gz"
mkdir -p "$stage"

echo "==> Baue Paket und Offline-Repository (Version $version) …"
DOCKER_BUILDKIT=1 docker build \
  --file "$root/docker/bundle.Dockerfile" \
  --target bundle \
  --output "type=local,dest=$stage" \
  "$root"

cp "$root/packaging/bundle/install.sh" "$root/packaging/bundle/uninstall.sh" \
   "$root/packaging/bundle/README.txt" "$stage/"
chmod +x "$stage/install.sh" "$stage/uninstall.sh"
echo "$version" > "$stage/VERSION"

( cd "$stage" && find . -type f -print0 | sort -z | xargs -0 sha256sum > "$out/SHA256SUMS.tmp" )
mv "$out/SHA256SUMS.tmp" "$stage/SHA256SUMS"
tar -C "$out" -czf "$out/$name.tar.gz" "$name"

echo "==> Fertig: $out/$name.tar.gz ($(du -h "$out/$name.tar.gz" | cut -f1))"
