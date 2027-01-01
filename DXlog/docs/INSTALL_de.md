# Decoder-Fenster für DXLog.net: Installation und Einstellungen

[English](INSTALL.md) · [Česky](INSTALL_cs.md) · [Deutsch](INSTALL_de.md)

Zwei Zusatzfenster für DXLog (*Custom Forms*), die dekodierten RTTY-Text von **IonoTTY** und **GRITTY** direkt in DXLog.net anzeigen. Ein Klick auf ein Rufzeichen oder eine Zahl überträgt sie in die Eingabezeile.

![DXLog mit den Fenstern IonoTTY und GRITTY](img/dxlog1.png)

*Unten rechts: Ext RTTY decoder (IonoTTY) und Ext RTTY decoder (GRITTY) neben den eingebauten Fenstern MMTTY und 2Tone. Rufzeichen haben einen farbigen Hintergrund: blau = neu, grau = bereits im Log.*

## Zwei Installationswege

| | Weg 1: DLL kopieren | Weg 2: mit .NET kompilieren |
|---|---|---|
| Was du tust | Die fertige DLL von GitHub kopieren | Die DLL mit `build.bat` auf deinem PC kompilieren |
| Was du brauchst | Nichts weiter | .NET SDK 8 |
| Zeit | 1 Minute | etwa 5 Minuten beim ersten Mal |
| Wann verwenden | Normalerweise: gleiche oder ähnliche DXLog-Version | Die DLL lädt nicht, oder nach einem größeren DXLog-Update |

> [!TIP]
> Probiere zuerst **Weg 1**. Weg 2 nur verwenden, wenn sich das Fenster in deiner DXLog-Version nicht öffnet.

## Weg 1: fertige DLL kopieren

