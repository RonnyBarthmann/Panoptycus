# Panoptycus als UEFI-Programm (bare metal)

Startet das Spiel direkt aus der UEFI-Firmware, ohne Betriebssystem, mit dem Software-Renderer (`sdl_wrapper_sw.c`).

## Bauen und starten

    cd efi
    make              # -> build/panoptycus-efi.iso (CD/DVD, USB-Stick per dd, Ventoy)
    make DEBUG=1      # Debug-Build mit HUD (siehe unten) und COM1-Log
    make run          # qemu-system-x86_64 mit OVMF (mind. -m 2G)

Benoetigt: clang + lld-link (LLVM), python3, mtools, dosfstools, xorriso. Das Spiel im Hauptverzeichnis wird nicht veraendert; Aenderungen ausserhalb von `efi/` sind mit `#ifdef PANOPTYCUS_UEFI` abgesichert.

## Verhalten

- Ausgabe ueber GOP-Framebuffer: versucht 1920x1080, sonst aktuelle Aufloesung. Ein Schattenpuffer wird einmal pro Frame per SSE2 (AVX wenn vom System freigegeben) in den Framebuffer kopiert.
- `force_software = 1` ist in der eingebetteten Konfiguration gesetzt.
- Mehrere Kerne (Renderer, Kartengenerator) nur, wenn die Firmware MP-Services anbietet. Sonst laeuft alles auf einem Kern.
- Maus: relativ (auf Zaehler/mm normiert) und absolut (Tablet/Touch). F1 ist ein Umschalter, Bild hoch/runter = Mausrad.
- Speichern: nur auf einem beschreibbaren FAT-Datentraeger mit Ordner `\panoptycus`, sonst nur im Arbeitsspeicher.
- Nicht verfuegbar: PNG-Export, `sscanf` (Stub). Zeit ist UTC.

## Debug-HUD (nur `make DEBUG=1`)

Oben links stehen acht Zeilen mit je zwei Zahlen (negative mit `-`). Bei den Zeilen 1-6 geht es um die Zeigergeraete.

| Zeile | Linke Zahl | Rechte Zahl |
|---|---|---|
| 1 | Anzahl Maus-Geraete (Simple Pointer) | Anzahl Absolute-Pointer-Geraete |
| 2 | Aufloesung X (Zaehler/mm) der ersten Maus | Aufloesung Y |
| 3 | letzte rohe Bewegung X | letzte rohe Bewegung Y |
| 4 | Anzahl Bewegungsmeldungen | letzter GetState-Fehlercode (0 = keiner) |
| 5 | Absolute-Zeiger: Position X | Position Y |
| 6 | Absolute-Zeiger: Maximum X | Maximum Y |
| 7 | logische CPUs insgesamt | davon noch frei (Rest nutzen Renderer/Kartengenerator) |
| 8 | Bilder pro Sekunde x10 (350 = 35,0 fps) | Zeit pro Bild in ms |

Der Debug-Build schreibt ausserdem Meldungen auf COM1 (qemu: `-serial file:log.txt`).
