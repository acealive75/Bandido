# Bandido - Moog Auto Filter

**Bandido - Moog Auto Filter** ist ein eigenständiges Stereo-CLAP-Audiofilter für Windows 11 und REAPER 7. Es wird als Audio-Effekt in eine vorhandene Spur eingefügt, nicht als Instrument. Die Oberfläche ist groß, skalierbar und in einem schlichten Dark/Orange-Design gehalten.

## Aktuelle Filterversion

- Stereo-Audio-Ein- und -Ausgang; Mono-Eingang wird auf beide Ausgangskanäle verteilt
- Moog-Ladder-Filter auf Basis von [OpenLadderFilter](https://github.com/DaanKS/OpenLadderFilter) unter der MIT-Lizenz
- Kontinuierlicher Morph-Regler **LP ↔ BP ↔ HP**
- Umschaltbare Flankensteilheit mit **12 und 24 dB/Oktave**
- Cutoff, Resonance und Drive
- Automatisierbare CLAP-Parameter und Speicherung im REAPER-Projekt
- Unabhängige Filterzustände für linken und rechten Kanal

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

## Geplante Auto-Filter-Erweiterung

Die folgende Funktion ist **noch nicht in der aktuellen Filterversion enthalten**:

- Separate LFOs für **Filter Cutoff** und **Resonance**
- Wellenform, Speed, Strength, Phase und Direction
- Tempo Sync sowie deterministischer Phase Reset bei Seek/Loop
- Orientierung an der Parametermodulation in REAPER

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
git checkout vibe/bandido-filter-53d9b8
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

Danach REAPER neu starten und **Bandido - Moog Auto Filter** als Audio-FX in eine Spur laden. Falls das Plug-in nicht erscheint, in den REAPER-Einstellungen den CLAP-Scan beziehungsweise Cache neu ausführen.

## Tests und Entwicklung

Die Tests decken Filtermodi und Morph-Zwischenwerte, Parametersicherheit, Stereo-Trennung, Drive, Reset, CLAP-Metadaten, Textkonvertierung, Automation-Wiederholung, Mono-/Stereo-Verarbeitung und Projekt-State ab.

Unter Linux ist die Oberfläche nur ein Stub; der Windows-Build enthält die echte Win32-Oberfläche. GitHub Actions prüft Builds und Tests mit MSVC unter Windows und GNU C++ unter Linux.

Ein offizieller `clap-validator`-Lauf und ein praktischer Test in REAPER sind separat durchzuführen. Die automatisierten Tests ersetzen diesen Praxis-Test nicht.

## Lizenzen

Die Lizenzhinweise für [OpenLadderFilter](https://github.com/DaanKS/OpenLadderFilter) und das [CLAP SDK](https://github.com/free-audio/clap) stehen in `THIRD_PARTY_NOTICES.md`, `OPENLADDER-LICENSE.txt` und `CLAP-LICENSE.txt`.
