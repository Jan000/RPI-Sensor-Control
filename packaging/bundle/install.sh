#!/usr/bin/env bash
# Destillator – vollautomatische Offline-Installation für Raspberry Pi OS (trixie, 32 Bit).
#
#   sudo ./install.sh [Optionen]
#
# Optionen:
#   --ntfy-topic TOPIC       Push-Benachrichtigungen über ntfy aktivieren
#   --ntfy-server URL        ntfy-Server (Standard: https://ntfy.sh)
#   --ntfy-token TOKEN       Zugangs-Token für geschützte ntfy-Topics
#   --tailscale-authkey KEY  Pi direkt ins Tailnet aufnehmen (braucht Internet)
#   --kiosk-user USER        Benutzer mit Display-Anmeldung (Standard: Autologin-Benutzer)
#   --no-kiosk               Keine Vollbild-Oberfläche auf dem Display
#   --mock                   Simulierte Hardware (Test ohne angeschlossene Sensoren)
#   --no-wifi-driver         WLAN-Treiber für den UGREEN AX900 (AIC8800D80) nicht installieren
#   --reboot                 Nach der Installation automatisch neu starten
#
# Das Skript ist idempotent: erneutes Ausführen (z.B. mit neuem Bundle) aktualisiert die
# Installation, bestehende Konfiguration, Datenbank und Tokens bleiben erhalten.
set -euo pipefail

BUNDLE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LOG=/var/log/destillator-install.log
BOOT_CONFIG=/boot/firmware/config.txt
CONF_DIR=/etc/destillator
STATE_DIR=/var/lib/destillator

ntfy_topic="" ntfy_server="" ntfy_token="" ts_authkey="" kiosk_user="" kiosk=1 mock=0 wifi_driver=1
reboot_after=0 reboot_needed=0

usage() { sed -n '2,19p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }
while [[ $# -gt 0 ]]; do
  case "$1" in
    --ntfy-topic) ntfy_topic=${2:?}; shift 2 ;;
    --ntfy-server) ntfy_server=${2:?}; shift 2 ;;
    --ntfy-token) ntfy_token=${2:?}; shift 2 ;;
    --tailscale-authkey) ts_authkey=${2:?}; shift 2 ;;
    --kiosk-user) kiosk_user=${2:?}; shift 2 ;;
    --no-kiosk) kiosk=0; shift ;;
    --no-wifi-driver) wifi_driver=0; shift ;;
    --mock) mock=1; shift ;;
    --reboot) reboot_after=1; shift ;;
    -h|--help) usage ;;
    *) echo "Unbekannte Option: $1" >&2; usage 2 ;;
  esac
done

step() { printf '\n\033[1;33m==> %s\033[0m\n' "$*"; }
info() { printf '    %s\n' "$*"; }
die() { printf '\033[1;31mFEHLER: %s\033[0m\n' "$*" >&2; exit 1; }

[[ $EUID -eq 0 ]] || die "Bitte mit sudo ausführen: sudo $0"
exec > >(tee -a "$LOG") 2>&1
echo "--- Installation $(date -Is) ---"

# --- 1. Voraussetzungen -----------------------------------------------------------
step "Prüfe System und Bundle"
# shellcheck disable=SC1091
. /etc/os-release
[[ "$(dpkg --print-architecture)" == "armhf" ]] || die "Nur für Raspberry Pi OS 32 Bit (armhf)"
[[ "${VERSION_CODENAME:-}" == "trixie" ]] \
  || info "WARNUNG: gebaut für trixie, gefunden: ${VERSION_CODENAME:-unbekannt}"
( cd "$BUNDLE" && sha256sum --quiet -c SHA256SUMS ) || die "Prüfsummen stimmen nicht – Bundle beschädigt"
info "Version $(cat "$BUNDLE/VERSION"), Prüfsummen OK"

if [[ -z "$kiosk_user" ]]; then
  kiosk_user=$(sed -nE 's/^autologin-user=(.+)$/\1/p' /etc/lightdm/lightdm.conf 2>/dev/null | head -1)
  kiosk_user=${kiosk_user:-$(getent passwd 1000 | cut -d: -f1)}
fi

