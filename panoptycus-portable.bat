@echo off
rem Startet Panoptycus im portablen Modus: Einstellungen und Spielstand liegen im Ordner data\
cd /d "%~dp0"
panoptycus.exe --local %*
