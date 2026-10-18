# Destillator

Temperatur-Monitoring und -Steuerung für den Raspberry Pi 2B – in C++20.

- 4× PT100 über MAX31865 (SPI) und 1× BMP280 (Temperatur + Luftdruck, I2C)
- 2× Relais, manuell oder über Schwellwert-Regeln (Hysterese, Verzögerung)
- Warnungen per [ntfy](https://ntfy.sh) aufs Handy, Alarme mit Quittierung
- Touch-Oberfläche auf dem 7"-Display (Chromium-Kiosk), dieselbe Oberfläche im Browser
- Fernzugriff ausschließlich über [Tailscale](https://tailscale.com) – der Pi ist nicht
  öffentlich erreichbar
- Verlauf mit Minutenaggregaten über ein Jahr
- Sicherheitsfunktionen: sicherer Relaiszustand bei Start/Stopp/Absturz/Sensorstörung,
  systemd-Watchdog
- Vollautomatische **Offline-Installation** mit Autostart

## Schnellstart (Installation auf dem Pi)

1. Bundle bauen (auf einem PC mit Docker und Internet):
   ```sh
   packaging/build-bundle.sh       # → packaging/out/destillator-bundle-<ver>.tar.gz
   ```
2. Auf den Pi kopieren und installieren (kein Internet nötig):
   ```sh
   tar xzf destillator-bundle-<ver>.tar.gz && cd destillator-bundle-<ver>
   sudo ./install.sh --ntfy-topic <geheimes-topic>
   sudo reboot
   ```
3. Fernzugriff einrichten: [docs/fernzugriff.md](docs/fernzugriff.md)

Details zur Verkabelung: [docs/verdrahtung.md](docs/verdrahtung.md)

## Dokumentation

| Dokument | Inhalt |
|---|---|
| [docs/verdrahtung.md](docs/verdrahtung.md) | Pin-Belegung, Sensor- und Relais-Anschluss |
| [docs/fernzugriff.md](docs/fernzugriff.md) | Tailscale, ntfy-Push, Zugangs-Tokens |
| [docs/api.md](docs/api.md) | REST-/WebSocket-API (Vertrag für die Android-App) |
| [docs/architektur.md](docs/architektur.md) | Aufbau, Threads, Erweiterung (z.B. PID/SSR) |
| [docs/entwicklung.md](docs/entwicklung.md) | Build, Tests, lokale Entwicklung |
| [docs/wlan.md](docs/wlan.md) | UGREEN AX900 (AIC8800) – Stand und Risiken |

## Aufbau

```
src/core      Domänenlogik (Sensoren, Relais, Regeln, Alarme) – ohne Hardware/Netz
src/hal       Treiber (MAX31865, BMP280, GPIO, SPI, I2C) und Mock-Geräte
src/storage   SQLite: Einstellungen, Regeln, Alarme, Tokens, Messwert-Historie
src/notify    ntfy-Push
src/api       HTTP/WebSocket-Server (Drogon)
src/app       Laufzeit, Sensor-Poller, Kommandozeile
web/          Oberfläche (Svelte 5, TypeScript)
packaging/    systemd, Kiosk, Debian-Paket, Offline-Bundle, install.sh
docker/       Entwicklungs- und Build-Umgebungen
```
