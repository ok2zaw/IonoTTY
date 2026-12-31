# IonoTTY by OK2ZAW: Anleitung

Programmversion 1.4.0. Die Anleitung beschreibt, was IonoTTY kann und wie
man es mit Logger und Funkgerät verbindet. Am Ende zeigt sie, wie die
Kommunikation mit den DXLog-Fenstern und mit der EasyFSK/TinyFSK-Box
aussieht.

Andere Sprachen: [Čeština](NAVOD.md) · [English](GUIDE.md)

**Neu in 1.4.0:**

- **Wasserfall und Spektrum in DXLog** (Kapitel 6.4): Das neue Fenster
  *IonoTTY waterfall* zeigt das Spektrum von IonoTTY direkt in DXLog.
  Schalter in Settings → DXLog waterfall (Standard ein, UDP-Port 52064).
- **DXLog-Textfenster 1.6.0**: Die Farbe des eigenen gesendeten Textes ist
  im Rechtsklick-Menü wählbar.
- Das Windows-Paket enthält auch die DXLog-Fenster (Ordner `DXLog`).

**Neu in 1.3.0:**

- **FSK-Senden über microHAM** (Settings → Transmit via → microHAM (FSK),
  Kapitel 6.9): FSK und PTT über den virtuellen Port des microHAM Routers.
  Nach einem Patch von Vasilis SV1DPJ.
- **Der Logger bekommt den gesendeten Text zurück**, Zeichen für Zeichen wie
  von MMTTY. Auch Fenster C und sein DXLog-Fenster zeigen ihn sofort.
- **Ein Makro während des PTT-Nachlaufs** setzt die laufende Sendung fort.
  Über TCI und Soundkarte ging es bisher verloren, und der Logger wartete
  bis Esc.
- **Der PTT-Nachlauf gilt auch nach Stop / Esc** (TCI und Soundkarte): Die
  Töne enden sofort, PTT bleibt für die eingestellte Zeit in Stille an. Der
  Rest des abgebrochenen Textes geht nicht mehr am Anfang der nächsten
  Sendung hinaus.
- **Settings**: Receive from steht an erster Stelle; Felder, die der
  gewählte Ein- oder Ausgang nicht benutzt, sind ausgegraut.

**Neu in 1.2.3:**

- **Mark 915 Hz** (Elecraft K3) in der Preset-Liste.
- Das Fenster **WinKeyer…** hat auch die Felder **PTT lead / tail**
  (dieselben Werte wie in Settings) und erklärt USOS (Senden) gegenüber
  UOS (Empfang).
- Kapitel 6.8 verweist für die Verdrahtung auf das K1EL-Handbuch.

**Neu in 1.2.1:**

- **Der Eingang wird unter 300 Hz abgeschnitten** (Decode → Cut the input
  below 300 Hz, standardmäßig an): Brummen und Rumpeln unter dem Sprachband
  stören weder Spektrum noch Decoder.
- **Sauberere Abtastratenwandlung** für Soundkarte, TCI und WAV: starke
  Stationen hinterlassen keine Geistersignale mehr im Spektrum.
- **TCI bleibt verbunden**, wenn andere Einstellungen geändert werden, und
  trennt sich ordentlich. Das abrupte Trennen und Neuverbinden konnte
  ExpertSDR2 zum Absturz bringen.
- Wird TCI nur zum Senden benutzt, meldet das Protokoll keine stille
  RX-Audio mehr.
- Behoben: die Taste **Sound card…** in Settings öffnete das Fenster
  WinKeyer.

**Neu in 1.2.0:**

- **FSK-Senden über einen WinKeyer 3.1** (Settings → Transmit via →
  WinKeyer 3.1 (FSK), Fenster WinKeyer…): ein K1EL WinKeyer mit Firmware
  3.1 oder neuer tastet FSK und PTT selbst, IonoTTY schickt ihm den Text.
  Diddle, Stoppbits, Reverse, FSKMAP, USOS; gesendete Zeichen kommen als
  Echo zurück, Stop / Esc bricht sofort ab (Kapitel 6.8). Das Portfeld
  heißt jetzt **Box port (FSK)** und gilt für die EasyFSK-Box und den
  WinKeyer.

**Neu in 1.1.0:**

- **AFSK über die Soundkarte** (Settings → Transmit via → Sound card
  (AFSK), Fenster Sound card…): Ausgabegerät und Kanal, Pegel, Tune, PTT
  über COM RTS / DTR, VOX / Logger oder eine EasyFSK-Box als PTT- und
  PA-Sequenzer, dazu **Using VAC** für ein virtuelles Kabel zum SDR
  (Kapitel 6.7).
- **Vor- und Nachlauf als Stille mit PTT** (TCI und Soundkarte): kein
  Träger vor oder nach dem Text, mindestens 30 ms. Stop / Esc schneidet die
  Töne sofort ab, PTT fällt erst nach dem Ausspielen des Puffers; über TCI
  geht TRX erst aus, wenn der Puffer des SDR ausgespielt ist, damit kein
  Textrest in die nächste Sendung rutscht.
- **Das eigene Signal in Spektrum und Wasserfall** beim Senden (View →
  Show the TX signal in spectrum and waterfall, standardmäßig an): TCI,
  Soundkarte und EasyFSK, mit eigener Skala (10 dB/Teilung); danach kommt
  die Empfangs-AGC zurück.

**Neu in 1.0.1:**

- **Decoder C schreibt schneller**: der Text kommt etwa 1 s statt 1,5 s
  verzögert. Die Genauigkeit auf den Testaufnahmen ist fast gleich, die
  CPU-Last etwa 15 % eines Kerns statt 8 % (C: low CPU bleibt bei 2 %).

**Neu in 1.0.0:**

- **Decoder C liest Rufzeichen mit der Rufzeichenliste** (Decode → C: read
  calls with the callsign list, standardmäßig an): auf Contest-Aufnahmen
  4–13 % mehr richtig gelesene Rufzeichen und 17–36 % weniger falsche.
- **Stereo RX**: zwei Antennen am linken und rechten Kanal eines Funkgeräts
  (Settings → Stereo RX…, siehe Kapitel zum Menü Settings), mit LED-Balken
  für SNR und Gewinn.
- **Gold-Thema** (standardmäßig an) im hellen und dunklen Modus und
  **Wasserfall-Farben** (View → Waterfall colours).

**Neu in 0.13.0** (Einzelheiten in Kapitel 6.5):

- **Einstellungen der EasyFSK-Box** (Settings → EasyFSK…): FSK-Polarität
  und die PTT- und PA-Zeiten (lead / tail) und was die Box meldet.

**Neu in 0.12.0** (Einzelheiten im Kapitel zum Menü View):

- **Spektrum in LSB / DIGL** wird wie das Panorama des Funkgeräts gedreht
  (View → Spectrum direction; Auto nach dem TCI-Modus oder von Hand).
