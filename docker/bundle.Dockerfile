# syntax=docker/dockerfile:1
#
# Baut das Offline-Installationspaket für Raspberry Pi OS (trixie, armhf, Raspbian).
# Aufruf über packaging/build-bundle.sh – Ergebnis: packaging/out/destillator-bundle-<ver>.tar.gz
#
# Stufen:
#   web        Web-UI bauen (Node, nativ)
#   bootstrap  Raspbian-Rootfs per debootstrap anlegen (nativ, --foreign)
#   raspbian   Rootfs unter ARMv7-Emulation fertigstellen
#   build      C++-Release-Build, Tests, Debian-Paket
#   repo       Laufzeit-Abhängigkeiten + Tailscale herunterladen → lokales APT-Repository
#   bundle     Ausgabe

ARG RASPBIAN_MIRROR=http://raspbian.raspberrypi.com/raspbian
ARG SUITE=trixie
# Fingerprint des Raspbian-Archivschlüssels (öffentlich, archive.raspbian.org)
ARG RASPBIAN_KEY_FPR=A0DA38D0D76E8B5D638872819165938D90FDDD2E

# --- Web-UI -----------------------------------------------------------------------
FROM --platform=$BUILDPLATFORM node:24-bookworm-slim AS web
WORKDIR /web
COPY web/package.json web/package-lock.json ./
RUN npm ci --no-fund --no-audit
COPY web/ ./
RUN npm run check && npm run build

# --- WLAN-Treiberpaket (AIC8800D80, DKMS) -----------------------------------------
FROM --platform=$BUILDPLATFORM debian:trixie-slim AS wifi
RUN apt-get update  && apt-get install -y --no-install-recommends git ca-certificates dpkg-dev  && rm -rf /var/lib/apt/lists/*
COPY packaging/wifi-aic8800 /pkg
RUN . /pkg/VERSION  && git init -q /drv && cd /drv  && git fetch -q --depth 1 https://github.com/shenmintao/aic8800d80.git "$DRIVER_COMMIT"  && git checkout -q FETCH_HEAD  && mkdir /out && sh /pkg/build-deb.sh /drv /out

# --- Raspbian-Rootfs (erste Stufe, nativ) -----------------------------------------
FROM --platform=$BUILDPLATFORM debian:trixie-slim AS bootstrap
ARG RASPBIAN_MIRROR SUITE RASPBIAN_KEY_FPR
RUN apt-get update \
 && apt-get install -y --no-install-recommends debootstrap gpg gpgv curl ca-certificates \
 && rm -rf /var/lib/apt/lists/*
RUN curl -fsSL https://archive.raspbian.org/raspbian.public.key -o /tmp/raspbian.key \
 && gpg --show-keys --with-colons /tmp/raspbian.key | grep -q "^fpr:::::::::${RASPBIAN_KEY_FPR}:" \
 && gpg --dearmor < /tmp/raspbian.key > /usr/share/keyrings/raspbian.gpg
RUN debootstrap --arch=armhf --foreign --variant=minbase \
      --keyring=/usr/share/keyrings/raspbian.gpg \
      "$SUITE" /rootfs "$RASPBIAN_MIRROR" \
 && cp /usr/share/keyrings/raspbian.gpg /rootfs/usr/share/keyrings/raspbian.gpg

# --- Raspbian-Rootfs (zweite Stufe, emuliert) -------------------------------------
FROM --platform=linux/arm/v7 scratch AS raspbian
ARG RASPBIAN_MIRROR SUITE
COPY --from=bootstrap /rootfs/ /
RUN /debootstrap/debootstrap --second-stage \
 && echo "deb [signed-by=/usr/share/keyrings/raspbian.gpg] ${RASPBIAN_MIRROR} ${SUITE} main contrib non-free rpi" \
      > /etc/apt/sources.list \
 && apt-get update
ENV DEBIAN_FRONTEND=noninteractive LANG=C.UTF-8

# --- C++-Build --------------------------------------------------------------------
FROM raspbian AS build
COPY docker/build-deps.txt /tmp/build-deps.txt
RUN grep -v '^#' /tmp/build-deps.txt | xargs apt-get install -y --no-install-recommends dpkg-dev file
WORKDIR /src
COPY CMakeLists.txt CMakePresets.json README.md ./
COPY cmake cmake
COPY config config
COPY packaging packaging
COPY src src
COPY tests tests
COPY --from=web /web/dist web/dist
RUN cmake --preset release \
 && cmake --build --preset release -j"$(nproc)" \
 && ctest --preset release \
 && cd build/release && cpack

# --- Lokales APT-Repository mit allen Laufzeit-Abhängigkeiten ---------------------
FROM raspbian AS repo
ARG SUITE
RUN apt-get install -y --no-install-recommends curl ca-certificates dpkg-dev
# Tailscale (offizielles Repository, Raspbian-Variante)
RUN curl -fsSL "https://pkgs.tailscale.com/stable/raspbian/${SUITE}.noarmor.gpg" \
      -o /usr/share/keyrings/tailscale-archive-keyring.gpg \
 && curl -fsSL "https://pkgs.tailscale.com/stable/raspbian/${SUITE}.tailscale-keyring.list" \
      -o /etc/apt/sources.list.d/tailscale.list \
 && apt-get update
COPY --from=build /src/build/release/*.deb /tmp/pkg/
# WLAN-Treiber: nur dkms selbst wird zusätzlich benötigt – Compiler, make und
# Kernel-Header bringt Raspberry Pi OS (Desktop) bereits mit.
COPY --from=wifi /out/*.deb /out/repo/
# Alle nicht in minbase enthaltenen Abhängigkeiten herunterladen. Auf dem Zielsystem
# installiert apt daraus nur, was dort fehlt (bereits vorhandene, neuere Versionen bleiben).
RUN mkdir -p /out/repo \
 && apt-get clean \
 && apt-get install -y --download-only --no-install-recommends \
      -o Dir::Cache::archives=/var/cache/apt/archives \
      /tmp/pkg/*.deb tailscale \
 && cp /var/cache/apt/archives/*.deb /out/repo/ \
 && cp /tmp/pkg/*.deb /out/repo/ \
 && cd /out/repo && apt-get download dkms \
 && dpkg-scanpackages --multiversion . > Packages && gzip -9k Packages

# --- Bundle -----------------------------------------------------------------------
FROM scratch AS bundle
COPY --from=repo /out/repo /repo
