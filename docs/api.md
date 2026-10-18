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
