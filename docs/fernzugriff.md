# Fernzugriff und Benachrichtigungen

## WLAN einrichten

Am Display auf das Netzwerksymbol oben rechts tippen (oder System → „WLAN einrichten“),
Netz wählen, Passwort über die Bildschirmtastatur eingeben, „Verbinden“. Das Profil wird
gespeichert und nach jedem Neustart automatisch verbunden.

### Ohne WLAN: Einrichtung per Handy (Hotspot)

Besteht 60 Sekunden lang keine WLAN-Verbindung, startet der Destillator einen eigenen
Hotspot **„Destillator-XXXX“** (WPA2). Das Display zeigt Name, Passwort und zwei QR-Codes:

1. Mit dem Handy den QR-Code „WLAN“ scannen (oder WLAN und Passwort von Hand eingeben).
2. Die Einrichtungsseite öffnet sich automatisch (sonst `http://10.42.0.1` aufrufen bzw.
   den zweiten QR-Code scannen).
3. Heim-WLAN wählen, Passwort eingeben, „Verbinden“.

Der Hotspot wird dafür abgeschaltet. Klappt die Verbindung, bleibt er aus; sonst ist er
nach etwa einer Minute wieder da, und die Seite zeigt den Grund (z.B. falsches Passwort).
Sind WLAN-Profile gespeichert, aber gerade nicht erreichbar (z.B. Router aus), pausiert der
Hotspot alle 5 Minuten kurz, damit sich der Pi automatisch wieder verbinden kann – nicht,
solange jemand die Einrichtungsseite benutzt.

Sicherheit: Über den Hotspot sind ohne Zugangs-Token **nur** Status, Netzliste und
„Verbinden“ erreichbar; alles andere verlangt weiterhin ein Token. Die Einrichtungsseite
(Port 80) antwortet nur auf der Hotspot-Adresse, nicht über Kabel, LAN oder Tailscale. Das
Hotspot-Passwort erzeugt `install.sh` zufällig (`DESTILLATOR_AP_PASSWORD` in
`/etc/destillator/secrets.env`). Abschalten: `[network] ap_fallback = false`.

Der Hotspot lässt sich auch von Hand starten/beenden (WLAN-Dialog am Display).

Technik: Der Dienst spricht NetworkManager über D-Bus an; die polkit-Regel
`/usr/share/polkit-1/rules.d/50-destillator.rules` erlaubt dem Dienst-Benutzer genau
Suchen, Verbinden und Profile verwalten. Das Passwort wird nur an NetworkManager
übergeben, nicht protokolliert.

Die Uhrzeit oben rechts ist **ausgegraut**, solange sie nicht per Internet (NTP)
abgeglichen ist: „RTC“ = aus einer Echtzeituhr, „?“ = weder Internet noch Echtzeituhr
(Zeitstempel können falsch sein). Antippen zeigt die Erklärung.

## Tailscale

Der Destillator lauscht nur auf `127.0.0.1:8080`. Aus dem Internet ist der Pi nicht
erreichbar – es gibt kein Port-Forwarding. Zugriff von unterwegs läuft über
[Tailscale](https://tailscale.com) (WireGuard-VPN): nur Geräte im eigenen Tailnet
kommen an die Oberfläche, `tailscale serve` stellt sie dort per HTTPS mit gültigem
Zertifikat bereit.

Das Tailscale-Paket ist im Offline-Bundle enthalten und wird von `install.sh`
installiert. Die **Anmeldung** braucht einmalig Internet:

```sh
sudo tailscale up --hostname=destillator     # Link im Browser bestätigen
sudo tailscale serve --bg 8080               # HTTPS im Tailnet
tailscale serve status                       # zeigt die Adresse
```

Alternativ direkt bei der Installation mit einem Auth-Key aus der Tailscale-Konsole:
`sudo ./install.sh --tailscale-authkey tskey-auth-…`

Handy: Tailscale-App installieren, mit demselben Konto anmelden, dann
`https://destillator.<tailnet>.ts.net/` öffnen. Tipp: In der Tailscale-Konsole für den
Pi „Disable key expiry“ setzen, sonst muss er sich nach 180 Tagen neu anmelden.

## Zugangs-Tokens

Zusätzlich zum VPN verlangt jede API-Anfrage ein Token (Defense in Depth).

- `install.sh` erzeugt ein Token „Installation“ (Ausgabe am Ende, gespeichert in
  `/root/destillator-admin-token`) und ein eigenes Token für das Display.
- Weitere Tokens: Oberfläche → System → Zugangs-Tokens, oder
  `sudo -u destillator destillator token create Handy`
- Widerrufen: in der Oberfläche oder `… token revoke <id>`

Die Oberfläche fragt beim ersten Aufruf nach dem Token und speichert es im Browser.

## Push-Benachrichtigungen (ntfy)

Warnungen aus Regeln und Sensorstörungen werden über [ntfy](https://ntfy.sh) als
Push-Nachricht verschickt – auch wenn keine App geöffnet ist.

1. ntfy-App installieren (Play Store / F-Droid).
2. Ein schwer zu erratendes Topic wählen, z.B. `destillator-7f3k9q2m`
   (auf ntfy.sh kann jeder, der das Topic kennt, mitlesen).
3. In der App das Topic abonnieren.
4. Auf dem Pi aktivieren – bei der Installation `--ntfy-topic <topic>` oder in
   `/etc/destillator/config.toml`:
   ```toml
   [notify.ntfy]
   enabled = true
   server = "https://ntfy.sh"
   topic = "destillator-7f3k9q2m"
   ```
   Für geschützte Topics/eigenen Server: `DESTILLATOR_NTFY_TOKEN=…` in
   `/etc/destillator/secrets.env`.
5. `sudo systemctl restart destillator`, dann in der Oberfläche unter System
   „Testbenachrichtigung senden“.

Prioritäten: Info = 3, Warnung = 4, Kritisch (z.B. Sensorstörung) = 5. Dieselbe Warnung
wird frühestens nach `renotify_cooldown_s` (Standard 5 min) erneut gesendet.

Der Pi braucht für Push eine Internetverbindung (ausgehend, HTTPS).