- **HF-Frequenzen** unter der Audioskala (View → RF frequencies under the
  audio scale), VFO und Modus über TCI.
- Die Versionsnummer steht in der Titelleiste des Fensters.
- Das Färben der Buchstaben nach Sicherheit lässt sich abschalten (View →
  Colour letters by confidence).

**Neu in 0.11.0** (Einzelheiten in Kapitel 3 und 4):

- **Dark mode** (dunkle Farben) und **Always on top** (immer im
  Vordergrund), in Settings und im Menü View.
- Die **XY-Anzeige** wird wie ein Oszilloskop-Schirm gezeichnet.
- **Größe der Bereiche**: Teiler unter dem Spektrum und zwischen den
  Decoderfenstern, View → Reset pane sizes.
- **Mark-Presets** 915 (Elecraft K3) / 1275 / 1615 / 2125 oder eigener Wert in Settings.
- Taste **HAM** stellt das Preset wieder her (in der Controls bar oder am
  ersten Decoderfenster).
- **View → Click in spectrum tunes** schaltet das Abstimmen per Klick ab.
- Die **Controls bar** hat farbige Tasten statt Kontrollkästchen.
- **Pause** in jedem Decoderfenster: der Text hält an und wird bei Play
  nachgeschrieben.

## 1. Was ist IonoTTY

IonoTTY ist ein RTTY-Decoder und -Terminal für Windows. Nach außen verhält
es sich wie **MMTTY**, daher können Contest-Logger (N1MM Logger+, DXLog) es
anstelle von MMTTY starten und steuern. Zusätzlich bietet es:

- drei Decoder gleichzeitig (C: DeepRTTY, A: ML, B: ATC + Bayes),
- FSK-Senden über die Boxen **EasyFSK, EasyFSK PLUS und TinyFSK** oder
  AFSK über **TCI** (ExpertSDR) oder eine **Soundkarte** (PTT über RTS/DTR,
  VOX, den Logger oder eine EasyFSK-Box),
- Empfang von der Soundkarte oder über TCI,
- Senden des Textes in ein eigenes Fenster **„Ext RTTY decoder“ in DXLog**
  (UDP).

