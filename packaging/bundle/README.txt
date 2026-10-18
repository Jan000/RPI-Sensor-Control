Destillator – Offline-Installationspaket
=======================================

Voraussetzung: Raspberry Pi OS (trixie) 32 Bit mit Desktop, Benutzer mit sudo.
Internet ist für die Installation NICHT nötig.

1. Bundle auf den Pi kopieren (USB-Stick oder scp) und entpacken:
     tar xzf destillator-bundle-<version>.tar.gz
     cd destillator-bundle-<version>

2. Installieren (Beispiel mit Push-Benachrichtigungen):
     sudo ./install.sh --ntfy-topic mein-geheimes-topic-123

   Alle Optionen: sudo ./install.sh --help

3. Neustart (beim ersten Mal nötig, um SPI und I2C zu aktivieren):
     sudo reboot

   Danach startet der Dienst automatisch und die Oberfläche erscheint im
   Vollbild auf dem Display.

4. Fernzugriff (einmalig, braucht Internet):
     sudo tailscale up --hostname=destillator
     sudo tailscale serve --bg 8080
   Am Handy die Tailscale-App installieren und mit demselben Konto anmelden,
   dann https://destillator.<tailnet>.ts.net/ öffnen und das bei der
   Installation angezeigte Token eingeben.

Update: neues Bundle entpacken und install.sh erneut ausführen.
Entfernen: sudo ./uninstall.sh  (mit --purge auch alle Daten)
