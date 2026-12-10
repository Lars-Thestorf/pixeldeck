# Changelog

## v0.2.0

### Neue Spiele
- **SPRUNG**: neuer Auto-Runner mit 5 Leveln, die im Takt der Musik laufen
  (AUFTAKT, FEDERN, WOLKEN, KOPFUEBER, WENDE). Jedes Level bringt ein neues
  Element mit: Stacheln, Federn, Ringe, Schwerkraft-Portale, blauer Ring.
  Dazu ein Übungs- und ein Endlos-Modus. Der Endlos-Modus setzt sich zufällig
  aus Abschnitten der Level zusammen.
- **BLOECKE** (1–2 Spieler, Highscore) und **KISTEN** (883 Level in
  7 Sammlungen, Undo), beide aus larsledmatrix übernommen
- **Snake POWER**: Bombe, Regenbogen bei Unverwundbarkeit, 10 Futter

### Audio
- Synth mit 4 Kanälen und Soundeffekten. Ausgabe am PC über SDL3
  (`--mute`, `--wav`), am ESP32 über die internen DACs
- Menüpunkt TON mit 7 Lautstärkestufen; ganz links schaltet stumm

### Gerät
- Helligkeit in 7 Stufen
- Panel-Refresh mindestens 480 Hz, damit senkrechte Kanten beim Scrollen in der
  Panelmitte nicht mehr knicken. Neue TESTBILD-Seite zum Prüfen
- xmega: UART läuft nach einem ESP-Reset wieder auf 115200

### PC
- Tastenbelegung einstellbar in `pixeldeck-keys.ini`, neu laden mit F5
- Windows-Build per MinGW-Cross-Compile

### Hinweise
- Spielstände von SPRUNG und BLOECKE werden zurückgesetzt, Highscores bleiben

## v0.1.0

Erste Version.
