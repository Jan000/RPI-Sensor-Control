# Entwicklung

## Voraussetzungen

- Docker (Desktop) – Build und Tests laufen in Containern, unabhängig vom Host-System
- Node.js ≥ 22 für die Web-Oberfläche
- Optional: PuTTY (`plink`/`pscp`) für `tools/pi.sh`

## C++ (Docker, debian:trixie amd64)

```sh
tools/dev.sh cmake --preset dev            # konfigurieren (Debug, -Werror)
tools/dev.sh cmake --build --preset dev    # bauen
tools/dev.sh ctest --preset dev            # Unit-Tests
tools/dev.sh bash tools/smoke-test.sh      # API-Rauchtest mit simulierter Hardware
tools/dev.sh bash -c "find src tests -name '*.?pp' | xargs clang-format -i"
```

Die Build-Verzeichnisse liegen in einem Docker-Volume (`destillator-build-cache`).

## Web-Oberfläche

```sh
cd web
npm install
npm run check     # svelte-check (TypeScript, ohne Warnungen)
npm run build     # → web/dist
npm run dev       # Vite-Dev-Server; leitet /api an 127.0.0.1:8080 weiter
```

Server mit simulierter Hardware für die UI-Entwicklung (Port 8080 freigegeben):

```sh
MSYS_NO_PATHCONV=1 docker run --rm -p 8080:8080 -v "$PWD:/src" -w /src \
  -v destillator-build-cache:/src/build destillator-dev \
  build/dev/src/destillator -c config/dev.toml run
```

Token: `tools/dev.sh build/dev/src/destillator -c config/dev.toml token create dev`, dann
`http://localhost:5173/#token=<token>` öffnen.

## Offline-Bundle (ARMv7)

`packaging/build-bundle.sh` baut alles in `docker/bundle.Dockerfile`:

1. Web-UI (Node)
2. Raspbian-trixie-Rootfs per `debootstrap` (Signatur gegen den Raspbian-Archivschlüssel
   geprüft), Fertigstellung unter ARMv7-Emulation
3. Release-Build + Tests + `cpack` → `destillator_<ver>_armhf.deb`
4. Laufzeit-Abhängigkeiten und Tailscale als lokales APT-Repository

Die Emulation ist langsam (erster Lauf deutlich über 30 min); Folgeläufe nutzen den Cache.

## Test-Pi

Zugangsdaten in `.env.local` (nicht eingecheckt):

```
PI_HOST=192.168.137.10
PI_USER=pi
PI_PASSWORD=…
PI_HOSTKEY=SHA256:…
```

```sh
tools/pi.sh run 'systemctl status destillator'
tools/pi.sh put packaging/out/destillator-bundle-0.1.0.tar.gz /tmp/
```

## Konventionen

- C++20, Google-Stil mit 4 Leerzeichen (`.clang-format`), Warnungen als Fehler
- Domänenzustand nur auf dem Core-Executor ändern (siehe [architektur.md](architektur.md))
- Commits im Conventional-Commits-Format, Texte auf Deutsch
