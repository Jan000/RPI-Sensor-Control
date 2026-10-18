# WLAN: UGREEN AX900 (AIC8800D80) – Stand

**Status: nicht produktiv nutzbar, Ethernet verwenden.**

## Befunde (Test am 18.10.2026, Kernel 6.18.50+rpt-rpi-v7)

1. Der Stick meldet sich zunächst als USB-Speicher `a69c:5723 "Aic MSC"` (enthält nur
   einen Windows-Treiber). Umschalten in den WLAN-Modus funktioniert:
   `usb_modeswitch -v 0xa69c -p 0x5723 -K` → `a69c:8d80 "AIC Wlan"`.
2. Der Linux-Kernel enthält keinen Treiber. Der Community-Treiber
   [radxa-pkg/aic8800](https://github.com/radxa-pkg/aic8800)
   (Version `5.0+git20260123.5f7be68d-10`, DKMS) **kompiliert** gegen die Kernel-Header.
3. Beim Laden des Treibers mit Firmware (`aic8800D80`) ist der Pi **neu gestartet**.
   Ohne persistentes Journal ließ sich die Ursache nicht klären; in Frage kommen ein
   Treiberfehler (32-Bit-ARM wird von Radxa kaum getestet) oder ein Spannungseinbruch
   (der Pi 2B liefert über USB wenig Strom; WiFi-6-Sticks ziehen beim Start viel).

## Mögliche nächste Schritte

- Stick über einen **aktiven USB-Hub** betreiben und erneut testen (schließt die
  Stromversorgung als Ursache aus).
- Persistentes Journal aktivieren (`sudo mkdir -p /var/log/journal`) oder serielle
  Konsole anschließen, um einen Kernel-Oops mitzuschneiden.
- Alternativ einen WLAN-Stick mit In-Kernel-Treiber verwenden (z.B. MediaTek MT7601U,
  MT7610U oder MT7612U) – funktioniert ohne Zusatzpakete.

Erst wenn ein stabiler Betrieb bestätigt ist, wird die Treiberinstallation
(usb_modeswitch-Regel, DKMS-Paket, Firmware) in das Offline-Bundle aufgenommen.
