# Destillator

Temperatur-Monitoring und -Steuerung für den Raspberry Pi 2B:

- 4× PT100 über MAX31865 (SPI), 1× BMP280 (I2C, Temperatur + Luftdruck)
- 2× Relais, schaltbar manuell oder über Schwellwert-Regeln
- Warnungen per [ntfy](https://ntfy.sh) aufs Handy
- Touch-Oberfläche auf dem 7"-Display (Chromium-Kiosk), dieselbe Oberfläche im Browser
- Fernzugriff ausschließlich über [Tailscale](https://tailscale.com) – der Pi ist nicht öffentlich erreichbar
- Erweiterbar über eine Treiber-Registry und Regelkreis-Schnittstelle (z.B. SSR + PID)

Details: [docs/](docs/)