Die DLLs liegen im GitHub-Ordner [`DXlog/release`](https://github.com/ok2zaw/IonoTTY/tree/main/DXlog/release):

| Datei | Fenster im Menü Custom |
|---|---|
| `DXLogExtDecoder.dll` | Ext RTTY decoder (IonoTTY), IonoTTY UDP A, IonoTTY UDP B |
| `DXLogExtDecoder_gritty.dll` | Ext RTTY decoder (GRITTY) |
| `DXLogExtWaterfall.dll` | IonoTTY waterfall (Wasserfall und Spektrum) |

1. **DXLog schließen.**
2. Eine oder beide DLLs herunterladen: Datei auf GitHub öffnen und **Download raw file** klicken.
3. Falls Windows die heruntergeladene Datei blockiert: Rechtsklick, **Eigenschaften**, Haken bei **Zulassen**.
4. `%APPDATA%\DXLog.net\` öffnen (in die Adresszeile des Explorers eingeben). Falls der Unterordner `CustomForms` fehlt, anlegen.
5. Die DLL(s) nach `%APPDATA%\DXLog.net\CustomForms\` kopieren.
6. DXLog starten. **Custom → Ext RTTY decoder (IonoTTY)** und/oder **Custom → Ext RTTY decoder (GRITTY)** öffnen.

> [!NOTE]
> Umzug auf einen anderen PC? Kopiere auch `ExtDecoder.ini` und `ExtDecoder_gritty.ini` aus `%APPDATA%\DXLog.net\`. So bleiben Farben, Schrift, Ports und der Pfad zur MASTER.SCP erhalten.

## Weg 2: mit .NET kompilieren

Auf dem Windows-PC ausführen, auf dem DXLog installiert ist. Visual Studio wird nicht benötigt.

1. [.NET SDK 8](https://dotnet.microsoft.com/download) (x64) installieren.
2. Dieses Repository herunterladen (**Code → Download ZIP**) und entpacken.
3. **DXLog schließen.**
4. `DXlog\IonoTTY\build.bat` und/oder `DXlog\Gritty\build_gritty.bat` doppelklicken. Jedes Skript:
   - findet DXLog in `C:\Program Files (x86)\DXLog.net` (oder `C:\Program Files\DXLog.net`),
   - kompiliert die DLL (x86, .NET Framework 4.8) gegen deine DXLog-Version,
   - kopiert sie nach `%APPDATA%\DXLog.net\CustomForms\`.
5. DXLog starten und die Fenster im Menü **Custom** öffnen.

> [!NOTE]
> Der erste Build lädt die Referenzbibliotheken für .NET Framework 4.8 herunter und braucht daher Internet. Ist DXLog woanders installiert, passe die Zeile `set DXLOG=...` in der BAT-Datei an.

## Decoder verbinden

| Fenster | Verbindung | Einrichtung |
|---|---|---|
| IonoTTY | UDP `127.0.0.1:52060` | In IonoTTY als DXLog-Ziel `127.0.0.1` und Port `52060` einstellen. |
| IonoTTY UDP A | UDP `127.0.0.1:52062` | Decoder A in IonoTTY sendet an Port `52062`. |
| IonoTTY UDP B | UDP `127.0.0.1:52063` | Decoder B in IonoTTY sendet an Port `52063`. |
| GRITTY | TCP `127.0.0.1:7500` | GRITTY auf demselben PC starten. Das Fenster verbindet sich selbst und versucht es bei Ausfall alle 3 s erneut. Der Titel zeigt *connected* oder *waiting for GRITTY*. |

Die Fenster **IonoTTY UDP A** und **B** arbeiten genau wie das IonoTTY-Fenster, jedes mit eigenem Port und eigener Einstellungsdatei (`ExtDecoder_A.ini`, `ExtDecoder_B.ini`). Der Port steht im Fenstertitel. Einen anderen Port stellst du mit `port=` in der `.ini`-Datei des Fensters ein (siehe unten).

**IonoTTY auf einem anderen Rechner** (Mac, anderer PC, auch über ein geroutetes LAN): Rechtsklick ins Fenster und **Receive from the network** einschalten (`lan=1` in seiner `.ini`). Das Fenster hört dann auf allen Netzwerkschnittstellen, nicht nur auf `127.0.0.1`. In IonoTTY die IP-Adresse dieses PCs als DXLog-Ziel eintragen. In der Windows-Firewall den Port (UDP 52060, 52062, 52063) für DXLog.net freigeben; liegen die Rechner in verschiedenen Subnetzen, darf die Regel nicht auf das lokale Subnetz beschränkt sein. Jedes Fenster wird einzeln eingeschaltet.

## Arbeiten mit dem Fenster

| Aktion | Ergebnis |
|---|---|
| **Klick auf ein Rufzeichen** | Löscht die Eingabezeile (Alt+W) und schreibt das Rufzeichen. |
| **Klick auf eine Zahl** (z. B. `015`) | Trägt die QSO-Nummer ein. Steht der Cursor im Rufzeichen- oder RST-Feld, springt er zuerst ins nächste Feld; sonst wird das Feld mit dem Cursor überschrieben (QSO-Nummer, Zone…). |
| **Strg+Klick auf ein beliebiges Wort** | Ersetzt das aktuelle Feld durch dieses Wort (Name, Staat…). |
| **Klick auf eine Zahl mit Fehler** (z. B. `1T4`) | Korrigiert RTTY-Fehler Buchstaben/Ziffern (QWERTYUIOP = 1234567890) und schreibt `154` ins aktuelle Feld. |
| **Umschalt+Klick auf eine QTC-Zeile** | Füllt Time, Call und Serial im QTC-Fenster von DXLog (WAE), siehe unten. |
| **Umschalt+Klick auf ein anderes Wort** | Erzwingt Buchstaben → Ziffern (`TOO` → `599`) und schreibt ins aktuelle Feld. |
| **Nach oben scrollen** | Das Fenster folgt dem neuen Text nicht mehr, du kannst in Ruhe lesen. Ganz nach unten scrollen, dann folgt es wieder. |
| **Pause-Taste** (oben rechts, oder Leertaste) | Hält den Text an, damit du ihn in Ruhe lesen und markieren kannst. Neuer Text wird gepuffert; die orange Taste zeigt, wie viele Zeichen warten. Erneut klicken (Play), dann wird der gepufferte Text angefügt. |

> [!IMPORTANT]
> Alt+W löscht die ganze Eingabezeile. Klicke immer **zuerst auf das Rufzeichen** und **danach auf die Zahl**.

### Sonderzeichen und QTC (WAE)

Wörter werden auch an Sonderzeichen wie `- = ' ? ! " ( )` getrennt, so lässt sich bei `599-015` oder `1300-DL1ABC-015` jeder Teil einzeln anklicken. Ein Schrägstrich bleibt im Rufzeichen (`OK2ZAW/P`). Sonst trennt er auch, `QTC 3/10` ergibt `3` oder `10`.

Für den QTC-Empfang im WAE öffne in DXLog das QTC-Fenster (**Alt+L**) und setze den Cursor in das Feld **Time** der ersten Zeile. Dann:

- Mit der Option **QTC – mouse right button** (im Kontextmenü oder unter der Schaltfläche **≡** links von Pause): **Rechtsklick** auf eine QTC-Zeile oder den Serienkopf wirkt wie Umschalt+Klick. Auf einem unbekannten Rufzeichen zeigt er die Vorschläge; das Einstellungsmenü öffnet sich dann nur mit ≡.
- **Umschalt+Klick auf den Serienkopf** `QTC 3/10` mit dem Cursor im Feld **Gr/Num**: schreibt `3/10` und Tab.
- **Umschalt+Klick auf eine QTC-Zeile** wie `1300 DL1ABC 015`, `1300-DL1ABC-015` oder `1300/DL1ABC/015`. Klicke irgendwo auf das QTC: es wird auch mit Störzeichen in derselben Zeile gefunden, bei mehreren QTCs in einer Zeile (Umschalt+Klick auf das gewünschte) und mit verkürzter Zeit (`19 DL1ABC 015` nimmt die Stunde vom QTC darüber). Das Fenster schreibt Time, Tab, Call, Tab, Serial, Tab, DXLog springt also in die nächste QTC-Zeile. Buchstaben/Ziffern-Fehler in Zeit und Nummer werden korrigiert. Ein QTC landet nie in der Eingabezeile: ist das QTC-Fenster nicht offen (oder das Hauptfenster aktiv), piept ein Klick auf ein QTC nur.
- Oder die Teile einzeln anklicken. Ein Rufzeichen nutzt bei offenem QTC-Fenster kein Alt+W, es füllt nur das aktuelle Feld.

Das Fenster merkt sich das zuletzt aktive QTC-Fenster und gibt ihm den Fokus zurück. Gehst du zurück ins DXLog-Hauptfenster, gehen Klicks wieder in die Eingabezeile.

## Hervorhebung der Rufzeichen

Jedes Rufzeichen im Text bekommt einen **farbigen Hintergrund**:

| Hintergrund (Standard) | Bedeutung |
|---|---|
| **Blau** `#00468C` | Neues Rufzeichen (und in MASTER.SCP vorhanden, wenn die Prüfung an ist). |
| **Grau** `#6E6E6E` | Bereits im aktuellen DXLog-Log **auf dem Band, auf dem du gerade bist** (eine Station, die nur auf einem anderen Band gearbeitet wurde, bleibt blau). Das Fenster aktualisiert sich nach jedem gespeicherten QSO und beim Bandwechsel. |
| **Orange** `#965000` | Nicht in MASTER.SCP, wahrscheinlich ein Dekodierfehler. |

Im GRITTY-Fenster werden **unsichere Zeichen** (von GRITTY als weak markiert) in grauer Schrift angezeigt. Spätere Korrekturen von GRITTY ersetzen die Zeichen, die bereits auf dem Bildschirm stehen.

**MASTER.SCP (Rufzeichen-Datenbank):** Das Fenster nutzt dieselbe Datei wie DXLog. Es sucht in `%APPDATA%\DXLog.net\Database\` (dorthin lädt DXLog seine Datenbanken), dann in `%APPDATA%\DXLog.net\`, im DXLog-Programmordner und zuletzt nach einer beliebigen `*.scp`-Datei unter `%APPDATA%\DXLog.net\`. Eine andere Datei wählst du mit **Select MASTER.SCP file…**. Das Rechtsklick-Menü zeigt eine Statuszeile, z. B. *SCP: 45,000 calls – Pfad* oder *MASTER.SCP not found*.

**Rufzeichen-Vorschläge:**
- **Mauszeiger** auf ein Rufzeichen: Ein Tooltip zeigt, ob es im Log und in MASTER.SCP ist. Bei unbekannten Rufzeichen listet er ähnliche Rufzeichen aus MASTER.SCP auf (*Did you mean…*).
- **Rechtsklick** auf ein unbekanntes (oranges) Rufzeichen: Die Vorschläge erscheinen oben im Menü. Ein Klick überträgt den Vorschlag in die Eingabezeile.

![Rufzeichen-Vorschläge aus MASTER.SCP im Rechtsklick-Menü](img/dxlog_call.png)

*Rechtsklick auf EA4PY: oben ähnliche Rufzeichen aus MASTER.SCP, in der Mitte die SCP-Statuszeile (50.019 Rufzeichen aus `%APPDATA%\DXLog.net\Database\MASTER.SCP`). Die Farben wurden in diesem Beispiel im Menü geändert.*

## Aussehen und Einstellungen

Mit der **rechten Maustaste** im Fenster öffnest du das Menü (Einträge auf Englisch):

| Menüeintrag | Funktion |
|---|---|
| Background color… | Hintergrundfarbe des Fensters. |
| Text color… | Farbe des dekodierten Textes. |
| My TX text color… | Nur IonoTTY-Fenster: Farbe des Textes, den du selbst sendest. |
| My TX text color – automatic | Nur IonoTTY-Fenster: zurück zur Standardfarbe (Orange auf dunklem, Braun auf hellem Hintergrund). |
| Font and size… | Schriftart und -größe (am besten eine nichtproportionale Schrift wie Consolas). |
| Larger font / Smaller font | Schrift um eine Stufe größer oder kleiner. **Strg + Mausrad** macht dasselbe. |
| Highlight callsigns | Farbigen Hintergrund der Rufzeichen ein- oder ausschalten. |
| Check against MASTER.SCP | Orange Markierung „nicht in SCP“ ein- oder ausschalten. |
| Select MASTER.SCP file… | SCP-Datei für die Prüfung auswählen. |
| Callsign color… | Hintergrund neuer Rufzeichen. |
| Callsign color – already in log… | Hintergrund bereits geloggter Rufzeichen. |
| Callsign color – not in SCP… | Hintergrund von Rufzeichen, die in MASTER.SCP fehlen. |
| Uncertain characters color… | Nur GRITTY-Fenster: Schriftfarbe unsicherer Zeichen. |
| Log raw GRITTY data to file | Nur GRITTY-Fenster: schreibt alles, was GRITTY sendet, nach `%APPDATA%\DXLog.net\ExtDecoder_gritty_raw.log` (zur Fehlersuche). |
| Show raw log file | Nur GRITTY-Fenster: öffnet den Ordner mit der Protokolldatei. |
| Clear window | Löscht den gesamten Text im Fenster. |

Alle Einstellungen werden automatisch gespeichert, für jedes Fenster in einer eigenen Datei in `%APPDATA%\DXLog.net\`:

```ini
port=52060
wipekey=%w
backcolor=#000000
forecolor=#90EE90
txcolor=
fontname=Consolas
fontsize=10
highlight=1
usescp=1
callback=#00468C
dupeback=#6E6E6E
unknownback=#965000
scpfile=
```

| Schlüssel | Bedeutung |
|---|---|
| `port` | IonoTTY: UDP-Port (52060). GRITTY: TCP-Port (7500). |
| `host` | Nur GRITTY: Adresse des PCs, auf dem GRITTY läuft (127.0.0.1). |
| `wipekey` | Taste zum Löschen der Eingabezeile in SendKeys-Syntax (`%w` = Alt+W). |
| `backcolor`, `forecolor` | Hintergrund- und Textfarbe des Fensters. |
| `txcolor` | Nur IonoTTY: Farbe des Textes, den du selbst sendest (leer = automatisch). |
| `fontname`, `fontsize` | Schriftart und -größe. |
| `highlight`, `usescp` | Hervorhebung der Rufzeichen und MASTER.SCP-Prüfung (1 = an, 0 = aus). |
| `callback`, `dupeback`, `unknownback` | Hintergrund neuer / bereits geloggter / nicht in SCP vorhandener Rufzeichen. |
| `scpfile` | Pfad zur MASTER.SCP (leer = automatisch suchen). |
| `weakcolor` | Nur GRITTY: Schriftfarbe unsicherer Zeichen. |
| `rawlog` | Nur GRITTY: 1 = Rohdaten von GRITTY in `ExtDecoder_gritty_raw.log` schreiben. |

Keine Kommentare in dieselbe Zeile wie einen Wert schreiben.

## Fehlerbehebung

| Problem | Lösung |
|---|---|
| Kein Menü **Custom** | Die DLL liegt nicht in `%APPDATA%\DXLog.net\CustomForms\`, oder DXLog wurde nicht neu gestartet. |
| Fehler beim Öffnen eines Fensters | Die DLL wurde für eine andere DXLog-Version gebaut. **Weg 2** verwenden. |
| IonoTTY-Fenster bleibt leer | Prüfen, ob der Port in IonoTTY und in der `.ini` des Fensters gleich ist (52060, A = 52062, B = 52063). Firewall prüfen. |
| Titel zeigt *port … is busy* | Ein anderes Programm oder Fenster nutzt den Port bereits. `port=` in der `.ini` des Fensters ändern. |
| GRITTY-Fenster zeigt *waiting for GRITTY* | GRITTY läuft nicht oder verwendet einen anderen TCP-Port als in `ExtDecoder_gritty.ini`. |
| Rufzeichen werden nicht hervorgehoben | **Highlight callsigns** im Rechtsklick-Menü einschalten. |
| Keine orangen Rufzeichen, keine Vorschläge | Die Statuszeile im Rechtsklick-Menü zeigt *MASTER.SCP not found*. Datenbanken in DXLog aktualisieren (*Options → Data files → Update database*) oder die Datei mit **Select MASTER.SCP file…** wählen. |
| GRITTY-Text sieht falsch aus (doppelte Buchstaben, kurze Zeilen) | **Log raw GRITTY data to file** einschalten, eine Minute laufen lassen und `ExtDecoder_gritty_raw.log` an den Autor schicken. |

> [!WARNING]
> DXLog hat keine dokumentierte Schnittstelle für die Eingabezeile, deshalb senden die Fenster Tastendrücke. Übernimmt in diesem Moment ein anderes Programm den Tastaturfokus, kann der Text dort landen.
