# WLAN: UGREEN AX900 (AIC8800D80)

**Status: funktioniert** mit dem Treiberpaket `destillator-wifi-aic8800`, das `install.sh`
automatisch installiert (abschaltbar mit `--no-wifi-driver`).

## Ursache der früheren Abstürze (Analyse vom 18.10.2026)

| Befund | Bedeutung |
|---|---|
| `a69c:5723 "Aic MSC"` | Stick startet als USB-Speicher (Windows-Treiber); `eject` schaltet auf `a69c:8d80` |
| `chip_id=7, chip_mcu_id = 1` | Chip-Revision mit eigener Firmware |
| `bin upload fail: 170400, err:-32` | Standard-Firmware (z.B. radxa-pkg/aic8800) passt nicht zu `chip_mcu_id = 1` – der Upload bricht ab |
| `aicwf_busrx_thr invoked oom-killer` | danach läuft der Treiber in eine Endlosschleife, bis der Speicher voll ist → Hänger → Watchdog-Neustart |

Unterspannung und der USB-Treiber des Pi (dwc_otg/dwc2 getestet) waren *nicht* die
Ursache. Lösung: Zweig **`legacy-mcu1`** von
[shenmintao/aic8800d80](https://github.com/shenmintao/aic8800d80) (Commit in
`packaging/wifi-aic8800/VERSION` gepinnt). Damit lädt die Firmware, `wlan0` erscheint und
NetworkManager übernimmt das Gerät – inklusive Access-Point-Modus (2,4/5 GHz).

## Paket `destillator-wifi-aic8800`

- Treiberquellen unter `/usr/src/aic8800-<version>`, gebaut per **DKMS** – nach einem
  Kernel-Update wird der Treiber automatisch neu übersetzt (Kernel-Header müssen
  installiert sein; bei Raspberry Pi OS Desktop der Fall)
- Firmware unter `/lib/firmware/aic8800D80/`
- udev-Regel `60-destillator-aic8800.rules`: wirft den USB-Speicher aus → WLAN-Modus
- Das Übersetzen dauert auf dem Pi 2B einige Minuten

Prüfen: `dkms status aic8800`, `nmcli device` (zeigt `wlan0`), `journalctl -k | grep -i aic`.

## Anderer WLAN-Stick?

Sticks mit Treiber im Linux-Kernel (z.B. MediaTek MT7601U, MT7612U) funktionieren ohne
Zusatzpaket. Für die Hotspot-Einrichtung muss der Stick den AP-Modus beherrschen
(`nmcli -f WIFI-PROPERTIES.AP device show wlan0`).