# --- 2. Pakete aus dem lokalen Repository -----------------------------------------
step "Installiere Pakete (offline)"
apt_tmp=$(mktemp -d)
trap 'rm -rf "$apt_tmp"' EXIT
mkdir -p "$apt_tmp/lists/partial"
echo "deb [trusted=yes] file:$BUNDLE/repo ./" > "$apt_tmp/sources.list"
apt_opts=(
  -o Dir::Etc::sourcelist="$apt_tmp/sources.list"
  -o Dir::Etc::sourceparts=-
  -o Dir::State::Lists="$apt_tmp/lists"
  -o APT::Get::List-Cleanup=0
  -o Acquire::Languages=none
  -o APT::Sandbox::User=root
)
apt-get "${apt_opts[@]}" update -qq
DEBIAN_FRONTEND=noninteractive apt-get "${apt_opts[@]}" install -y --no-install-recommends \
  destillator tailscale
if [[ $wifi_driver -eq 1 ]]; then
  step "WLAN-Treiber (UGREEN AX900 / AIC8800D80) – Übersetzen dauert einige Minuten"
  if [[ ! -e "/lib/modules/$(uname -r)/build" ]]; then
    info "WARNUNG: Kernel-Header für $(uname -r) fehlen – Treiber wird nicht gebaut"
  fi
  DEBIAN_FRONTEND=noninteractive apt-get "${apt_opts[@]}" install -y --no-install-recommends \
    destillator-wifi-aic8800
  if dkms status aic8800 2>/dev/null | grep -q "$(uname -r).*installed"; then
    info "Treiber installiert"
  else
    info "WARNUNG: Treiber nicht gebaut – siehe /var/lib/dkms/aic8800/*/build/make.log"
  fi
fi
info "$(dpkg-query -W -f='${Package} ${Version}' destillator)"

# --- 3. Konfiguration -------------------------------------------------------------
step "Konfiguration"
cfg=$CONF_DIR/config.toml
set_in_section() {  # set_in_section <abschnitt> <schlüssel> <wert>
  sed -i -E "/^\[$1\]/,/^\[/ s|^$2 = .*|$2 = $3|" "$cfg"
}
if [[ -n "$ntfy_topic" ]]; then
  set_in_section 'notify\.ntfy' enabled true
  set_in_section 'notify\.ntfy' topic "\"$ntfy_topic\""
  info "ntfy aktiviert (Topic: $ntfy_topic)"
fi
[[ -n "$ntfy_server" ]] && set_in_section 'notify\.ntfy' server "\"$ntfy_server\""
if [[ $mock -eq 1 ]]; then
  set_in_section hal backend '"mock"'
  info "Simulierte Hardware aktiviert"
fi

secrets=$CONF_DIR/secrets.env
if [[ ! -e "$secrets" ]]; then
  echo "# Geheimnisse für den Destillator-Dienst" > "$secrets"
fi
if ! grep -q '^DESTILLATOR_AP_PASSWORD=' "$secrets"; then
  # Hotspot-Passwort: 10 Zeichen ohne leicht verwechselbare Zeichen (0/o, 1/l)
  # (endliche Eingabe – ein Abbruch per SIGPIPE würde mit pipefail das Skript beenden)
  ap_password=$(head -c 512 /dev/urandom | LC_ALL=C tr -dc 'abcdefghijkmnpqrstuvwxyz23456789' |
    cut -c1-10)
  echo "DESTILLATOR_AP_PASSWORD=$ap_password" >> "$secrets"
fi
if [[ -n "$ntfy_token" ]]; then
  sed -i '/^DESTILLATOR_NTFY_TOKEN=/d' "$secrets"
  echo "DESTILLATOR_NTFY_TOKEN=$ntfy_token" >> "$secrets"
fi
chown root:destillator "$secrets"
chmod 0640 "$secrets"

/usr/bin/destillator -c "$cfg" check-config

# --- 4. Schnittstellen (SPI, I2C) -------------------------------------------------
step "Aktiviere SPI und I2C"
block_begin="# >>> destillator >>>"
block=$(cat <<EOF
$block_begin
# Verwaltet von destillator/install.sh – SPI0 ohne Kernel-Chip-Select
# (CS der MAX31865 per GPIO), I2C1 für den BMP280
[all]
dtparam=spi=on
dtoverlay=spi0-0cs
dtparam=i2c_arm=on
# <<< destillator <<<
EOF
)
if ! grep -qF "$block_begin" "$BOOT_CONFIG"; then
  cp "$BOOT_CONFIG" "$BOOT_CONFIG.destillator.bak"
  printf '\n%s\n' "$block" >> "$BOOT_CONFIG"
  reboot_needed=1
  info "$BOOT_CONFIG ergänzt (Sicherung: $BOOT_CONFIG.destillator.bak)"
