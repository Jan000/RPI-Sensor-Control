#!/usr/bin/env bash
# Entwicklungs-Helfer: Befehl auf dem Test-Pi ausführen bzw. Dateien kopieren.
# Zugangsdaten kommen aus .env.local (nicht eingecheckt).
#   tools/pi.sh run '<befehl>'
#   tools/pi.sh put <lokal> <remote>
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck disable=SC1091
set -a; source "$root/.env.local"; set +a

auth=(-batch -hostkey "$PI_HOSTKEY" -pw "$PI_PASSWORD")
case "${1:-}" in
  run) shift; exec plink -ssh "${auth[@]}" "$PI_USER@$PI_HOST" "$@" ;;
  put) shift; exec pscp -q "${auth[@]}" -r "$1" "$PI_USER@$PI_HOST:$2" ;;
  *) echo "Usage: $0 run '<cmd>' | put <local> <remote>" >&2; exit 2 ;;
esac
