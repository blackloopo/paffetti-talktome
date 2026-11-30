# TALKTOME

Type a word, get a voice for your records (VST3 / AU, macOS) – Paffetti, powered by Black Loops.

- `Source/Writer.*` – lo scrittore: da una parola a un testo (11 stili, 8 toni), più i prompt per lo scrittore AI.
- `Source/Eleven.*` – collegamento a ElevenLabs (voce, voci, libreria, tempi delle parole) e ad Anthropic (scrittore AI, facoltativo).
- `Source/Takes.*` – i take: decodifica, 48 kHz, parole dai tempi o dall'energia, archivio WAV + json.
- `Source/Rhythm.h` – le metriche (disegni ritmici) e l'orologio dei passi con swing.
- `Source/Engine.*` – riproduzione: TAKE / PHRASES / WORDS da tastiera e FLOW a tempo; stampa offline.
- `Source/Fx.h` – il carattere: banda, grana, saturazione, nastro, compressione, eco, riverbero a piastra, rumore.
- `Source/PluginProcessor.*`, `Source/PluginEditor.*` – stato, lavori in background, interfaccia.
- `Tests/` – banco di prova (Linux) con finto server ElevenLabs (`mock_server.py`).
- `installer/`, `.github/workflows/` – installer .pkg e compilazione universale per Mac con test auval/pluginval.

Font incorporati: Bebas Neue e Courier Prime (SIL Open Font License, vedi `Resources/Fonts`).
