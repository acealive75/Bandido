# Bandido - Vintage Auto Filter

**Bandido - Vintage Auto Filter** ist ein eigenständiges Stereo-CLAP-Audiofilter für Windows 11 und REAPER 7. Es wird als Audio-Effekt in eine vorhandene Spur eingefügt, nicht als Instrument. Die Oberfläche ist groß, skalierbar und in einem schlichten Dark/Orange-Design gehalten.

## Funktionen

- Stereo-Audio-Ein- und -Ausgang; Mono-Eingang wird auf beide Ausgangskanäle verteilt
- Moog-Ladder-Filter auf Basis von [OpenLadderFilter](https://github.com/DaanKS/OpenLadderFilter) unter der MIT-Lizenz
- Kontinuierlicher Morph-Regler **LP ↔ BP ↔ HP**
- Umschaltbare Flankensteilheit mit **12 und 24 dB/Oktave**
- Cutoff, Resonance und Drive
- Drei unabhängige LFOs für **Cutoff**, **Resonance** und **Filter Morph**
- Automatisierbare CLAP-Parameter und Speicherung im REAPER-Projekt
- Unabhängige Filterzustände für linken und rechten Kanal
- Kompakte, skalierbare Win32-Oberfläche mit **960 × 720 Pixeln** Basisgröße

## Regler

| Regler | Bereich | Standard | Funktion |
|---|---:|---:|---|
| Cutoff | 20–20000 Hz | 1000 Hz | Grenzfrequenz; die GUI verwendet eine logarithmische Skala |
| Resonance | 0–100 % | 10 % | Resonance beziehungsweise Rückkopplung des Filters |
| Drive | 0–100 % | 0 % | Zusätzliche Eingangssättigung mit teilweiser Lautstärkekompensation |
| Slope | 12/24 dB | 24 dB | Flankensteilheit der LP-, BP- und HP-Modi |
| Filter Morph | LP–BP–HP | LP | Kontinuierliche Überblendung der Filterkoeffizienten |

Der Morph-Regler kennt keine harten Modusgrenzen: Zwischen **LP** und **BP** sowie zwischen **BP** und **HP** werden die Koeffizienten stetig ineinander übergeführt. Die Host-Anzeige zeigt beispielsweise **LP-BP 50 %**.

**Achtung bei hoher Resonance und hohem Drive:** Das Filter kann selbst oszillieren oder sehr laut werden. Für den ersten Test werden niedrige Resonance und wenig Drive empfohlen.

## LFO-Modulation

Jeder der drei LFOs besitzt eine eigene Sektion und dieselben Einstellungen:

| Einstellung | Auswahl |
|---|---|
| Enable | LFO ein- oder ausschalten |
| Shape | Sinus, Dreieck, Sägezahn oder Rechteck |
| Speed | 0,01–20 Hz, logarithmische Reglerskala |
| Strength | 0–100 % Modulationsstärke |
| Phase | 0–360° Start- beziehungsweise Phasenversatz |
| Direction | Negativ, Zentriert oder Positiv |
| Tempo Sync | Ein/Aus; Teilungen 4/1, 3/1, 2/1, 1/1, 1/2, 1/4, 1/8, 1/16 und 1/32 |
| Phase Reset | Bei Seek/Loop den eigenen Phasenzeiger deterministisch zurücksetzen |

Bei einem 4/4-Takt durchlaufen **2/1, 3/1 und 4/1** einen LFO-Zyklus über **2, 3 beziehungsweise 4 Takte** (8, 12 oder 16 Beats). Die GUI schaltet die Teilungen von lang nach kurz um; gespeicherte Projekte behalten ihre bisherigen Teilungen.

Cutoff wird multiplikativ moduliert, Resonance und Filter Morph additiv. Alle effektiven Werte werden auf ihre sicheren Bereiche begrenzt. Die Basisparameter bleiben dabei unverändert und lassen sich weiter automatisieren.

In der kompakten Oberfläche stehen die drei LFO-Sektionen nebeneinander. **Cutoff, Resonance und Filter Morph zeigen ihre aktuell modulierten Werte und bewegen sich sichtbar mit dem LFO.** Der helle Strich im Regler markiert den Basiswert. Ziehen und Mausrad verändern weiterhin den Basiswert, nicht den gerade modulierten Momentanwert. Buttons schalten um oder wechseln bei jedem Klick zur nächsten Auswahl; Doppelklick auf einen Regler setzt seinen Standardwert zurück.

## Voraussetzungen unter Windows 11

1. Visual Studio 2026 Community mit **Desktopentwicklung mit C++**
2. CMake
3. Git
4. REAPER 7

Beim ersten CMake-Lauf wird [CLAP SDK 1.2.2](https://github.com/free-audio/clap) automatisch heruntergeladen. Dafür ist eine Internetverbindung nötig.

## Build auf deinem PC

Öffne die **Developer Command Prompt for VS 2026**:

```bat
cd /d K:\
git clone https://github.com/acealive75/Bandido.git
cd /d K:\Bandido
git checkout -B vibe/bandido-filter-53d9b8 origin/vibe/bandido-filter-53d9b8
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Erwartetes Testergebnis:

```text
100% tests passed, 0 tests failed out of 2
```

Das Plug-in wird unter diesem Pfad erzeugt:

```text
K:\Bandido\build\Release\Bandido.clap
```

## Installation für REAPER

REAPER vor dem Kopieren schließen:

```bat
if not exist "%LOCALAPPDATA%\Programs\Common\CLAP" mkdir "%LOCALAPPDATA%\Programs\Common\CLAP"
copy /y "K:\Bandido\build\Release\Bandido.clap" "%LOCALAPPDATA%\Programs\Common\CLAP\Bandido.clap"
```

Danach REAPER neu starten und **Bandido - Vintage Auto Filter** als Audio-FX in eine Spur laden. Falls das Plug-in nicht erscheint, in den REAPER-Einstellungen den CLAP-Scan beziehungsweise Cache neu ausführen.

## Tests und Entwicklung

Die Tests decken Filtermodi und Morph-Zwischenwerte, alle LFO-Wellenformen und Richtungen, Tempo Sync, Seek-Reset, effektive Cutoff-/Resonance-/Morph-Modulation, unveränderte Basiswerte, Parametersicherheit, Stereo-Trennung, Drive, CLAP-Metadaten, Textkonvertierung, Automation-Wiederholung, Mono-/Stereo-Verarbeitung sowie aktuelle und ältere Projekt-Stände ab.

Unter Linux ist die Oberfläche nur ein Stub; der Windows-Build enthält die echte Win32-Oberfläche. GitHub Actions prüft Builds und Tests mit MSVC unter Windows und GNU C++ unter Linux.

Ein offizieller `clap-validator`-Lauf wurde nicht durchgeführt. Der neue LFO- und GUI-Stand ist vor der produktiven Nutzung praktisch in REAPER zu testen; die automatisierten Tests ersetzen diesen Praxis-Test nicht.

## Lizenzen

Die Lizenzhinweise für [OpenLadderFilter](https://github.com/DaanKS/OpenLadderFilter) und das [CLAP SDK](https://github.com/free-audio/clap) stehen in `THIRD_PARTY_NOTICES.md`, `OPENLADDER-LICENSE.txt` und `CLAP-LICENSE.txt`.
