#!/usr/bin/env bash
# Neueste Version holen, bauen, aufs Board laden und den seriellen Monitor öffnen.
#   ./update.sh            alles
#   ./update.sh --no-pull  nur bauen + hochladen (lokale Änderungen testen)
set -euo pipefail
cd "$(dirname "$0")"

PIO="${PIO:-$HOME/.platformio/penv/bin/pio}"
command -v "$PIO" >/dev/null 2>&1 || PIO=pio

if [ ! -f platformio_local.ini ]; then
  echo "Hinweis: platformio_local.ini fehlt – PlatformIO sucht den Port selbst."
  echo "         Vorlage: platformio_local.example.ini"
fi

if [ "${1:-}" != "--no-pull" ]; then
  echo "== Neueste Version holen"
  git pull --ff-only
  git log -1 --format='   %h  %s'
fi

echo "== Bauen und hochladen"
"$PIO" run -t upload

echo "== Serieller Monitor (beenden mit Strg+C)"
"$PIO" device monitor
