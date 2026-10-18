# Verdrahtung

Alle Pins sind in `/etc/destillator/config.toml` änderbar. Die Belegung unten ist
der Standard der mitgelieferten Konfiguration (BCM-Nummer, in Klammern der physische Pin).

| Funktion | GPIO (Pin) | Anmerkung |
|---|---|---|
| 3,3 V für Sensorboards | – (1, 17) | MAX31865 und BMP280 an **3,3 V**, nicht 5 V |
| GND | – (6, 9, 14, 20, 25) | gemeinsame Masse |
| SPI0 SCLK | 11 (23) | an CLK aller MAX31865 |
| SPI0 MOSI | 10 (19) | an SDI aller MAX31865 |
| SPI0 MISO | 9 (21) | an SDO aller MAX31865 |
| CS MAX31865 #1 | 8 (24) | `pt100_1` |
| CS MAX31865 #2 | 7 (26) | `pt100_2` |
| CS MAX31865 #3 | 25 (22) | `pt100_3` |
| CS MAX31865 #4 | 24 (18) | `pt100_4` |
| I2C1 SDA | 2 (3) | BMP280 SDA (SDI) |
| I2C1 SCL | 3 (5) | BMP280 SCL (SCK) |
| Relais 1 | 17 (11) | `relay_1` |
| Relais 2 | 27 (13) | `relay_2` |
| reserviert: SSR | 18 (12) | Hardware-PWM, später PID-Regelung |

```
            3V3  (1) (2)  5V
  BMP280 SDA  2  (3) (4)  5V
  BMP280 SCL  3  (5) (6)  GND
              4  (7) (8)  14
            GND  (9) (10) 15
   Relais 1  17 (11) (12) 18   [SSR, reserviert]
   Relais 2  27 (13) (14) GND
             22 (15) (16) 23
            3V3 (17) (18) 24   CS PT100 #4
  SPI MOSI   10 (19) (20) GND
  SPI MISO    9 (21) (22) 25   CS PT100 #3
  SPI SCLK   11 (23) (24) 8    CS PT100 #1
            GND (25) (26) 7    CS PT100 #2
```

## MAX31865 (PT100)

- Die Chip-Select-Leitungen schaltet die Software per GPIO (`dtoverlay=spi0-0cs`). So
  lassen sich mehr als zwei Bausteine an SPI0 betreiben.
- **Leiterzahl**: Die Lötbrücken auf dem Board müssen zur Option `wires` passen. Viele
  Boards sind ab Werk auf 2/4-Leiter eingestellt; für 3-Leiter-Fühler die Brücke(n)
  laut Board-Anleitung umlöten. Bei 2-Leiter-Fühlern geht der Leitungswiderstand
  voll in die Messung ein.
- `r_ref` muss dem Referenzwiderstand auf dem Board entsprechen (Adafruit PT100: 430 Ω;
  manche Klone haben 400 Ω, Aufdruck „4300“ bzw. „4000“ prüfen).
- Messleitungen der Fühler möglichst verdrillt und getrennt von Netzleitungen führen.

## BMP280

- Adresse 0x76 (SDO an GND) oder 0x77 (SDO an 3,3 V), Option `address`.
- CSB auf 3,3 V legen (I2C-Modus). Viele Breakouts haben dafür bereits einen
  Pull-up auf der Platine.

## Relais

- Die Option `active_high` legt fest, ob das Relais bei HIGH oder LOW anzieht. Viele
  fertige Relaismodule schalten bei **LOW** (dann `active_high = false`).
- Ein GPIO liefert höchstens ca. 16 mA. Die Relaisspule muss über einen Transistor
  oder Optokoppler auf dem Modul angesteuert werden – nie direkt am GPIO.
- `safe_state` ist der Zustand bei Start, Stopp, Absturz (systemd `ExecStopPost`) und
  Sensorstörung. Für Heizungen immer `false` (AUS).
- **Netzspannung (230 V)** nur mit dafür zugelassenen Modulen, ausreichenden
  Kriechstrecken, Sicherung und durch eine Elektrofachkraft anschließen.

## Uhrzeit (wichtig für Verlauf und Warnungen)

Der Pi 2B hat keine Echtzeituhr. Ohne Internet (NTP) läuft die Uhr nach jedem Neustart
ab dem letzten gespeicherten Zeitpunkt weiter und geht damit falsch – Zeitstempel im
Verlauf und in Warnungen stimmen dann nicht. Abhilfe:

- Internetzugang für den Pi (wird für ntfy und Tailscale ohnehin benötigt), oder
- ein RTC-Modul mit DS3231 an I2C1 (parallel zum BMP280, Adresse 0x68) und
  `dtoverlay=i2c-rtc,ds3231` in `/boot/firmware/config.txt`.

## Inbetriebnahme prüfen

```sh
sudo -u destillator destillator diag sensors      # alle Sensoren einmal lesen
sudo -u destillator destillator diag relay relay_1 on   # Relais testweise schalten
```

Vorher den Dienst stoppen (`sudo systemctl stop destillator`), da er die GPIOs belegt.
