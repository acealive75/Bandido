# Bandido - Vintage Auto Filter 24dB 4Pole

![Bandido – Vintage Auto Filter 24dB 4Pole](https://github.com/acealive75/Bandido/releases/download/v0.1.0/Bandido-GUI.png)

**[Klangdemo anhören oder herunterladen (MP3)](https://github.com/acealive75/Bandido/releases/download/v0.1.0/Bandido-Demo.mp3)** · **[Windows-x64-Release v0.1.0](https://github.com/acealive75/Bandido/releases/tag/v0.1.0)**

**Bandido - Vintage Auto Filter 24dB 4Pole** ist ein eigenständiges Stereo-CLAP-Audiofilter für Windows 11 und REAPER 7. Es wird als Audio-Effekt in eine vorhandene Spur eingefügt, nicht als Instrument. Die Oberfläche ist groß, skalierbar und in einem schlichten Dark/Orange-Design gehalten.

## Funktionen

- Stereo-Audio-Ein- und -Ausgang; Mono-Eingang wird auf beide Ausgangskanäle verteilt
- Moog-Ladder-Filter auf Basis von [OpenLadderFilter](https://github.com/DaanKS/OpenLadderFilter) unter der MIT-Lizenz
- Kontinuierlicher Morph-Regler **LP ↔ BP ↔ HP**
- Fest eingestellter **24dB-4Pole**-Filter ohne Umschaltmöglichkeit
- Cutoff, Resonance, Drive, **Input Gain** vor der Sättigung und **Volume Out** nach Filter und Sättigung
- Eigener, deutlich hörbarer **Filter Drive** mit asymmetrischer Sättigung vor dem Moog-Filter
- Farbige **Input-/Output-Peak-Meter** mit dB-Skala in eigenen seitlichen Spalten
- Drei unabhängige LFOs für **Cutoff**, **Resonance** und **Filter Morph**
- Pro Modulationsziel umschaltbar auf einen eigenen **8-Step-Sequencer** mit vertikalen Step-Reglern
- Automatisierbare CLAP-Parameter und Speicherung im REAPER-Projekt
- Unabhängige Filterzustände für linken und rechten Kanal
- Kompakte, skalierbare Win32-Oberfläche mit **1040 × 720 Pixeln** Basisgröße
- Echt schwarzer Hintergrund auch in leeren Bereichen und bei undockten Fullscreen-Fenstern

## Regler

| Regler | Bereich | Standard | Funktion |
|---|---:|---:|---|
| Cutoff | 20–20000 Hz | 1000 Hz | Grenzfrequenz; die GUI verwendet eine logarithmische Skala |
| Resonance | 0–100 % | 10 % | Resonance beziehungsweise Rückkopplung des Filters |
| Drive | 0–100 % | 0 % | Stärke des eigenen Filter Drive vor dem Moog-Filter, unabhängig von Resonance |
| Input Gain | −60–+12 dB | 0 dB | Eingangslautstärke vor Filter und Drive; reduziert auch den Drive-Pegel |
| Volume Out | −60–+12 dB | 0 dB | Ausgangslautstärke nach Filter und Drive; zum Verhindern von Übersteuerung absenken |
| Filter Morph | LP–BP–HP | LP | Kontinuierliche Überblendung der Filterkoeffizienten |

Der Morph-Regler kennt keine harten Modusgrenzen: Zwischen **LP** und **BP** sowie zwischen **BP** und **HP** werden die Koeffizienten stetig ineinander übergeführt. Die Host-Anzeige zeigt beispielsweise **LP-BP 50 %**.

**Input Gain** und **Volume Out** stehen als fünfte und sechste große Reglerzeile unter **Filter Morph**. Der Zusatz **24dB 4Pole** steht im GUI- und Plugin-Titel; die Oberfläche bleibt bei 1040 × 720 Pixeln. Doppelklick auf einen Gain-Regler setzt wieder **0 dB**.

Links zeigt das **Input-Meter** den Pegel nach Input Gain, rechts das **Output-Meter** den Pegel nach Volume Out. Die vertikalen Balken verwenden eine Skala von **+12 bis −60 dB**, orange/gelbe Segmente im normalen Bereich und rote Segmente im oberen Pegelbereich. Die Peak-Anzeige fällt mit einer Zeitkonstante von etwa 180 ms weich ab.

**Drive 0** ist ein exakter Bypass. **Filter Drive** ist eine eigene, für dieses Projekt entwickelte Kennlinie und stammt nicht aus OpenLadderFilter. Sie verwendet `gain = 1 + 5 * Drive`, `bias = 0.18 * Drive`, eine asymmetrische `tanh`-Sättigung und eine Dry/Wet-Mischung. Dadurch werden leise Signale angehoben, laute Spitzen weich begrenzt und verstärkt geradzahlige Oberwellen erzeugt – auch bei **Resonance 0**. Der Moog-Ladder selbst basiert weiterhin auf [OpenLadderFilter](https://github.com/DaanKS/OpenLadderFilter) unter der MIT-Lizenz.

**Input Gain** bestimmt mit, wie stark die Drive-Stufe angesättigt wird; **Volume Out** liegt dahinter und kann den Gesamtpegel anpassen.

**Achtung bei hoher Resonance und hohem Drive:** Das Filter kann selbst oszillieren oder sehr laut werden. Für den ersten Test werden niedrige Resonance und wenig Drive empfohlen. **Input Gain** reduziert das Signal vor Drive und Filter, **Volume Out** erst danach. Bei **0 dB** bleibt der jeweilige Pegel unverändert.

## LFO-Modulation

Jeder der drei LFOs besitzt eine eigene Sektion und dieselben Einstellungen:

| Einstellung | Auswahl |
|---|---|
| Mode | **LFO Aus**, **LFO An** oder **SEQ**; ein Klick schaltet weiter |
| Shape | Sinus, Dreieck, Sägezahn, Rechteck, Ramp, Random, Smooth Random, Saw Soft, Ramp Soft oder Square Soft; als Name und dünne Liniengrafik |
| Speed | 0,01–20 Hz, logarithmische Reglerskala |
| Strength | 0–100 % Modulationsstärke |
| Phase | 0–360° Start- beziehungsweise Phasenversatz |
| Direction | Negativ, Zentriert oder Positiv |
| Tempo Sync | Gemeinsame Einstellung für LFO und SEQ; Teilungen 32/1, 16/1, 8/1, 4/1, 2/1, 1/1, 1/2, 1/4, 1/8, 1/16 und 1/32 |
| Phase Reset | Bei Seek/Loop den eigenen Phasenzeiger deterministisch zurücksetzen |

**Ramp** ist die fallende Gegenform zum Sägezahn. **Saw Soft** und **Ramp Soft** ersetzen den harten Zyklussprung durch eine Smoothstep-Rundung über die letzten 12 % der Periode: Saw Soft kehrt weich von Voll zu Null zurück, Ramp Soft führt spiegelbildlich weich von Null zu Voll. **Square Soft** rundet beide Rechteckflanken mit einer `tanh`-Kurve ab. **Random** hält pro LFO-Zyklus einen neuen bipolaren Zufallswert; die drei Panels verwenden unabhängige Folgen, und ein Reset startet die jeweilige Folge reproduzierbar von vorn. **Smooth Random** begrenzt die Ziele auf ±30 % um den neutralen Ausgangswert und überblendet auch einen Extremwechsel in etwa 80 ms.

Bei einem 4/4-Takt stehen **2/1, 4/1, 8/1, 16/1 und 32/1** für **2, 4, 8, 16 beziehungsweise 32 Takte** (8, 16, 32, 64 oder 128 Beats). Die GUI schaltet die Teilungen von lang nach kurz um. **3/1 wurde aus dem Auswahlring entfernt**; ältere Projekte mit dieser Teilung bleiben intern lesbar und behalten ihre bisheriges Timing.

**Swing** ist bei **Sync Ein** für LFO und SEQ gemeinsam verfügbar. Die Presets lauten **Off (50:50), 55:45, 60:40, 67:33 und 75:25**. Lange und kurze Intervalle wechseln sich ab, ihre durchschnittliche Dauer bleibt gleich. **60:40** ist ein vielseitiger Hip-Hop-/Boom-Bap-Ausgangpunkt, **55:45** wirkt dezenter und **67:33 bis 75:25** deutlich stärker geshuffelt. Bei Sync Aus ist Swing wirkungslos und in der GUI gedämpft grau.

Cutoff wird multiplikativ moduliert, Resonance und Filter Morph additiv. Alle effektiven Werte werden auf ihre sicheren Bereiche begrenzt. Die Basisparameter bleiben dabei unverändert und lassen sich weiter automatisieren.

In der kompakten Oberfläche stehen die drei LFO-Sektionen nebeneinander. **Cutoff, Resonance und Filter Morph zeigen ihre aktuell modulierten Werte und bewegen sich sichtbar mit dem LFO.** Der helle Strich im Regler markiert den Basiswert. Ziehen und Mausrad verändern weiterhin den Basiswert, nicht den gerade modulierten Momentanwert. Buttons schalten um oder wechseln bei jedem Klick zur nächsten Auswahl; Doppelklick auf einen Regler setzt seinen Standardwert zurück.

## 8-Step-Sequencer

Jedes der drei Panels besitzt im Modus **SEQ** einen eigenen Sequencer mit acht vertikalen Reglern. Die Füllung steigt mit dem eingestellten Wert von 0 bis 100 %; der aktive Schritt ist zusätzlich umrandet und als „Schritt 1“ bis „Schritt 8“ angezeigt.

- **Sync Ein:** Die gemeinsame Division legt die Dauer eines Schritts fest. Dieselbe Sync-Einstellung gilt auch für den LFO-Modus.
- **Sync Aus:** Der gemeinsame Speed-Regler wird zu **Rate** und bestimmt die Schritte pro Sekunde.
- **Modulation:** Ein Step auf 0 % entspricht dem Basiswert. Höhere Werte erhöhen Cutoff um bis zu vier Oktaven, Resonance um bis zu 100 Prozentpunkte und Filter Morph um bis zu zwei Morph-Einheiten. Alle Ergebnisse werden sicher begrenzt.
- **Glide:** Eine Einstellung pro Panel gilt für alle acht Steps und steht in der Zeile neben „8-STEP SEQ“. **Off** schaltet hart, **Slow** überblendet einen vollen Sprung in 400 ms, **Med** in 200 ms und **Fast** in 80 ms.
- **Phase Reset:** Bei aktiviertem Reset springen LFO und Sequencer bei Seek/Loop gemeinsam an ihren Start; im SEQ-Modus ist das Schritt 1.
- **Darstellung:** Bei **LFO Aus** sind alle Panel-Texte gedämpft grau. Bei **SEQ** werden nicht benötigte LFO-Einstellungen grau; die gerade verwendeten Timing-Regler und die Steps bleiben farbig.

Die vertikalen Steps lassen sich durch Ziehen nach oben/unten, Mausrad und Doppelklick auf 0 % bearbeiten. Die gesamte Oberfläche bleibt bei 1040 × 720 Pixeln.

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

Danach REAPER neu starten und **Bandido - Vintage Auto Filter 24dB 4Pole** als Audio-FX in eine Spur laden. Falls das Plug-in nicht erscheint, in den REAPER-Einstellungen den CLAP-Scan beziehungsweise Cache neu ausführen.

## Tests und Entwicklung

Die Tests decken Filtermodi und Morph-Zwischenwerte, alle zehn LFO-Wellenformen einschließlich Ramp, Saw Soft, Ramp Soft und Square Soft, reproduzierbarem Random und begrenztem Smooth Random, alle Richtungen, kurze und lange Tempo-Teilungen, Swing-Intervalle, Sequencer-Schrittwechsel und Wrap, Glide-Zeiten, gemeinsamen Sync, freien Speed, Seek-Reset, effektive Cutoff-/Resonance-/Morph-Modulation, unveränderte Basiswerte, Parametersicherheit, Stereo-Trennung, exaktem **Drive-0-Bypass**, dem eigenen asymmetrischen **Filter Drive** und seiner hörbaren Sättigung auch ohne Resonance, **Input-Gain-Verstärkung und -Absenkung vor dem Filter**, **Volume-Out-Verstärkung und -Absenkung hinter dem Filter**, Peak-Meter und deren Abfall, CLAP-Metadaten, Textkonvertierung, Automation-Wiederholung, Mono-/Stereo-Verarbeitung sowie aktuelle und ältere Projekt-Stände ab. Das aktuelle Projektformat ist Version 11 mit 63 Parametern; Versionen 1–10 bleiben ladbar. Der entfernte Slope-Parameter wird beim Laden ignoriert; das Filter arbeitet immer mit **24dB 4Pole**. Der entfernte Drive-Mode-Parameter aus Version 9 wird ebenfalls ignoriert.

Unter Linux ist die Oberfläche nur ein Stub; der Windows-Build enthält die echte Win32-Oberfläche. GitHub Actions prüft Builds und Tests mit MSVC unter Windows und GNU C++ unter Linux.

Ein offizieller `clap-validator`-Lauf wurde nicht durchgeführt. Der neue 24dB-4Pole-/GUI-Stand ist vor der produktiven Nutzung praktisch in REAPER zu testen; die automatisierten Tests ersetzen diesen Praxis-Test nicht.

## Lizenzen

Der eigene Bandido-Code einschließlich der eigens für dieses Projekt entwickelten Filter-Drive-Kennlinie steht unter der **MIT-Lizenz**. Der vollständige Text steht in `LICENSE.txt`. Andere dürfen den Code unter den MIT-Bedingungen nutzen, verändern, verbreiten und kommerziell verwenden.

Die Lizenzhinweise für [OpenLadderFilter](https://github.com/DaanKS/OpenLadderFilter) und das [CLAP SDK](https://github.com/free-audio/clap) stehen weiterhin in `THIRD_PARTY_NOTICES.md`, `OPENLADDER-LICENSE.txt` und `CLAP-LICENSE.txt`. Diese Drittanbieter-Lizenzen bleiben von der eigenen Projektlizenz unberührt.
