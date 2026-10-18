#!/usr/bin/env bash
# Rauchtest der laufenden Anwendung mit simulierter Hardware (in der Dev-Umgebung):
#   tools/dev.sh tools/smoke-test.sh
set -euo pipefail

bin=${BIN:-build/dev/src/destillator}
cfg=${CFG:-config/dev.toml}
base=http://127.0.0.1:8080/api/v1
rm -rf build/dev-data
export DESTILLATOR_AP_PASSWORD=hotspot123

fail() { echo "FEHLER: $*" >&2; exit 1; }
expect() {  # expect <beschreibung> <erwarteter-status> <curl-args...>
  local what=$1 want=$2; shift 2
  local got
  # || true: beim WebSocket-Upgrade endet curl per --max-time (Exit 28)
  got=$(curl -s -o /tmp/body -w '%{http_code}' "$@" || true)
  [[ $got == "$want" ]] || { cat /tmp/body; fail "$what: HTTP $got statt $want"; }
  echo "ok  $what"
}

"$bin" -c "$cfg" check-config
token=$("$bin" -c "$cfg" token create smoke | tail -1)
auth=(-H "Authorization: Bearer $token")

"$bin" -c "$cfg" run >/tmp/destillator.log 2>&1 &
pid=$!
trap 'kill $pid 2>/dev/null || true' EXIT
for _ in $(seq 50); do curl -sf "$base/health" >/dev/null && break; sleep 0.2; done

expect "health ohne Token" 200 "$base/health"
expect "state ohne Token abgelehnt" 401 "$base/state"
expect "state mit falschem Token abgelehnt" 401 -H "Authorization: Bearer falsch" "$base/state"
ws_headers=(-H "Connection: Upgrade" -H "Upgrade: websocket" -H "Sec-WebSocket-Version: 13"
            -H "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==" --max-time 2)
expect "WebSocket ohne Token abgelehnt" 401 "${ws_headers[@]}" "$base/ws"
expect "WebSocket mit Token" 101 "${ws_headers[@]}" "$base/ws?token=$token"
sleep 2
expect "Kanäle" 200 "${auth[@]}" "$base/channels"
grep -q '"status":"ok"' /tmp/body || fail "Kanäle liefern keine Messwerte"

expect "Regel anlegen" 201 "${auth[@]}" -X POST "$base/rules" -d '{
  "name": "Smoke", "channel_id": "pt100_1.temperature", "comparison": "above",
  "threshold": 0, "relay_actions": [{"relay_id": "relay_1", "on": true}],
  "notify": {"severity": "warning"}}'
rule_id=$(sed -E 's/.*"id":"([^"]+)".*/\1/' /tmp/body)
expect "ungültige Regel" 400 "${auth[@]}" -X POST "$base/rules" -d '{"name": "x"}'
sleep 2
expect "Relais" 200 "${auth[@]}" "$base/relays"
grep -q '"id":"relay_1","last_source":"rule","mode":"auto","name":"Relais 1","on":true' /tmp/body \
  || grep -q '"on":true' /tmp/body || fail "Regel hat relay_1 nicht eingeschaltet"
expect "aktive Alarme" 200 "${auth[@]}" "$base/alarms?active=1"
grep -q "rule:$rule_id" /tmp/body || fail "Regel-Alarm fehlt"

