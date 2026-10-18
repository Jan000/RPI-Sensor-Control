#!/bin/sh
# Startet die Destillator-Oberfläche im Vollbild auf dem Display (labwc/Wayland).
# Aufruf über /etc/xdg/autostart/destillator-kiosk.desktop beim Anmelden.
set -u

TOKEN_FILE=/etc/destillator/kiosk.token
URL=http://127.0.0.1:8080

[ -r "$TOKEN_FILE" ] || { echo "Kiosk-Token fehlt ($TOKEN_FILE)" >&2; exit 0; }
TOKEN=$(cat "$TOKEN_FILE")

# Auf den Dienst warten (Start nach dem Booten dauert auf dem Pi 2 etwas)
i=0
until curl -sf "$URL/api/v1/health" >/dev/null 2>&1; do
  i=$((i + 1))
  [ "$i" -gt 120 ] && break
  sleep 1
done

# Browser bei Absturz neu starten. Speichersparende Optionen für 1 GB RAM.
while true; do
  chromium \
    --kiosk --app="$URL/#token=$TOKEN&theme=dark&kiosk=1" \
    --ozone-platform=wayland --lang=de \
    --noerrdialogs --disable-infobars --no-first-run \
    --disable-session-crashed-bubble --disable-features=Translate,MediaRouter \
    --password-store=basic --disk-cache-size=10485760 \
    --renderer-process-limit=1 --process-per-site \
    --check-for-update-interval=31536000 \
    --user-data-dir="$HOME/.cache/destillator-kiosk"
  sleep 3
done
