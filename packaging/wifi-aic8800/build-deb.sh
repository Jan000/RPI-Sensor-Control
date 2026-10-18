#!/bin/sh
# Baut das Paket destillator-wifi-aic8800 (Treiber für den UGREEN AX900 / AIC8800D80).
# Aufruf im Docker-Build: build-deb.sh <treiber-quellverzeichnis> <ausgabeverzeichnis>
#
# Quelle: https://github.com/shenmintao/aic8800d80, Zweig legacy-mcu1 (GPL-2.0).
# Dieser Zweig ist nötig für Sticks mit chip_mcu_id = 1 – mit der Standard-Firmware
# bricht der Firmware-Upload ab und der Treiber friert das System ein.
set -eu
src=$1
out=$2
here=$(cd "$(dirname "$0")" && pwd)
. "$here/VERSION"   # DRIVER_COMMIT, PKG_VERSION
mod_version="1.0.0+git${DRIVER_COMMIT%"${DRIVER_COMMIT#???????}"}"

root=$(mktemp -d)
usrc="$root/usr/src/aic8800-$mod_version"
mkdir -p "$usrc" "$root/lib/firmware" "$root/usr/lib/udev/rules.d" "$root/DEBIAN" \
         "$root/usr/share/doc/destillator-wifi-aic8800"

cp -r "$src/drivers" "$usrc/"
sed -e "s/^PACKAGE_VERSION=.*/PACKAGE_VERSION=\"$mod_version\"/" "$src/dkms.conf" > "$usrc/dkms.conf"
cp -r "$src/fw/aic8800D80" "$root/lib/firmware/"
cp "$here/60-destillator-aic8800.rules" "$root/usr/lib/udev/rules.d/"
cp "$src/LICENSE" "$root/usr/share/doc/destillator-wifi-aic8800/copyright"
echo "Quelle: https://github.com/shenmintao/aic8800d80 ($DRIVER_COMMIT, legacy-mcu1)" \
  > "$root/usr/share/doc/destillator-wifi-aic8800/README"

for f in postinst prerm; do
  sed "s/@MODVER@/$mod_version/g" "$here/debian/$f" > "$root/DEBIAN/$f"
  chmod 0755 "$root/DEBIAN/$f"
done
cat > "$root/DEBIAN/control" <<CTRL
Package: destillator-wifi-aic8800
Version: $PKG_VERSION
Architecture: all
Maintainer: Jan Kiefer
Depends: dkms, usb-modeswitch, eject
Section: kernel
Priority: optional
Description: WLAN-Treiber für AIC8800D80-USB-Sticks (z.B. UGREEN AX900)
 DKMS-Treiber (Zweig legacy-mcu1) und Firmware für AIC8800D80 mit chip_mcu_id 1,
 inklusive udev-Regel, die den Stick vom USB-Speicher- in den WLAN-Modus schaltet.
CTRL
dpkg-deb --root-owner-group --build "$root" "$out/destillator-wifi-aic8800_${PKG_VERSION}_all.deb"
rm -rf "$root"
