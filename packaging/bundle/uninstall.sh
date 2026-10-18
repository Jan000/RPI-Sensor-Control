#!/usr/bin/env bash
# Destillator entfernen.
#
#   sudo ./uninstall.sh [--purge] [--remove-tailscale]
#
#   --purge             auch Konfiguration, Datenbank (Messwerte, Regeln) und Tokens löschen
#   --remove-tailscale  Tailscale ebenfalls deinstallieren
set -euo pipefail

purge=0 remove_ts=0
for arg in "$@"; do
  case "$arg" in
    --purge) purge=1 ;;
    --remove-tailscale) remove_ts=1 ;;
    *) echo "Unbekannte Option: $arg" >&2; exit 2 ;;
  esac
done
[[ $EUID -eq 0 ]] || { echo "Bitte mit sudo ausführen" >&2; exit 1; }

BOOT_CONFIG=/boot/firmware/config.txt

systemctl disable --now destillator 2>/dev/null || true
rm -f /etc/xdg/autostart/destillator-kiosk.desktop /etc/modules-load.d/destillator.conf
if [[ $purge -eq 1 ]]; then
  apt-get purge -y destillator
  rm -f /root/destillator-admin-token
else
  apt-get remove -y destillator
fi
# Eigenen Block aus der Boot-Konfiguration entfernen
sed -i '/^# >>> destillator >>>$/,/^# <<< destillator <<<$/d' "$BOOT_CONFIG"
if [[ $remove_ts -eq 1 ]]; then
  tailscale logout 2>/dev/null || true
  apt-get purge -y tailscale
fi
echo "Destillator entfernt. Neustart empfohlen (SPI/I2C-Einstellungen)."