Die Decoder basieren auf dem Projekt IonoSpotter von Dan OK1HRA
(https://ok1hra.github.io/ionospotter/). Das neuronale Netz DeepRTTY stammt
von e04. Die Lizenz ist GPL-3.0-or-later, die Netzgewichte stehen unter MIT
(Datei `deeprtty.NOTICE`).

## 2. Installation

1. `ionotty-X.Y.Z-win64.zip` in einen eigenen Ordner entpacken, z. B.
   `C:\IonoTTY\`.
2. `ionotty.exe` starten. Es wird nichts installiert, zusätzliche
   Bibliotheken sind nicht nötig.
3. Die Einstellungen werden in `ionotty.ini` neben der EXE gespeichert. Das
   gilt auch, wenn die EXE umbenannt wird (z. B. in `mmtty.exe` für DXLog).
4. Beim ersten Start fragt IonoTTY, ob die Rufzeichendatenbanken
   (MASTER.SCP und cty.dat) für Rufzeichenvorschläge heruntergeladen werden
   sollen. Die Dateien liegen neben der EXE. Welche Datenbanken genutzt
   werden, stellt man unter **Settings → Callsign databases…** ein
   (Kapitel 4).

Für SO2R zwei Kopien aus verschiedenen Ordnern starten: eine mit dem Kanal
Left und die andere mit dem Kanal Right.

## 3. Hauptfenster

**Breites Fenster:** Spektrum mit Wasserfall (View → Span 700 Hz), XY
rechts und die drei Decoderfenster nebeneinander. Der Text stammt aus einer
über TCI empfangenen Testaufnahme.

![IonoTTY, breites Fenster](docs/okno-siroke.png)

**Schmales Fenster:** dasselbe Fenster schmal und hoch, zum Beispiel neben
dem Logger. Die Decoderfenster liegen untereinander und das Spektrum wird
kleiner.

<img src="docs/okno-uzke.png" alt="IonoTTY, schmales Fenster" width="300">

**Dunkler Modus** (Settings → Dark mode, seit 0.11.0):

![IonoTTY, dunkler Modus](docs/okno-tmave.png)

Von oben nach unten:

- **Menü**: File, View, Decode, Settings, Help.
- **Spektrum** mit markiertem Mark (M) und Space (S). **Ein Klick auf ein
  Signal** setzt die Mitte des Paares (abschaltbar mit View → Click in
  spectrum tunes). Rechts oben steht die Skala (z. B.
  „AGC 2 dB/div“).
- **XY-Anzeige** rechts neben dem Spektrum, wie in MMTTY. Ein abgestimmtes
  Signal zeichnet ein Kreuz „+“, Verstimmung verkürzt die Arme. Seit 0.11.0
  wie ein Oszilloskop-Schirm gezeichnet: eine glatte, kantengeglättete
  Spur, die etwa 0,25 s nachleuchtet. Formen, denen die Spur ständig folgt,
  leuchten hell, Rauschen bleibt ein schwacher Schleier.
- **Wasserfall** unter dem Spektrum (View → Waterfall).
- **Decoderfenster** in der Reihenfolge C, A, B. Über jedem stehen eine
  Beschriftung und die Tasten **Pause** (zwei senkrechte Striche), **A−** / **A+** (Schriftgröße)
  und **Clear** (löscht dieses Fenster). **Pause** (seit 0.11.0): der Text
  im Fenster hält an, damit Sie in Ruhe etwas suchen können, und die Taste
  wird orange mit ▶. Die Dekodierung läuft in einen Puffer weiter, zum
  Logger und per UDP geht der Text normal. Ein Klick auf ▶ schreibt den
  gehaltenen Text aus, und das Fenster läuft weiter.
- **HAM** stellt den Mark aus Settings (Preset), Shift 170 und 45,45 Bd
  wieder her und hebt ein Verstimmen per Klick ins Spektrum auf (seit
  0.11.0). Es ist die erste Taste der Controls bar; ist die Leiste
  ausgeblendet, sitzt es am ersten Decoderfenster.
- **Fenstertitel** zeigt den Status: COPY, SNR, AFC usw.

Das Fenster lässt sich bis auf 300 × 200 Pixel verkleinern. Im schmalen
Fenster liegen die Decoder untereinander.

**Größe der Bereiche** (seit 0.11.0): Zwischen Spektrum und Decodern sowie
zwischen den Decoderfenstern liegt ein Teiler (zwei kurze Striche). Mit der
Maus greifen und ziehen: unter dem Spektrum ändert er die Höhe des Spektrums
(mit und ohne Wasserfall getrennt), zwischen den Decodern die Höhe
(untereinander) bzw. Breite (nebeneinander) der beiden Fenster. Die Größen
werden in `ionotty.ini` gespeichert. Ein Doppelklick auf den Teiler stellt
die automatische Größe wieder her, View → Reset pane sizes alle auf einmal.

Die Farbe eines Zeichens zeigt, wie sicher der Decoder ist: Schwarz ist ein
sicheres Zeichen, Grau ein unsicheres. **Ein blaues Rufzeichen in Klammern**
(z. B. `(OK2ZAW)`) ist ein Vorschlag aus den zusammengeführten Rufzeichendatenbanken (MASTER.SCP, LoTW, Call history). Gesendeter Text
erscheint in allen Fenstern (A, B und C) braun; im Fenster C kurz nach dem Ende der Sendung, wenn C
fertig geschrieben hat, was es davor gehört hat. Er geht auch an die DXLog-Fenster (ab 1.5.0), in eigener Farbe.

**Ein Doppelklick auf ein Rufzeichen** in einem beliebigen Fenster schickt
es an das DXLog-Fenster (`CALL|…`, siehe Kapitel 8).

## 4. Menüs und Funktionen

### File
- **Exit**: beendet das Programm (die Einstellungen werden gespeichert).

### View
- **Waterfall**: Wasserfall unter dem Spektrum.
- **Span**: Breite des Spektrums. Das ganze Band 0–3000 Hz oder 250, 350,
  400, 500, 600, 700 bzw. 1000 Hz, zentriert zwischen Mark und Space. Bei
  schmaleren Breiten läuft eine feinere „Zoom“-FFT (1,3–2,7 Hz pro Bin).
- **Auto AGC**: Skala des Spektrums nach Rauschen und stärkstem Signal
  (1, 2, 3, 5, 10 oder 20 dB pro Teilung), damit schwache Signale sichtbar
  sind. Ohne AGC fest 10 dB pro Teilung.
- **Spectrum**: blendet das Spektrum aus (nur die Textfenster bleiben).
- **TX bar**: Zeile für manuelles Senden: Text, **Send**, **Stop** und
  Status.
- **Controls bar**: Zeile mit HAM, AFC, Rev, UOS, SQ, WF, SCP und der
  Auswahl Logger. Die Schalter sind farbige Tasten: eingeschaltet gefüllt,
  ausgeschaltet grau (seit 0.11.0). Ist die Leiste ausgeblendet, liegen
  diese Elemente im Fenster Settings.
- **Reset pane sizes**: Höhe des Spektrums und Größen der Decoderfenster
  wieder automatisch (seit 0.11.0).
- **Click in spectrum tunes**: ein Klick ins Spektrum ändert die Frequenz.
  Ausgeschaltet zeigt das Spektrum nur an und lässt sich nicht versehentlich
  verstimmen (seit 0.11.0).
- **Cut the input below 300 Hz** (Menü Decode, standardmäßig an): Brummen,
  Rumpeln und Gleichspannungssprünge unter 300 Hz werden vor den Decodern
  und dem Spektrum entfernt. `low_cut=250` in `ionotty.ini` setzt eine
  andere Grenze (0 = aus). Bei tiefen Tönen sinkt die Grenze von selbst.
- **Show the TX signal in spectrum and waterfall** (standardmäßig an):
  beim Senden zeigen Spektrum, Wasserfall, Zoom und XY das gesendete Signal
  statt des (meist stummen) Empfangs; oben rechts steht „TX signal“. Bei TCI
  und Soundkarte (AFSK, auch Tune) ist es genau der ausgegebene Ton. Bei der
  EasyFSK-Box, die FSK selbst tastet, moduliert IonoTTY denselben Text nur
  für die Anzeige mit (nach dem PA- + PTT-Vorlauf der Box). Skala und
  Rauschboden bleiben wie beim Empfang.
- **Spectrum direction**: in LSB / DIGL ist der Ton des Funkgeräts
  gegenüber HF gespiegelt (höher im Band = tieferer Ton). **Auto**
  (Standard) dreht Spektrum und Wasserfall, wenn TCI LSB oder DIGL meldet,
  so dass sie wie das Panorama des Funkgeräts aussehen; oben rechts steht
  dann „LSB mirrored“. Mit Soundkarte ohne TCI **Mirrored** von Hand wählen;
  **Normal** ist 0–3 kHz von links nach rechts. Die Skala bleibt in Audio-Hz;
  das Dekodieren ändert sich nicht.
- **RF frequencies under the audio scale (TCI)**: fügt unter den Audio-Hz
  eine grüne Zeile mit der echten Frequenz in kHz hinzu (VFO − Ton in
  LSB/DIGL, VFO + Ton in USB/DIGU). VFO und Modus kommen über TCI; ohne TCI
  bleibt die Zeile weg.
- **Colour letters by confidence**: empfangene Buchstaben nach Sicherheit
  gefärbt (schwarz sicher, orange, rot, grau geraten). Aus ist aller Text
  schwarz (im dunklen Modus hell); gilt für neu empfangenen Text.
- **Clear text**: löscht alle Fenster.
- **Always on top**: das IonoTTY-Fenster bleibt immer im Vordergrund
  (wie in Settings).
- **Dark mode**: dunkle Farben (wie in Settings).
- **Gold theme**: goldene Farben (Knöpfe, Schalter, Spektrum, Wasserfall) im
  hellen und dunklen Modus; aus = die ursprünglichen blauen Farben. Wie in
  Settings.
- **Waterfall colours**: Farben des Wasserfalls: wie das Thema, Classic
  (blau), Gold, Grey, Inferno, Viridis, Green phosphor, Ocean.

### Decode
- **C: DeepRTTY (neural)**: neuronales Netz. Liest schwache und gestörte
  Signale am besten, kann aber nur 45,45 Bd / 170 Hz, und der Text kommt
  etwa 1 s verzögert.
- **A: ML decoder**: stark bei Rauschen, QRM und langsamem Fading.
- **B: ATC + Bayes decoder**: stark bei Flutter und Mehrwegeausbreitung.
- **C: low CPU**: C rechnet seltener. Die Verzögerung beträgt etwa 4 s, die
  CPU-Last etwa 2 % statt 15 %. Geeignet für schwächere PCs. Kommt C auf
  Ihrem PC nicht hinterher, erscheint eine Warnung im Log unter Settings.
- **C: read calls with the callsign list** (standardmäßig an): liest C ein
  Wort, das wie ein Rufzeichen aussieht, aber nicht in der Rufzeichenliste
  (MASTER.SCP, Call-History) steht und auf dem Kanal noch nicht zweimal kam,
  vergleicht es dieses mit ähnlichen Rufzeichen (höchstens 2 Zeichen
  anders). Bewertet das Netz nach seinen eigenen Wahrscheinlichkeiten ein
  Rufzeichen aus der Liste fast so hoch wie das Gelesene, wird das
  Rufzeichen aus der Liste ausgegeben. Klar gelesenen Text überstimmt die
  Liste nie. Auf Contest-Aufnahmen: 4–13 % mehr richtig gelesene
  Rufzeichen, 17–36 % weniger falsche.

Ein ausgeschalteter Decoder verschwindet mitsamt seinem Fenster.

### Settings → Audio, TCI, TX…

| Element | Bedeutung |
|---|---|
| Receive from | Sound card oder TCI |
| Audio input | Soundkarte für den Empfang; bei TCI ausgegraut |
| Channel | L+R, Left, Right (SO2R) oder Stereo RX (zwei Antennen, siehe unten); bei TCI ausgegraut |
| Transmit via | Off (nur Empfang), TCI (AFSK), EasyFSK / TinyFSK oder Sound card (AFSK). Die Taste **Sound card…** öffnet die AFSK-Einstellungen (Abschnitt 6.7) |
| Box port (FSK) | COM-Port der EasyFSK-Box oder des WinKeyers, oder der FSK-Port des microHAM Routers |
| TCI server | Adresse und Port, Standard `localhost:40001` |
| TCI log >> | öffnet das Diagnose-Log (TCI, DXLog UDP, Warnungen von Decoder C) mit den Tasten Reconnect, Copy und Clear |
| PTT lead / tail ms | AFSK (TCI und Soundkarte): Stille mit PTT vor dem ersten und nach dem letzten Ton. Das Funkgerät schaltet um und beruhigt sich ohne HF; kein Träger vor oder nach dem Text (Standard 150 / 50 ms, mindestens 30 ms) |
| Mark / shift / baud, HAM | Mark ist das Preset: 915, 1275, 1615 oder 2125 wählen oder eigenen Wert eingeben. HAM (auch die Taste HAM am ersten Decoderfenster) setzt Preset / 170 / 45,45 |
| DXLog UDP | Send text (ein/aus), IP-Adresse und Port des DXLog-Fensters |
| Per decoder UDP | C, A, B: jeder Decoder sendet seinen eigenen Text an seinen eigenen Port (Standard 52061, 52062, 52063, aus) |
| DXLog waterfall | sendet das Spektrum an das Fenster „IonoTTY waterfall“ in DXLog (Abschnitt 6.4), an die Adresse von DXLog UDP und einen eigenen Port (Standard 52064, ein) |
| AFC, Rev, UOS, SQ, WF | liegen hier, wenn die Controls bar ausgeblendet ist |
| SCP, -> logger, Get DB | Rufzeichenvorschläge ein/aus; „-> logger“ schickt sie auch an den Logger; Get DB lädt die eingeschalteten Datenbanken |
| Logger: A / B / C / A+C / B+C | aus welchem Fenster der Text an den Logger geht |
| Always on top | das IonoTTY-Fenster bleibt im Vordergrund, nichts verdeckt es (seit 0.11.0) |
| Dark mode | dunkle Farben: Hauptfenster, Textfenster, Settings, Datenbanken, About. Schaltet sofort um. Titelleiste und Menüs werden unter Windows 10 (ab 1903) und 11 dunkel (seit 0.11.0) |
| Gold theme | goldene Farben im hellen und dunklen Modus (seit 1.0.0, standardmäßig an) |

Kurze Erklärung der Schalter:

- **AFC**: zieht ein Signal bis ±60 Hz von der eingestellten Frequenz nach.
- **Rev**: vertauscht Mark und Space. IonoTTY erkennt die Polarität aber
  auch selbst.
- **UOS**: schaltet nach einem Leerzeichen auf Buchstaben zurück.
- **SQ**: Squelch wie in MMTTY. Den Pegel stellt der Logger ein.

### Settings → Callsign databases… (seit 0.10.0)

Woher die blauen Rufzeichenvorschläge `(CALL)` kommen. Jede Quelle lässt sich
einzeln einschalten, die eingeschalteten Listen werden zu einer
zusammengeführt.

<img src="docs/databaze.png" alt="Fenster Callsign databases" width="460">

| Quelle | Was sie tut | Woher |
|---|---|---|
| **MASTER.SCP** | Rufzeichen aus Contest-Logs der letzten 2 Jahre (etwa 50 000) | supercheckpartial.com, neue Version 2× pro Woche |
| **cty.dat** | Präfixprüfung: Kann das gelesene Wort überhaupt ein Rufzeichen sein (Form und existierendes Präfix)? Wenn ja, „korrigiert“ IonoTTY es vorsichtiger, denn es kann eine echte Station sein, die in den Listen fehlt | country-files.com (AD1C) |
| **LoTW users** | ARRL-LoTW-Nutzer, die in den letzten N Tagen QSOs hochgeladen haben (Standard 730). Große Liste auch mit Nicht-Contestern, daher geringeres Gewicht als SCP | lotw.arrl.org, wöchentlich |
| **Call history** | Datei für einen bestimmten Contest im N1MM-Format (z. B. `CQWWRTTY.txt`), Auswahl mit **Browse…** | N1MM+-Webseite → Downloads → Call History Files |

- **Download** lädt eine Datei, **Download all enabled** alle eingeschalteten.
  Die Dateien liegen neben der EXE (`MASTER.SCP`, `cty.dat`,
  `lotw-user-activity.csv`). Schlägt ein Download fehl, bleibt die alte Datei.
- **At start, offer to download files older than N days**: beim Start fragt
  IonoTTY, ob eingeschaltete Dateien, die fehlen oder älter als N Tage sind
  (Standard 7), heruntergeladen werden sollen.
- Unter jeder Quelle: Anzahl gelesener Rufzeichen und Dateidatum, unten die
  Gesamtzahl nach dem Zusammenführen.
- **Settings → Download callsign databases** und die Taste **Get DB** laden
  alle eingeschalteten Quellen.
- Standard: MASTER.SCP und cty.dat ein, LoTW und Call history aus.

### Settings → Stereo RX (two antennas)…

Zwei Antennen an zwei Empfängern **mit gemeinsamem Takt** (ein Oszillator,
z. B. TRX‑DUO / Red Pitaya mit zwei ADCs): Antenne A im linken Kanal, B im
rechten. IonoTTY kombiniert sie vor den Decodern mit einem komplexen Gewicht
je Antenne, sodass die Decoder A, B und C und das Spektrum ein besseres
Signal bekommen. Das Verfahren stammt aus der Zwei-Antennen-Phasung von
IonoSpotter (OK1HRA).

<img src="docs/stereo-rx.png" alt="Das Fenster Stereo RX" width="680">

- Eingeschaltet wird es unter **Settings → Channel: Stereo RX** (oder mit dem
  Häkchen im Fenster). Funktioniert mit der Soundkarte und mit TCI, solange
  linker und rechter Kanal die beiden Antennen tragen.
- **Mode**:
  - **Auto** (empfohlen): addiert beide Antennen für das beste SNR (MRC) und
    setzt eine Nullstelle, wenn das Rauschen auf beiden eine kohärente
    Quelle ist (lokale Störung). Nie schlechter als die bessere Antenne.
  - **MRC**: nur addieren, nie eine Nullstelle.
  - **Null a signal**: unterdrückt das Signal auf der angegebenen Frequenz
    (Breite in Hz); am einfachsten per **Rechtsklick im Spektrum** → *null
    the signal at …*. Das unterdrückte Signal ist im Spektrum rot markiert.
  - **Manual**: Schieberegler für die Phase von B gegen A und das
    Verhältnis B / A, wie ein analoger Phaser. Ein Schieberegler schaltet auf
    Manual.
  - **A + B**, **Antenna A only**, **Antenna B only**: zum Vergleich.
  - **Null the stronger station on the pair**: sitzt eine stärkere Station
    aus einer anderen Richtung auf unserer Frequenz, wird sie unterdrückt
    und die schwächere bleibt (auch im Rechtsklickmenü des Spektrums).
- Anzeigen: SNR auf A, auf B und am Ausgang, Gewinn gegenüber der besseren
  Antenne, was gerade verwendet wird (beide / A / B), Kohärenz des Rauschens
  und das Gewicht von B gegen A, auch als Pfeil (Zeiger). Die Statuszeile
  zeigt den Gewinn ebenfalls.
- **LED-Balken** SNR A, SNR B, SNR out und Gain: SNR −6 bis +42 dB in
  2-dB-Schritten (rot unter 6 dB, gelb 6–12 dB, grün über 12 dB); Gain −6
  bis +12 dB ab der weißen 0-dB-Marke (grün nach rechts = Kombinieren hilft,
  rot nach links). Ein Segment hält die Spitze 2 s. SNR out und Gain
  leuchten nur, solange eine Station auf dem Paar ist.
- **Hold weight** übernimmt das aktuelle Gewicht in den manuellen Modus.
- **Averaging**: Zeitkonstante der Schätzungen (Standard 1 s).
- Zwei getrennte Soundkarten haben je einen eigenen Takt, die Phase zwischen
  ihnen dreht sich; Auto erkennt das und bleibt auf der besseren Antenne.
  Ein Stereo-Eingang ist am besten.
- Die Einstellungen stehen in `ionotty.ini` (`div_mode`, `div_phase`,
  `div_ratio`, `div_null_hz`, `div_null_bw`, `div_tc`). Details und
  Messungen: `docs/STEREO-RX.md`.

### Help
- **About**: Version, (anklickbare) Links und Kontakt.

## 5. Auswahl „Logger“: welcher Text hinausgeht

Derselbe Text geht über die MMTTY-Schnittstelle an den Logger und über UDP
an das DXLog-Fenster.

- **C** (Standard, seit 0.9.0 auch für ältere Einstellungen): Text von DeepRTTY. Er
  kommt flüssig, alle halbe Sekunde ein paar Zeichen.
- **A** oder **B**: Text des jeweiligen Decoders, Zeichen für Zeichen.
- **A+C**, **B+C**: Live-Text von A (B), zwischen dessen Wörtern Wörter aus
  C in einer eigenen Zeile eingefügt werden. Schweigt der Live-Decoder
  länger als 1 s, fließt der Text von C direkt.

Kann C nicht laufen (ausgeschaltet oder andere Einstellung als 45,45 Bd /
170 Hz), bekommt der Logger statt C den Text von A.

**Ausgabe jedes Decoders (seit 0.9.0):** unter Settings → **Per decoder
UDP** kann jeder Decoder seinen eigenen Text an einen eigenen UDP-Port
senden, unabhängig von der Logger-Auswahl. An jeden Port lässt sich ein
weiteres Fenster anschließen, typischerweise ein weiteres Fenster „Ext RTTY
decoder“ in DXLog. Das Format ist dasselbe wie beim Hauptausgang
(`HELLO|IonoTTY 0.9.0 C`, `TXT|…`, `CALL|…`, `CLR|`), die IP-Adresse ist
dieselbe wie bei DXLog UDP. Standard-Ports: C 52061, A 52062, B 52063.

> [!TIP]
> Für flüssigen Text wählen Sie **C**. A+C ist sinnvoll, wenn Sie den
> schnellen Decoder A und zugleich die genauere Mitschrift von C sehen
> möchten.

## 6. Anschlussmöglichkeiten

### 6.1 Nur Empfang, ohne Logger
Der Ton vom Funkgerät geht in die Soundkarte, IonoTTY wird allein
gestartet und der dekodierte Text in seinen Fenstern gelesen. Manuelles
Senden geht über View → TX bar.

### 6.2 N1MM Logger+ (anstelle von MMTTY)
1. *Config > Configure Ports, Mode Control, Winkey, etc.*, Reiter
   *Digital Modes*: als MMTTY-Pfad `C:\IonoTTY\ionotty.exe` eintragen.
2. *Window > Digital Interface*, dort *Interface > MMTTY*.
3. N1MM startet IonoTTY und steuert es: setzt Mark/Space/Geschwindigkeit
   und erhält Text, Spektrum und Signalpegel. N1MM-Makros senden über
   IonoTTY.

![IonoTTY als Decoder von N1MM Logger+ (links IonoTTY, rechts die N1MM-Fenster)](docs/n1mm.png)

### 6.3 DXLog (anstelle von MMTTY)
1. **`ionotty.exe` in `mmtty.exe` umbenennen.** Sonst verwendet DXLog es
   nicht als Hauptdecoder.
2. *Options > RTTY Configuration*: als Decoder MMTTY wählen und den Pfad zu
   `mmtty.exe` eintragen.
3. Das Decoderfenster über das Menü *Windows* öffnen.

![IonoTTY mit DXLog: oben IonoTTY und GRITTY, unten die DXLog-Fenster einschließlich „Ext RTTY decoder (IonoTTY)“](docs/dxlog.png)

### 6.4 DXLog + Fenster „Ext RTTY decoder“ (UDP)
Dieses Fenster (eine Custom-Form-DLL aus dem Ordner `DXlog/` im Repository)
zeigt den Text von IonoTTY, und ein Klick auf ein Rufzeichen übernimmt es
in die Eingabezeile des Logs.

1. Die DLL nach `DXlog/docs/INSTALL.md` installieren.
2. In DXLog *Custom → Ext RTTY decoder* öffnen.
3. In IonoTTY: Settings → DXLog UDP → **Send text** ein, IP `127.0.0.1`,
   Port `52060`.
4. Der Port muss mit dem in `%APPDATA%\DXLog.net\ExtDecoder.ini`
   übereinstimmen (`port=52060`). Für DXLog auf einem anderen PC dessen
   IP-Adresse eintragen.

Ein Rechtsklick auf ein Rufzeichen, das nicht in MASTER.SCP steht, bietet
oben im Menü ähnliche Rufzeichen aus MASTER.SCP an; das gewählte wird in die
Eingabezeile des Logs übernommen.

**Wasserfall und Spektrum in DXLog:** ein eigenes Fenster aus einer eigenen
DLL (`DXLogExtWaterfall.dll`), in DXLog *Custom → IonoTTY waterfall*. Es
zeigt denselben Bereich wie das Spektrum in IonoTTY, mit den Marken für Mark
und Space, und beim Senden das eigene Signal. Rechtsklick: Wasserfall,
Spektrum oder beides, Farben, Helligkeit, Kontrast, Bildrate (über
Remotedesktop eine langsamere wählen) und UDP-Port. Das Mausrad ändert die
Helligkeit, Strg + Mausrad den Kontrast; die Skala zwischen Spektrum und
Wasserfall lässt sich mit der Maus verschieben. In IonoTTY muss Settings →
DXLog waterfall → **Send spectrum** eingeschaltet sein.

<img src="docs/dxlog-spektrum.png" alt="Fenster IonoTTY waterfall in DXLog: das eigene Signal beim Senden" width="427">

<img src="docs/dxlog-call.png" alt="Fenster Ext RTTY decoder: Rufzeichen-Vorschläge nach Rechtsklick auf ein Rufzeichen" width="460">

Dieses Fenster lässt sich neben dem DXLog-Hauptdecoder oder auch ohne ihn
verwenden.

Um in DXLog den Text jedes Decoders getrennt zu sehen, in IonoTTY **Per
decoder UDP** einschalten (C 52061, A 52062, B 52063) und an jeden Port ein
eigenes Fenster anschließen.

### 6.5 FSK-Senden über EasyFSK / TinyFSK / EasyFSK PLUS
1. Die Box über USB anschließen. Sie tastet FSK und PTT des Funkgeräts
   selbst.
2. Settings → Transmit via: **EasyFSK / TinyFSK**, Box port (FSK): ihr
   COM-Port.
3. Der Logger darf diesen COM-Port nicht geöffnet haben (weder CAT noch
   PTT).
4. Der Logger sendet wie mit MMTTY. IonoTTY schickt den Text an die Box,
   und die Box erledigt Baudot, Timing, FSK, PTT und die PA-Sequenzsteuerung
   selbst.
5. Der Knopf **EasyFSK…** neben dem Port (oder Settings → EasyFSK box…)
   öffnet die Einstellungen der Box: FSK-Polarität (Mark = HIGH / LOW) und
   die Zeiten PTT lead / tail und PA lead / tail in ms. Oben steht, was die
   Box gerade meldet (Firmware-Version, Geschwindigkeit, Polarität,
   Zeiten). **Read from box** übernimmt die Werte der Box in die Felder,
   **Write to box** speichert sie und schickt sie an die Box. Ein leeres
   Feld lässt den Wert der Box unverändert. Die Box hält die Werte im
   EEPROM; meldet sich eine Box mit anderen Werten, setzt IonoTTY sie
   erneut. Die Geschwindigkeit folgt der RTTY-Geschwindigkeit
   (45,45 / 50 / 75 Bd). PTT-/PA-Zeiten braucht Firmware 2.2.0 oder neuer.

### 6.6 SDR über TCI (ExpertSDR2/3 und andere)
1. Im SDR den TCI-Server einschalten (Standardport 40001).
2. Settings → Receive from: **TCI** (Ton vom SDR statt von der Soundkarte)
   und/oder Transmit via: **TCI (AFSK)**.
3. TCI server: `localhost:40001` oder die IP-Adresse des PCs mit dem SDR.
4. Betriebsart (DIGU/DIGL) und Leistung im SDR einstellen.
5. Kommt keine Verbindung zustande, **TCI log >>** öffnen. Es zeigt den
   Verbindungsfehler, die Befehle und alle 5 s eine Audio-Übersicht.

Empfang und Senden über TCI lassen sich auch getrennt nutzen, etwa Empfang
von der Soundkarte und Senden über TCI.

### 6.7 AFSK von der Soundkarte
1. Das Funkgerät auf **LSB** stellen (je nach Gerät DIGL, LSB-D, DATA-L).
   Gesendet wird auf den Empfangstönen: Mark 2125, Space 2295 Hz (oder ein
   anderes Preset). Hohe Töne sind besser, ihre Oberwellen fallen aus dem
   SSB-Filter. Wer in USB sendet, schaltet **Rev** ein (dreht Empfang und
   Senden, wie in MMTTY).
2. Settings → Transmit via: **Sound card (AFSK)**, dann die Taste
   **Sound card…** daneben (oder Settings → Sound card AFSK…).
3. **Audio output**: die Soundkarte des Funkgeräts (USB-Codec oder
   Interface). **Channel**: beide Seiten oder nur links / rechts.
4. **PTT**:
   - **None**: VOX des Funkgeräts, oder der Logger tastet PTT. N1MM:
     Configurer → Hardware → Port des Funkgeräts → Set → *PTT via Radio
     Command Digital Mode*.
   - **COM port RTS / DTR / RTS + DTR**: der zweite virtuelle COM-Port des
     Funkgeräts (z. B. Yaesu FTdx101 „Standard“, Kenwood TS-890) oder ein
     USB-Seriell-Interface. Der Logger darf den Port nicht geöffnet haben.
     Icom (IC-7300, IC-7610) hat nur einen COM-Port, den der Logger für CAT
     hält: dort tastet der Logger PTT.
   - **EasyFSK / TinyFSK box (PTT + PA)**: die Box tastet nur PTT und den
     PA-Sequenzer. Ihr Port steht in Settings (Box port (FSK)), die PTT-/PA-
     Zeiten im EasyFSK-Fenster. Die Töne beginnen nach PA lead + PTT lead
     der Box. Der FSK-Ausgang der Box muss nicht angeschlossen sein.
5. **Level** und **Tune**: Tune sendet einen ruhigen Mark-Ton (höchstens
   15 s). Den Pegel so einstellen, dass das Funkgerät kein ALC zeigt, die
   Leistung mit dem Leistungsregler des Funkgeräts. In Windows auf diesem
   Ausgang die Soundeffekte (Verbesserungen) ausschalten und die Lautstärke
   fest lassen.
6. Stille mit PTT vor und nach den Tönen: Settings (PTT lead / tail ms).
   Der Ton beginnt mit einem Stoppbit (1,5 Bit Mark) und endet mit dem
   letzten Stoppbit.
7. PTT fällt erst, wenn der gepufferte Ton ausgespielt ist (meist
   50–100 ms), das letzte Zeichen wird nicht abgeschnitten. Stop oder Esc
   im Logger bricht die Töne sofort ab, PTT bleibt noch für den Nachlauf und bis
   zum Ausspielen der Puffer.
8. **Using VAC (PTT +300 ms)**: ankreuzen, wenn der Ton über ein virtuelles
   Kabel (VAC) zum SDR geht. Das SDR liest das Kabel nur beim Senden, das
   Textende bliebe nach dem Abfallen von PTT darin und käme zu Beginn der
   nächsten Sendung. PTT bleibt dann 300 ms länger nach dem letzten Ton,
   auch nach Stop / Esc.

### 6.8 FSK-Senden über einen WinKeyer 3.1
Ein K1EL WinKeyer mit Firmware **3.1 oder neuer** kann RTTY-FSK tasten
(WKUSB, WKmini, WK3 und andere mit dem WK3-Chip). Das Kabel zum Funkgerät
hat Masse, **FSK** und **PTT**; Verdrahtung und Pins zeigt das
[WKUSB-Handbuch von K1EL](https://k1elsystems.com/files/WKUSB_Manual_v1.3.pdf).
1. Settings → Transmit via: **WinKeyer 3.1 (FSK)**, Box port (FSK): der
   COM-Port des WinKeyers. Der Logger darf den Port nicht geöffnet haben
   (CW über den WinKeyer im Logger abschalten).
2. IonoTTY öffnet den WinKeyer im Host-Modus (1200 Bd), liest die Version
   und schaltet RTTY ein: die Geschwindigkeit folgt der RTTY-Geschwindigkeit
   (45,45 / 50 / 75 / 100 Bd), gesendete Zeichen kommen als Echo zurück, und
   PTT lead / tail gehen an den Keyer, der sie selbst abwartet
   (10-ms-Schritte, höchstens 2500 ms; dieselben Werte in Settings und im
   Fenster WinKeyer…). Die Zeile unter dem TX-Text zeigt den Zustand (z. B.
   „WinKeyer COM5 ready, version 3.1 rev 2“).
3. Die Schaltfläche **WinKeyer…** neben dem Port (oder Settings →
   WinKeyer…): Diddle (keins / Blanks / LTRS, Vorgabe LTRS), Stoppbits
   (1,5 oder 2; 1 Stoppbit kann der WinKeyer nicht), **Reverse** (Mark und
   Space vertauscht), **FSKMAP** (PTT- und FSK-Pin im Kabel vertauscht),
   PTT lead / tail und **USOS**.
   USOS gilt für das Senden (nach einem Leerzeichen erneut FIGS), UOS im
   Hauptfenster für den Empfang: beide dürfen an sein. USOS anlassen, sonst
   lesen Stationen mit UOS „599 001“ als „599 PPQ“.
4. FIGS / LTRS fügt der WinKeyer selbst ein, ein Zeilenende sendet er als
   CR CR LF LTRS. Stop / Esc vom Logger leert seinen Puffer und beendet das
   Senden sofort.

### 6.9 FSK-Senden über microHAM
microHAM-Interfaces (microKEYER, MK2R und andere mit FSK-Kanal) tasten FSK
über einen virtuellen Port, den der microHAM Router anlegt.
1. Im Router einen virtuellen Port anlegen, dem Kanal **FSK** zuweisen und
   daneben **PTT** ankreuzen (PTT läuft über die RTS-Leitung). „Strict bps“
   ausgeschaltet lassen.
2. Settings → Transmit via: **microHAM (FSK)**, Box port (FSK): dieser Port.
   Der Logger darf ihn nicht geöffnet haben.
3. PTT lead / tail kommen aus Settings. Die Geschwindigkeit folgt der
   RTTY-Geschwindigkeit, immer 5 Bit und 1,5 Stoppbits.
4. Tastet das Funkgerät Mark und Space vertauscht, die Polarität im Router
   oder im Funkgerät umkehren. **Rev** in IonoTTY wirkt nicht auf FSK über
   microHAM.
5. Stop / Esc vom Logger beendet das Senden sofort.

Die Option ist für microHAM gedacht. Gewöhnliche USB-COM-Adapter können oft
keine 45 Bd mit 5 Bit; „cannot open“ unter dem TX-Text bedeutet, dass der
Port belegt ist oder diese Einstellung ablehnt.

## 7. Fehlersuche

| Problem | Was versuchen |
|---|---|
| Es wird nichts dekodiert | Soundkarte und Kanal prüfen; das Signal muss im Spektrum zwischen M und S liegen; AFC einschalten |
| Der Text ist vertauschter Unsinn | Rev versuchen |
| C schreibt nichts | C kann nur 45,45 Bd / 170 Hz; prüfen, ob es im Menü Decode eingeschaltet ist |
| C schreibt spät und in Schüben | der PC kommt nicht hinterher: Decode → C: low CPU; die Warnung steht im Log unter Settings |
| TCI verbindet nicht | TCI log >>; ist der TCI-Server im SDR eingeschaltet und stimmt der Port? |
| DXLog-Fenster ist leer | gleicher Port in IonoTTY und in `ExtDecoder.ini`, Firewall, Send text eingeschaltet |
| DXLog verwendet IonoTTY nicht | in `mmtty.exe` umbenennen |
| EasyFSK sendet nicht | richtiger COM-Port, Port nicht im Logger geöffnet; die Box sendet nach dem Einschalten `cmd:` |
| AFSK: Funkgerät sendet nicht | die Statuszeile unten im Hauptfenster zeigt „cannot open“ beim Ausgang oder PTT-Port; der Logger darf den COM-Port nicht halten |
| AFSK: Gegenstation liest Unsinn | Funkgerät in USB: Rev einschalten oder auf LSB umstellen |
| AFSK: breites Signal, ALC | Level senken (Tune), Windows-Soundeffekte und den Kompressor im Funkgerät ausschalten |

## 8. Beispiel der Kommunikation mit den DXLog-Fenstern

### 8.1 Fenster „Ext RTTY decoder“ (UDP, Port 52060)

IonoTTY sendet UDP-Datagramme, wartet auf nichts und hört auf nichts. Jede
Nachricht ist eine Zeile `BEFEHL|Daten`, abgeschlossen mit dem Zeichen LF.
Ein Zeilenumbruch im Text wird als die zwei Zeichen `\` und `n` gesendet.

Text wird nach einem Leerzeichen oder am Zeilenende gesendet, spätestens
150 ms nach dem ersten wartenden Zeichen oder wenn 200 Zeichen warten.

Beispielablauf, wenn IonoTTY `CQ TEST OK2ZAW` dekodiert, der Benutzer das
Rufzeichen doppelt anklickt und dann das Fenster löscht:

```
Zeit     Datagramm (was auf UDP-Port 52060 ankommt)
0,000 s  HELLO|IonoTTY 0.10.0↵           ← Programmstart / Send text ein
2,400 s  TXT|CQ ↵                       ← nach Leerzeichen, Leerzeichen bleibt
2,550 s  TXT|TE↵                        ← 150 ms ohne Leerzeichen
2,850 s  TXT|ST ↵
3,700 s  TXT|OK2ZAW\n↵                  ← Zeilenende vom Decoder = Zeichen \ und n
5,100 s  CALL|OK2ZAW↵                   ← Doppelklick auf Rufzeichen in IonoTTY
7,000 s  CLR|↵                          ← Clear des Fensters, das zum Logger geht
```

(`↵` ist das LF-Byte, das die Nachricht abschließt.)

Das Fenster in DXLog hängt den Text an, `\n` bricht die Zeile um, `CALL`
setzt das Rufzeichen in die Eingabezeile des Logs und `CLR` löscht das
Fenster. `TX|…` trägt den gesendeten Text (kodiert wie `TXT`); Fenster ab 1.5.0
zeigen ihn in anderer Farbe, ältere ignorieren ihn.

Test ohne DXLog: das Fenster in DXLog schließen und ausführen

```
python -c "import socket;s=socket.socket(2,2);s.bind(('127.0.0.1',52060));[print(s.recv(2000)) for _ in iter(int,1)]"
```

Ausgegeben wird z. B. `b'HELLO|IonoTTY 0.10.0\n'`, `b'TXT|CQ \n'` usw.

### 8.2 Hauptdecoder von DXLog / N1MM (MMTTY-Schnittstelle)

Logger und IonoTTY tauschen Windows-Nachrichten mit dem registrierten
Namen `"MMTTY"` aus und teilen sich den Speicher `COMARRAY` (Spektrum,
Version, Überlauf). Vereinfachter Ablauf:

```
Logger → startet mmtty.exe -r -m -h<Logger-Fenster> -C<gemeinsamer Speicher>
IonoTTY → Logger  TXM_THREAD, TXM_HANDLE, TXM_START     (alle 0,5 s)
Logger  → IonoTTY RXM_HANDLE                            (Handshake fertig)
Logger  → IonoTTY RXM_SETMARK 2125, RXM_SETSPACE 2295, RXM_SETBAUD 45,45
IonoTTY → Logger  TXM_MARK, TXM_SPACE, TXM_BAUD          (Bestätigung)
IonoTTY → Logger  TXM_LEVEL (alle 100 ms), Spektrum in arrayFFT
IonoTTY → Logger  TXM_CHAR 'C', TXM_CHAR 'Q', TXM_CHAR ' ', …  (dekodierter Text)

Senden (Makro):
Logger  → IonoTTY RXM_PTT 2                             (TX ein)
Logger  → IonoTTY RXM_CHAR 'C', 'Q', ' ', 'T', …
Logger  → IonoTTY RXM_PTT 1                             (nach dem Senden zurück auf RX)
IonoTTY → Logger  TXM_PTTEVENT 1 … TXM_PTTEVENT 0        (TX begonnen / beendet)

Beenden:
Logger  → IonoTTY RXM_EXIT
```

`RXM_PTT 0` (oder 5) bricht das Senden sofort ab und verwirft den
restlichen Text. Wie viel Text noch wartet, steht im gemeinsamen Speicher
(`txBuffCount`).

## 9. Beispiel der Kommunikation mit EasyFSK / TinyFSK

Die Box hängt an einem COM-Port mit 9600 Bd, 8-N-1. IonoTTY schickt ihr
ASCII:

| IonoTTY sendet | Bedeutung |
|---|---|
| `[` | TX ein (PTT) |
| Text | zu sendende Zeichen (die Box wandelt sie in Baudot um) |
| `]` | nach dem Senden des Textes zurück auf Empfang |
| `\` | sofort zurück auf Empfang, restlichen Text verwerfen |
| `~4` / `~5` / `~7` | Geschwindigkeit 45,45 / 50 / 75 Bd (nur bei Änderung; wird im EEPROM gespeichert) |

Die Box sendet ein **Echo** jedes gesendeten Zeichens zurück und schreibt
nach dem Abschalten der PTT `cmd:` in eine eigene Zeile. Dasselbe sendet sie
nach dem Einschalten. Am Echo erkennt IonoTTY, was schon hinausgegangen
ist, und an `cmd:` das Ende des Sendens (dann schickt es dem Logger
`TXM_PTTEVENT 0`).

Beispiel, wenn der Logger das Makro `CQ TEST OK2ZAW` sendet und dann auf RX
schaltet:

```
Richtung      Daten auf dem COM-Port
IonoTTY → Box [                    ← RXM_PTT 2 vom Logger: PTT ein
IonoTTY → Box CQ TEST OK2ZAW       ← RXM_CHAR vom Logger
IonoTTY → Box ]                    ← RXM_PTT 1: nach dem Senden zurück auf RX
Box → IonoTTY CQ TEST OK2ZAW       ← Echo, Zeichen für Zeichen, wie es auf Sendung geht
Box → IonoTTY ↵cmd:↵               ← PTT aus, Senden beendet
```

Abbruch mittendrin (z. B. Esc im Logger, `RXM_PTT 0`):

```
IonoTTY → Box [CQ TEST OK2Z…
IonoTTY → Box \                    ← sofort RX, der Rest wird verworfen
Box → IonoTTY CQ TE↵cmd:↵
```

Geschwindigkeitswechsel auf 50 Bd vom Logger (`RXM_SETBAUD`):

```
IonoTTY → Box ~5
```

Zeichen, die ITA2 nicht kennt, lässt die Box weg. Kleinbuchstaben wandelt
sie in Großbuchstaben um. Die Umschaltung LTRS/FIGS und die 1,5 Stoppbits
erledigt sie selbst.

## 10. Dateien

| Datei | Inhalt |
|---|---|
| `ionotty.exe` | das Programm |
| `ionotty.ini` | Einstellungen (neben der EXE) |
| `MASTER.SCP` | Rufzeichenliste für Vorschläge (neben der EXE, optional) |
| `cty.dat` | Länderpräfixe für die Rufzeichenprüfung (neben der EXE, optional) |
| `lotw-user-activity.csv` | LoTW-Nutzer (neben der EXE, optional) |
| `deeprtty.NOTICE` | Lizenz der DeepRTTY-Gewichte (MIT) |
| `testhost.exe` | emulierter Logger zum Testen ohne N1MM/DXLog |
| `decode_wav.exe` | dekodiert eine WAV-Datei von der Kommandozeile (`IONOTTY_DEC=A/B/C`) |
| `WAV-test/` (auf GitHub) | Testaufnahmen mit Referenztext |

Kontakt und Rückmeldungen: honza@ok2zaw.com, https://github.com/ok2zaw/IonoTTY

VY73 Jan OK2ZAW
