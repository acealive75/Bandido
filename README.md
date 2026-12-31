# Bandido - Moog Auto Filter

Bandido wird ein eigenständiges CLAP-Audiofilter für Windows 11 und REAPER 7. Die Oberfläche soll wie bei den bisherigen Plug-ins groß, skalierbar und in einem schlichten Dark/Orange-Design gehalten sein.

## Erste Filterversion

- Stereo-Audio-Ein- und -Ausgang
- Moog-Ladder-Filter auf Basis von [OpenLadderFilter](https://github.com/DaanKS/OpenLadderFilter) unter der MIT-Lizenz
- Kontinuierlicher Morph-Regler **LP ↔ BP ↔ HP** statt hartem Filtermodus-Schalter
- Umschaltbare Flankensteilheit mit 12 und 24 dB/Oktave
- Cutoff, Resonance und Drive
- Automatisierbare CLAP-Parameter und Speicherung im REAPER-Projekt

## Geplante Auto-Filter-Erweiterung

- Separate LFOs für **Filter Cutoff** und **Resonance**
- Wellenform, Speed, Strength, Phase und Direction
- Tempo Sync sowie deterministischer Phase Reset bei Seek/Loop
- Die LFO-Bedienung orientiert sich an der Parametermodulation in REAPER.

## Status

Das Projekt ist initialisiert. Die Implementierung erfolgt schrittweise auf Feature-Branches mit Tests und Draft-Pull-Requests.
