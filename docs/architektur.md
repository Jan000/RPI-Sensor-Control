# Architektur

```
 Sensoren (MAX31865×4 SPI, BMP280 I2C)          Relais (GPIO)       [später SSR/PWM]
        │  hal/  – Treiber gegen Bus-Interfaces, Mock-Geräte, Treiber-Registry
        ▼
 SensorPoller (Thread) ──post──► Core-Executor (Thread, gesamter Domänenzustand)
                                  ├─ SensorService   Kanalzustände, Störungserkennung
                                  ├─ RelayService    Automatik/Hand, sicherer Zustand
                                  ├─ RuleEngine      Schwellen, Hysterese, Verzögerung
                                  ├─ AlarmManager    Alarme, Quittierung, Push (Abkühlzeit)
                                  └─ EventBus ───────► WebSocket-Clients, Historie
        storage/  SQLite (WAL): Einstellungen, Regeln, Alarme, Tokens, Historie
        notify/   ntfy (libcurl, eigener Thread mit Backoff)
        api/      Drogon: REST /api/v1, WebSocket /api/v1/ws, Web-UI (statisch)
```

## Leitlinien

- **Ein Thread besitzt den Zustand.** Alle Domänenobjekte (`core/`) werden nur auf dem
  Core-Executor verändert. HTTP-Handler und der Sensor-Poller übergeben Arbeit per
  `post`. Dadurch braucht die Domänenlogik keine Locks und ist deterministisch testbar
  (`ManualExecutor` mit virtueller Zeit).
- **Ports statt Abhängigkeiten.** `core/` kennt nur Schnittstellen (`SettingsStore`,
  `RuleStore`, `AlarmLog`, `Notifier`, `hal::BinaryOutput`). SQLite, libcurl und
  Hardware stecken in eigenen Bibliotheken.
- **Sicherheit vor Funktion.** Relais starten im sicheren Zustand; Sensorstörung → Relais
  der betroffenen Regeln in den sicheren Zustand (nur im Automatikbetrieb); Beenden und
  Absturz → `ExecStopPost=destillator safe-state`; systemd-Watchdog überwacht Core-Thread
  und Poller.
- **SD-Karte schonen.** Messwerte werden gepuffert und alle 10 s gebündelt geschrieben;
  Rohdaten werden abgetastet (Standard 5 s) und nach 7 Tagen gelöscht, Minutenaggregate
  bleiben ein Jahr.

## Erweiterung

### Neuer Sensortyp

1. Treiber in `src/hal/` als `SensorDevice` implementieren (gegen `SpiDevice`/`I2cBus`,
   damit er ohne Hardware testbar ist).
2. In `sensorDrivers()` (`src/hal/hardware.cpp`) mit Messgrößen und Fabrikfunktion
   eintragen.
3. In der Konfiguration verwenden: `driver = "<name>"`.

### SSR mit PID-Regelung (vorbereitet)

- `SwitchSource::Control` ist für Regelkreise vorgesehen; Relais im Automatikmodus
  akzeptieren Schaltbefehle von Regeln *und* Regelkreisen.
- Geplant: `core/pid_controller` (Sollwert, Kp/Ki/Kd, Anti-Windup) als Abonnent des
  EventBus, Ausgang über zeitproportionale Ansteuerung eines `BinaryOutput`
  (SSR an GPIO18) oder über Hardware-PWM als neues `PwmOutput`-Interface.
  API: `/api/v1/controllers`, UI: eigene Kachel mit Soll-/Istwert.

## Threads

| Thread | Aufgabe |
|---|---|
| main | Drogon-Event-Loop (beendet bei SIGTERM) |
| Drogon-I/O (2) | HTTP/WebSocket |
| core | Domänenzustand, Watchdog-Ping |
| io | Historie schreiben/abfragen, Bereinigung |
| poller | blockierende Sensor-Zugriffe |
| ntfy | Versand von Push-Nachrichten |