else
  info "bereits eingerichtet"
fi
echo "i2c-dev" > /etc/modules-load.d/destillator.conf
modprobe i2c-dev 2>/dev/null || true
[[ -e /dev/spidev0.0 ]] || reboot_needed=1

# --- 5. Zugangs-Tokens ------------------------------------------------------------
step "Zugangs-Tokens"
install -d -o destillator -g destillator -m 0750 "$STATE_DIR"
as_service() { runuser -u destillator -- /usr/bin/destillator -c "$cfg" "$@"; }
admin_token=""
if ! as_service token list | grep -q " Installation$"; then
  admin_token=$(as_service token create Installation | tail -1)
  umask 077
  echo "$admin_token" > /root/destillator-admin-token
  umask 022
fi
if [[ $kiosk -eq 1 && ! -s $CONF_DIR/kiosk.token ]]; then
  as_service token create Display | tail -1 > "$CONF_DIR/kiosk.token"
fi
if [[ -e $CONF_DIR/kiosk.token ]]; then
  chown "root:${kiosk_user:-root}" "$CONF_DIR/kiosk.token"
  chmod 0640 "$CONF_DIR/kiosk.token"
fi

# --- 6. Dienst --------------------------------------------------------------------
step "Starte Dienst"
systemctl daemon-reload
systemctl enable destillator >/dev/null
systemctl restart destillator
for _ in $(seq 30); do
  curl -sf http://127.0.0.1:8080/api/v1/health >/dev/null && break
  sleep 1
done
if curl -sf http://127.0.0.1:8080/api/v1/health >/dev/null; then
  info "Dienst läuft"
else
  info "WARNUNG: Dienst antwortet nicht – siehe: journalctl -u destillator"
fi

# --- 7. Display (Kiosk) -----------------------------------------------------------
if [[ $kiosk -eq 1 ]]; then
  step "Richte Vollbild-Oberfläche für Benutzer '$kiosk_user' ein"
  install -m 0644 /usr/share/destillator/destillator-kiosk.desktop /etc/xdg/autostart/
  if command -v raspi-config >/dev/null; then
    raspi-config nonint do_blanking 1 && info "Bildschirmabschaltung deaktiviert"
  fi
else
  rm -f /etc/xdg/autostart/destillator-kiosk.desktop
fi

# --- 8. Tailscale -----------------------------------------------------------------
step "Tailscale (Fernzugriff)"
systemctl enable --now tailscaled >/dev/null
if [[ -n "$ts_authkey" ]]; then
  if tailscale up --auth-key="$ts_authkey" --hostname=destillator --timeout=60s; then
    tailscale serve --bg 8080 >/dev/null && info "HTTPS im Tailnet: https://$(tailscale status --json | sed -nE 's/.*"DNSName": "([^"]+)\.".*/\1/p' | head -1)/"
  else
    info "WARNUNG: Anmeldung fehlgeschlagen (Internet?). Später: sudo tailscale up"
  fi
elif tailscale status >/dev/null 2>&1; then
  info "Bereits im Tailnet angemeldet"
else
  info "Noch nicht angemeldet. Sobald Internet verfügbar ist:"
  info "  sudo tailscale up --hostname=destillator"
  info "  sudo tailscale serve --bg 8080"
fi

# --- Abschluss --------------------------------------------------------------------
step "Installation abgeschlossen"
if [[ -n "$admin_token" ]]; then
  info "Zugangs-Token für Handy/Browser (auch in /root/destillator-admin-token):"
  info ""
  info "    $admin_token"
  info ""
fi
ap_line=$(grep '^DESTILLATOR_AP_PASSWORD=' "$secrets" | cut -d= -f2)
info "Einrichtungs-Hotspot (ohne WLAN nach 60 s): Passwort $ap_line – wird am Display angezeigt"
info "Weitere Tokens: sudo -u destillator destillator token create Handy"
info "Hardware testen: sudo -u destillator destillator diag sensors"
info "Protokoll: journalctl -u destillator -f"
if [[ $reboot_needed -eq 1 ]]; then
  if [[ $reboot_after -eq 1 ]]; then
    info "Starte neu …"
    systemctl reboot
  else
    info "NEUSTART ERFORDERLICH (SPI/I2C): sudo reboot"
  fi
fi