expect "Relais manuell schalten" 200 "${auth[@]}" -X PUT "$base/relays/relay_2/state" -d '{"on": true}'
grep -q '"mode":"manual"' /tmp/body || fail "Handmodus nicht gesetzt"
expect "Relais zurück auf Automatik" 200 "${auth[@]}" -X PUT "$base/relays/relay_2/mode" -d '{"mode": "auto"}'
expect "unbekanntes Relais" 404 "${auth[@]}" -X PUT "$base/relays/nope/state" -d '{"on": true}'
expect "Kanal umbenennen" 200 "${auth[@]}" -X PATCH "$base/channels/pt100_1.temperature" -d '{"name": "Kolonne"}'
expect "Regel löschen" 200 "${auth[@]}" -X DELETE "$base/rules/$rule_id"
expect "Systeminfo" 200 "${auth[@]}" "$base/system"
expect "Status (Zeit, Netzwerk)" 200 "${auth[@]}" "$base/status"
grep -q '"time":{"rtc_present"' /tmp/body || fail "Zeitstatus fehlt"
expect "WLAN-Liste" 200 "${auth[@]}" "$base/network/wifi"
grep -q '"ssid":"Werkstatt"' /tmp/body || fail "simulierte Netze fehlen"
expect "WLAN falsches Passwort" 422 "${auth[@]}" -X POST "$base/network/wifi/connect" \
  -d '{"ssid": "Werkstatt", "password": "falsch123"}'
expect "WLAN verbinden" 200 "${auth[@]}" -X POST "$base/network/wifi/connect" \
  -d '{"ssid": "Werkstatt", "password": "geheim123"}'
grep -q '"connected":true,"ip":"192.168.178.42"' /tmp/body || fail "WLAN nicht verbunden"
expect "WLAN vergessen" 200 "${auth[@]}" -X POST "$base/network/wifi/forget" -d '{"ssid": "Werkstatt"}'
expect "WLAN ohne SSID" 400 "${auth[@]}" -X POST "$base/network/wifi/connect" -d '{"password": "x"}'
expect "Token-Liste" 200 "${auth[@]}" "$base/tokens"

sleep 11  # ein Flush-Intervall abwarten
expect "Historie" 200 "${auth[@]}" "$base/channels/pt100_1.temperature/history?points=50"
grep -q '"points":\[\[' /tmp/body || fail "Historie ist leer"

# --- Einrichtungs-Hotspot (simuliert) ----------------------------------------------
setup=http://10.42.0.1:8081
ip addr add 10.42.0.1/32 dev lo || fail "Adresse 10.42.0.1 nicht anlegbar (iproute2, NET_ADMIN)"
expect "Hotspot-Daten" 200 "${auth[@]}" "$base/network/ap"
grep -q '"password":"hotspot123"' /tmp/body || fail "Hotspot-Passwort fehlt"
expect "Hotspot starten" 200 "${auth[@]}" -X POST "$base/network/ap" -d '{"active": true}'
grep -q '"ap_active":true' /tmp/body || fail "Hotspot nicht aktiv"
expect "Einrichtungsport nicht über Loopback" 403 http://127.0.0.1:8081/
expect "Captive Portal leitet um" 302 -H "Host: connectivitycheck.gstatic.com" "$setup/generate_204"
expect "Einrichtungsseite" 200 "$setup/"
expect "WLAN-Liste ohne Token im Hotspot" 200 "$setup/api/v1/network/wifi"
grep -q '"ssid":"Werkstatt"' /tmp/body || fail "zwischengespeicherte Netze fehlen"
expect "übrige API im Hotspot braucht Token" 401 "$setup/api/v1/channels"
expect "Verbinden aus dem Hotspot" 202 -X POST "$setup/api/v1/network/wifi/connect"   -d '{"ssid": "Werkstatt", "password": "geheim123"}'
for _ in $(seq 30); do
  curl -s "${auth[@]}" "$base/status" | grep -q '"connected":true,"ip":"192.168.178.42"' && break
  sleep 0.5
done
expect "Status nach Einrichtung" 200 "${auth[@]}" "$base/status"
grep -q '"ap_active":false' /tmp/body || fail "Hotspot läuft noch"
grep -q '"ok":true' /tmp/body || fail "Verbindungsergebnis fehlt"

kill -TERM $pid
wait $pid || fail "Dienst endete mit Fehlercode"
trap - EXIT
grep -q "Fahre herunter" /tmp/destillator.log || fail "kein geordnetes Herunterfahren"
echo "Rauchtest erfolgreich."
