#!/usr/bin/env bash
# Führt einen Befehl in der Docker-Entwicklungsumgebung (debian:trixie amd64) aus.
#   tools/dev.sh cmake --preset dev && tools/dev.sh cmake --build --preset dev
#   tools/dev.sh ctest --preset dev
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
image=destillator-dev

if ! docker image inspect "$image" >/dev/null 2>&1; then
  docker build -f "$root/docker/dev.Dockerfile" -t "$image" "$root"
fi

# Unter Git-Bash (Windows) den Pfad in Windows-Form übergeben.
src="$root"
if command -v cygpath >/dev/null 2>&1; then src="$(cygpath -w "$root")"; fi

# NET_ADMIN: Rauchtest legt die Hotspot-Adresse 10.42.0.1 auf das Loopback-Interface.
MSYS_NO_PATHCONV=1 exec docker run --rm -i --cap-add NET_ADMIN -v "$src:/src" -w /src \
  -v destillator-build-cache:/src/build "$image" "$@"
