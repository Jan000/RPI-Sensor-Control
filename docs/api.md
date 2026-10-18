# REST- und WebSocket-API (v1)

Basis: `http://127.0.0.1:8080/api/v1` (lokal) bzw. `https://destillator.<tailnet>.ts.net/api/v1`.
Alle Antworten sind JSON, Zeitstempel sind Unix-Millisekunden. Diese API ist auch der
Vertrag für die spätere Android-App.

## Authentifizierung

Außer `GET /health` verlangen alle Endpunkte ein Zugangs-Token:

```
Authorization: Bearer <token>
```

Beim WebSocket (Browser können keine Header setzen) als Query-Parameter `?token=<token>`.
Tokens erzeugt man in der Oberfläche (System → Zugangs-Tokens) oder auf dem Pi:
`sudo -u destillator destillator token create Handy`.

Fehler: `{"error": "<Text>"}` mit 400 (ungültige Eingabe), 401, 404, 500, 503 (Hardware).

## Endpunkte

| Methode | Pfad | Beschreibung |
|---|---|---|
| GET | `/health` | `{"status":"ok","version":"…"}` – ohne Token |
| GET | `/system` | Version, Hostname, Laufzeit, CPU-Temperatur, HAL-Backend |
| GET | `/state` | Snapshot: `channels`, `relays`, `rules`, `alarms` (aktive) |
| GET | `/channels` | Messkanäle |
| PATCH | `/channels/{id}` | `{"name": "…"}` umbenennen |
| GET | `/channels/{id}/history?from=&to=&points=` | Zeitreihe `[[ts, avg, min, max], …]` |
| GET | `/relays` | Relais |
| PUT | `/relays/{id}/state` | `{"on": true}` – schaltet in den Handbetrieb |
| PUT | `/relays/{id}/mode` | `{"mode": "auto" \| "manual"}` |
| PATCH | `/relays/{id}` | `{"name": "…"}` |
| GET / POST | `/rules` | Regeln auflisten / anlegen (201) |
| GET / PUT / DELETE | `/rules/{id}` | Regel lesen / ersetzen / löschen |
| GET | `/alarms` | letzte 100 Alarme; `?active=1` nur aktive |
| POST | `/alarms/{id}/ack` | Alarm quittieren |
| POST | `/notifications/test` | Testnachricht über ntfy (202) |
| GET | `/status` | Uhrzeit-Quelle und Netzwerkstatus (zwischengespeichert, alle 10 s aktualisiert) |
| GET | `/network/wifi?rescan=1` | sichtbare WLANs; `rescan=1` sucht neu (einige Sekunden) |
| POST | `/network/wifi/connect` | `{"ssid", "password"}` – verbindet und speichert das Profil |
| POST | `/network/wifi/forget` | `{"ssid"}` – gespeichertes Profil löschen |
| GET | `/network/ap` | Hotspot: `enabled`, `active`, `ssid`, `password`, `address` |
| POST | `/network/ap` | `{"active": true\|false}` – Hotspot von Hand starten/beenden |
| GET / POST | `/tokens` | Tokens auflisten / erzeugen (`{"name"}`, Antwort enthält einmalig `token`) |
| DELETE | `/tokens/{id}` | Token widerrufen |

## Objekte

**Kanal**
```json
{"id": "pt100_1.temperature", "sensor_id": "pt100_1", "name": "Kolonne",
 "quantity": "temperature", "unit": "°C", "status": "ok|fault|unknown",
 "value": 78.4, "updated_at": 1792343400000, "error": null}
```

**Relais**
```json
{"id": "relay_1", "name": "Kühlwasser", "on": true, "mode": "auto|manual",
 "last_source": "startup|user|rule|control|safety", "changed_at": 1792343400000}
```

**Regel**
```json
{"id": "r0a1b2c3d4e5f", "name": "Kühlung", "enabled": true,
 "channel_id": "pt100_1.temperature", "comparison": "above|below",
 "threshold": 78.0, "hysteresis": 1.0, "delay_s": 10,
 "relay_actions": [{"relay_id": "relay_1", "on": true, "revert_on_clear": true}],
 "notify": {"severity": "info|warning|critical", "notify_on_clear": true},
 "state": "disabled|inactive|pending|active|fault"}
```
Semantik: Die Regel wird aktiv, wenn die Bedingung `delay_s` Sekunden ununterbrochen
erfüllt ist, und hebt sich erst auf, wenn der Wert die Schwelle um `hysteresis`
zurück kreuzt. `notify: null` = keine Warnung. Mindestens eine Aktion ist Pflicht.

**Status**
```json
{"time": {"synchronized": false, "source": "ntp|rtc|local", "rtc_present": false},
 "network": {"wifi": {"available": true, "connected": true, "ssid": "Werkstatt",
                      "signal": 64, "ip": "192.168.178.42"},
             "ethernet": {"connected": true, "ip": "192.168.137.10"}}}
```
`source`: `ntp` = per Internet abgeglichen, `rtc` = Echtzeituhr ohne Abgleich,
`local` = weder noch (Pi 2B ohne RTC und ohne Internet – Zeit unzuverlässig).

**WLAN-Netz**
```json
{"ssid": "Werkstatt", "signal": 64, "secured": true, "supported": true,
 "active": false, "known": false}
```
Fehler beim Verbinden: 422 mit Meldung (z.B. falsches Passwort), 503 ohne WLAN-Adapter.
Läuft der Hotspot, antwortet `connect` sofort mit **202** `{"pending": true, "ssid": …}`
(der Hotspot wird für den Versuch abgeschaltet); das Ergebnis steht danach in
`/status` → `last_connect` (`{"ssid", "ok", "message", "at"}`).

**Einrichtungs-Hotspot:** Auf `http://10.42.0.1` (Port 80, nur aus dem Hotspot) sind ohne
Token erreichbar: `GET /health`, `GET /status`, `GET /network/wifi`,
`POST /network/wifi/connect`. Andere Hostnamen werden auf `/#/setup` umgeleitet.
Unterstützt werden offene Netze, WPA/WPA2-PSK und WPA3-SAE (kein WEP, kein Enterprise).

**Alarm**
```json
{"id": 12, "key": "rule:r0a1…|fault:pt100_1.temperature", "message": "…",
 "severity": "warning", "active": true, "raised_at": 0, "cleared_at": null, "acked_at": null}
```

## WebSocket `/ws`

Nach dem Verbinden kommt zuerst `{"type": "snapshot", "data": <wie GET /state>}`,
danach Live-Ereignisse:

```json
{"type": "channel",    "data": <Kanal>}
{"type": "relay",      "data": <Relais>}
{"type": "alarm",      "data": <Alarm>}
{"type": "rule_state", "data": {"id": "…", "state": "active|…|deleted"}}
```
Der Stream ist nur lesend; Befehle laufen über REST.
