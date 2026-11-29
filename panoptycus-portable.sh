#!/bin/sh
# Startet Panoptycus im portablen Modus: Einstellungen und Spielstand liegen im Ordner data/.
cd "$(dirname "$0")" || exit 1
exec ./panoptycus --local "$@"
