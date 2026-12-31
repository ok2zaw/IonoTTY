# IonoTTY by OK2ZAW: návod

Verze programu 1.4.0. Návod popisuje, co IonoTTY umí, jak ho zapojit
s loggerem a rádiem, a na konci ukazuje, jak vypadá komunikace s okny
DXLogu a s krabičkou EasyFSK/TinyFSK.

Další jazyky: [English](GUIDE.md) · [Deutsch](ANLEITUNG.md)

**Novinky ve verzi 1.4.0:**

- **Vodopád a spektrum v DXLogu** (kapitola 6.4): nové okno *IonoTTY
  waterfall* ukazuje spektrum z IonoTTY přímo v DXLogu. Zapíná se v Settings
  → DXLog waterfall (výchozí zapnuto, UDP port 52064).
- **Textová okna v DXLogu 1.6.0**: barva vlastního vysílaného textu jde
  zvolit v menu pravého tlačítka.
- Balíček pro Windows obsahuje i okna pro DXLog (složka `DXLog`).

**Novinky ve verzi 1.3.0:**

- **Vysílání FSK přes microHAM** (Settings → Transmit via → microHAM (FSK),
  kapitola 6.9): FSK a PTT přes virtuální port microHAM Routeru. Podle
  úpravy od Vasilise SV1DPJ.
- **Logger dostává odvysílaný text zpátky** znak po znaku, jako od MMTTY.
  Vysílaný text se hned při vysílání ukazuje i v okně C a v jeho okně
  v DXLogu.
- **Makro poslané během PTT tail** naváže na předchozí vysílání. Dřív se
  přes TCI a zvukovku ztratilo a logger zůstal čekat až do Esc.
- **PTT tail platí i po Stop / Esc** (TCI a zvukovka): tóny skončí hned
  a PTT drží v tichu po nastavenou dobu. Zbytek přerušeného textu už nejde
  ven na začátku dalšího vysílání.
- **Settings**: volba Receive from je první a pole, která se zvoleným
  vstupem nebo výstupem nesouvisí, jsou zašedlá.

**Novinky ve verzi 1.2.3:**

- **Mark 915 Hz** (Elecraft K3) v seznamu presetů.
- Okno **WinKeyer…** má i pole **PTT lead / tail** (stejné hodnoty jako
  v Settings) a vysvětluje rozdíl mezi USOS (vysílání) a UOS (příjem).
- Kapitola 6.8 odkazuje na manuál K1EL kvůli zapojení.

**Novinky ve verzi 1.2.1:**

- **Vstup se odřezává pod 300 Hz** (Decode → Cut the input below 300 Hz,
  výchozí zapnuto): brum a hluk pod hovorovým pásmem neruší spektrum ani
  dekodéry.
- **Čistší převzorkování vstupu** ze zvukovky, z TCI i z WAV: silné stanice
  už nenechávají ve spektru falešné kopie.
- **TCI zůstává spojené** při změně ostatních nastavení a odpojuje se
  řádně. Prudké odpojení a nové spojení mohlo shodit ExpertSDR2.
- Když je TCI jen na vysílání, log už nehlásí ticho v RX audiu.
- Oprava: tlačítko **Sound card…** v Settings otevíralo okno WinKeyer.

**Novinky ve verzi 1.2.0:**

- **Vysílání FSK přes WinKeyer 3.1** (Settings → Transmit via → WinKeyer
  3.1 (FSK), okno WinKeyer…): WinKeyer od K1EL s firmwarem 3.1 a novějším
  klíčuje FSK a PTT sám, IonoTTY mu posílá text. Diddle, stop bity, Reverse,
  FSKMAP, USOS; echo odvysílaných znaků, Stop / Esc přeruší hned
  (kapitola 6.8). Pole portu se teď jmenuje **Box port (FSK)** a platí pro
  EasyFSK i WinKeyer.

**Novinky ve verzi 1.1.0:**

- **AFSK ze zvukové karty** (Settings → Transmit via → Sound card (AFSK),
  okno Sound card…): výstupní zařízení a kanál, úroveň, Tune, PTT přes COM
  RTS / DTR, VOX / logger nebo krabičku EasyFSK jako PTT a PA sekvencer,
  volba **Using VAC** pro virtuální kabel do SDR (kapitola 6.7).
- **Náběh a doběh vysílání jako ticho s PTT** (TCI i zvukovka): žádná
  nosná před textem a po něm, nejméně 30 ms. Stop / Esc utne tóny hned,
  PTT pustí až po dohrání bufferu; přes TCI se TRX vypne až po dohrání
  bufferu SDR, takže se zbytek textu nepřenese do dalšího vysílání.
- **Vlastní signál ve spektru a vodopádu** při vysílání (View → Show the
  TX signal in spectrum and waterfall, výchozí zapnuto): TCI, zvukovka
  i EasyFSK, s vlastním rozsahem 10 dB/dílek; po návratu na příjem se
  vrátí původní AGC.

**Novinky ve verzi 1.0.1:**

- **Dekodér C píše rychleji**: text má asi 1 s zpoždění místo 1,5 s.
  Přesnost je na testovacích nahrávkách skoro stejná, zátěž CPU asi
  15 % jádra místo 8 % (C: low CPU zůstává na 2 %).

**Novinky ve verzi 1.0.0:**

- **Dekodér C čte značky se seznamem značek** (Decode → C: read calls with
  the callsign list, výchozí zapnuto): na nahrávkách ze závodu o 4–13 % víc
  správně přečtených značek a o 17–36 % méně chybných.
- **Stereo RX**: dvě antény na levém a pravém kanálu jednoho rádia
  (Settings → Stereo RX…, kapitola o menu Settings), s LED ukazateli SNR
  a zisku.
- **Zlaté téma** (Gold theme, výchozí zapnuto) ve světlém i tmavém režimu
  a **barvy vodopádu** (View → Waterfall colours).

**Novinky ve verzi 0.13.0** (podrobně v kapitole 6.5):

- **Nastavení krabičky EasyFSK** (Settings → EasyFSK…): polarita FSK
  a časy PTT a PA (lead / tail), přehled toho, co krabička hlásí.

**Novinky ve verzi 0.12.0** (podrobně v kapitole o menu View):

- **Spektrum v LSB / DIGL** se otáčí jako panoráma rádia (View → Spectrum
  direction; Auto podle módu z TCI, nebo ručně).
- **RF kmitočty** pod zvukovou stupnicí (View → RF frequencies under the
  audio scale), VFO a mód čte z TCI.
- Číslo verze je v horní liště okna.
- Barvení písmen podle jistoty jde vypnout (View → Colour letters by
  confidence).

**Novinky ve verzi 0.11.0** (podrobně v kapitolách 3 a 4):

- **Dark mode** (tmavý režim) a **Always on top** (okno vždy nahoře),
  v Settings i v menu View.
- **XY okénko** se kreslí jako stínítko osciloskopu.
- **Velikost panelů**: táhla pod spektrem a mezi okny dekodérů, View →
  Reset pane sizes.
- **Presety mark** 915 (Elecraft K3) / 1275 / 1615 / 2125 nebo vlastní hodnota v Settings.
- Tlačítko **HAM** vrátí ladění na preset (v Controls bar, nebo u prvního
  okna dekodéru).
- **View → Click in spectrum tunes** vypne ladění kliknutím do spektra.
- **Controls bar** má barevná tlačítka místo zaškrtávátek.
- **Pauza** v každém okně dekodéru: text se zastaví a po Play se doplní.

## 1. Co je IonoTTY

IonoTTY je RTTY dekodér a terminál pro Windows. Navenek se chová jako
**MMTTY**, takže ho contestové loggery (N1MM Logger+, DXLog) umí spustit
a ovládat místo MMTTY. K tomu přidává:

- tři dekodéry současně (C: DeepRTTY, A: ML, B: ATC + Bayes),
- vysílání FSK přes krabičky **EasyFSK, EasyFSK PLUS a TinyFSK**, nebo AFSK
  přes **TCI** (ExpertSDR) či **zvukovou kartu** (PTT přes RTS/DTR, VOX,
  logger nebo krabičku EasyFSK),
- příjem ze zvukové karty nebo přes TCI,
- posílání textu do vlastního okna **„Ext RTTY decoder“ v DXLogu** (UDP).

Dekodéry vycházejí z projektu IonoSpotter od Dana OK1HRA
(https://ok1hra.github.io/ionospotter/). Neuronová síť DeepRTTY je od e04.
Licence je GPL-3.0-or-later, váhy sítě MIT (soubor `deeprtty.NOTICE`).

## 2. Instalace

1. Rozbalte `ionotty-X.Y.Z-win64.zip` do vlastní složky, např. `C:\IonoTTY\`.
2. Spusťte `ionotty.exe`. Nic se neinstaluje, žádné knihovny navíc nejsou
   potřeba.
3. Nastavení se ukládá do `ionotty.ini` vedle EXE. Platí to i tehdy, když
   EXE přejmenujete (např. na `mmtty.exe` pro DXLog).
4. Při prvním spuštění se IonoTTY zeptá, zda stáhnout databáze značek
   (MASTER.SCP a cty.dat) pro návrhy značek. Soubory se uloží vedle EXE.
   Které databáze použít, se nastavuje v **Settings → Callsign databases…**
   (kapitola 4).

Při SO2R spusťte dvě kopie z různých složek: jednu s kanálem Left a druhou
s kanálem Right.

## 3. Hlavní okno

**Široké okno:** spektrum s vodopádem (View → Span 700 Hz), XY vpravo
a tři okna dekodérů vedle sebe. Text je z testovací nahrávky přijaté přes TCI.

![IonoTTY, široké okno](docs/okno-siroke.png)

**Úzké okno:** stejné okno zúžené na výšku, například vedle loggeru. Okna
dekodérů jsou pod sebou a spektrum se zmenší.

<img src="docs/okno-uzke.png" alt="IonoTTY, úzké okno" width="300">

**Tmavý režim** (Settings → Dark mode, od 0.11.0):

![IonoTTY, tmavý režim](docs/okno-tmave.png)

Odshora dolů:

- **Menu**: File, View, Decode, Settings, Help.
- **Spektrum** s vyznačeným mark (M) a space (S). **Kliknutím na signál**
  nastavíte střed páru (vypnout jde ve View → Click in spectrum tunes).
  Vpravo nahoře je měřítko (např. „AGC 2 dB/div“).
- **XY okénko** vpravo od spektra, jako v MMTTY. Naladěný signál kreslí kříž
  „+“, rozladění zkracuje ramena. Od 0.11.0 se kreslí jako stínítko
  osciloskopu: hladká vyhlazená stopa, která asi 0,25 s dosvítí. Tvary,
  kudy stopa vede stále, svítí jasně, šum je jen slabý opar.
- **Vodopád** pod spektrem (View → Waterfall).
- **Okna dekodérů** v pořadí C, A, B. Nad každým je popis a tlačítka
  **pauza** (dvě svislé čárky), **A−** / **A+** (velikost písma) a **Clear** (smaže to
  okno). **Pauza** (od 0.11.0): text v okně se zastaví, abyste si mohli
  něco v klidu najít, a tlačítko zoranžoví se symbolem ▶. Dekódování běží
  dál do zásobníku a do loggeru i přes UDP jde text normálně. Po kliknutí
  na ▶ se zachycený text dopíše a okno běží dál.
- **HAM** vrátí ladění na mark z Settings (preset), shift 170 a 45,45 Bd,
  tedy zruší odladění kliknutím do spektra (od 0.11.0). Je první v
  Controls bar; když je lišta skrytá, je u prvního okna dekodéru.
- **Titulek okna** ukazuje stav: COPY, SNR, AFC a podobně.

Okno jde zmenšit až na 300 × 200 bodů. V úzkém okně jsou dekodéry pod sebou.

**Velikost panelů** (od 0.11.0): mezi spektrem a dekodéry a mezi okny
dekodérů je táhlo (dvě krátké čárky). Chyťte ho myší a táhněte: pod spektrem
měníte výšku spektra (s vodopádem a bez něj zvlášť), mezi dekodéry výšku
(pod sebou) nebo šířku (vedle sebe) sousedních oken. Velikosti se uloží do
`ionotty.ini`. Dvojklik na táhlo vrátí automatickou velikost, všechno naráz
vrátí View → Reset pane sizes.

Barva znaku v okně ukazuje jistotu dekodéru: černá je jistý znak, šedá
nejistý. **Modrá značka v závorce** (např. `(OK2ZAW)`) je návrh ze sloučených databází značek (MASTER.SCP, LoTW, call history).
Hnědě se ve všech oknech (A, B i C) ukazuje odvysílaný text; pozdní slova, která C dopisuje ještě během vysílání, se v okně C vloží před něj. Do oken v DXLogu (od verze 1.5.0) jde také, jinou barvou.

**Dvojklik na značku** v kterémkoli okně ji pošle do okna DXLogu (`CALL|…`,
viz kapitola 8).

## 4. Menu a funkce

### File
- **Exit**: ukončí program (nastavení se uloží).

### View
- **Waterfall**: vodopád pod spektrem.
- **Span**: šířka spektra. Celé pásmo 0–3000 Hz, nebo 250, 350, 400, 500,
  600, 700 či 1000 Hz se středem mezi mark a space. U užší šířky běží jemnější
  „zoom“ FFT (1,3–2,7 Hz na bin).
- **Auto AGC**: měřítko spektra podle šumu a nejsilnějšího signálu (1, 2, 3,
  5, 10 nebo 20 dB na dílek). Slabé signály jsou tak vidět. Bez AGC je to
  pevně 10 dB na dílek.
- **Spectrum**: skryje spektrum (zbydou jen okna s textem).
- **TX bar**: řádek pro ruční vysílání: text, **Send**, **Stop** a stav.
- **Controls bar**: řádek s HAM, AFC, Rev, UOS, SQ, WF, SCP a volbou Logger.
  Přepínače jsou barevná tlačítka: zapnuté je vybarvené, vypnuté šedé (od
  0.11.0). Když je lišta skrytá, jsou tyto prvky v okně Settings.
- **Reset pane sizes**: vrátí výšku spektra a velikosti oken dekodérů na
  automatické (od 0.11.0).
- **Click in spectrum tunes**: kliknutí do spektra mění kmitočet. Vypnutím
  se spektrum jen zobrazuje a omylem ho nepřeladíte (od 0.11.0).
- **Cut the input below 300 Hz** (menu Decode, výchozí zapnuto): brum,
  hučení a posuny stejnosměrné složky pod 300 Hz se odříznou ještě před
  dekodéry a spektrem. Jinou mez nastaví `low_cut=250` v `ionotty.ini`
  (0 = vypnuto). U nízkých tónů se mez sama sníží.
- **Show the TX signal in spectrum and waterfall** (výchozí zapnuto): při
  vysílání ukazuje spektrum, vodopád, zoom i XY to, co vysíláte, místo
  (obvykle umlčeného) příjmu; vpravo nahoře je „TX signal“. U TCI a zvukovky
  (AFSK, i Tune) je to přesně vysílaný zvuk. U EasyFSK krabičky, která
  klíčuje FSK sama, IonoTTY stejný text souběžně namoduluje jen pro
  zobrazení (po náběhu PA + PTT krabičky). Stupnice a šum zůstávají z příjmu.
- **Spectrum direction**: v LSB / DIGL je zvuk z rádia vůči RF zrcadlově
  obrácený (vyšší kmitočet na pásmu = nižší tón). **Auto** (výchozí) podle
  módu, který hlásí TCI, spektrum i vodopád otočí, takže vypadají jako
  panoráma rádia; vpravo nahoře je pak „LSB mirrored“. Při zvukovce bez TCI
  zvolte **Mirrored** ručně, **Normal** je klasické 0–3 kHz zleva doprava.
  Kmitočty na stupnici zůstávají zvukové (Hz); dekódování se nemění.
- **RF frequencies under the audio scale (TCI)**: pod zvukové Hz přidá
  zelený řádek se skutečným kmitočtem v kHz (VFO − tón v LSB/DIGL, VFO + tón
  v USB/DIGU). VFO a mód čte z TCI; bez TCI se řádek neukáže.
- **Colour letters by confidence**: barvení přijatých písmen podle jistoty
  (černá jisté, oranžová, červená, šedá odhad). Vypnuto je všechno černé
  (v tmavém režimu světlé); platí pro nově přijatý text.
- **Clear text**: smaže všechna okna.
- **Always on top**: okno IonoTTY zůstane vždy nahoře, nepřekryje ho jiné
  okno (stejné jako v Settings).
- **Dark mode**: tmavý režim (stejné jako v Settings).
- **Gold theme**: zlaté barvy (tlačítka, přepínače, spektrum, vodopád) ve
  světlém i tmavém režimu; vypnuto = původní modré barvy. Stejné jako
  v Settings.
- **Waterfall colours**: barvy vodopádu: podle tématu, Classic (modrá), Gold,
  Grey, Inferno, Viridis, Green phosphor, Ocean.

### Decode
- **C: DeepRTTY (neural)**: neuronová síť. Nejlépe čte slabé a rušené
  signály, ale umí jen 45,45 Bd / 170 Hz a text má asi 1 s zpoždění.
- **A: ML decoder**: silný v šumu, v QRM a při pomalém úniku.
- **B: ATC + Bayes decoder**: silný ve flutteru a při vícecestném šíření.
- **C: low CPU**: C počítá méně často. Zpoždění je asi 4 s, zátěž CPU asi
  2 % místo 15 %. Hodí se pro slabší PC. Když C na vašem PC nestíhá, objeví
  se varování v logu v Settings.
- **C: read calls with the callsign list** (výchozí zapnuto): když C přečte
  slovo, které vypadá jako značka, ale není v seznamu značek (MASTER.SCP,
  historie) a na kanálu ještě nepadlo dvakrát, porovná ho s podobnými
  značkami (liší se nejvýš o 2 znaky). Pokud síť podle svých vlastních
  pravděpodobností hodnotí značku ze seznamu skoro stejně jako přečtený text,
  vypíše značku ze seznamu. Jasně přečtený text seznam nikdy nepřebije. Na
  nahrávkách ze závodu: o 4–13 % víc správně přečtených značek, o 17–36 %
  méně chybných.

Vypnutý dekodér zmizí i se svým oknem.

### Settings → Audio, TCI, TX…

| Položka | Význam |
|---|---|
| Receive from | Sound card, nebo TCI |
| Audio input | zvuková karta pro příjem; při TCI zašedlé |
| Channel | L+R, Left, Right (SO2R), nebo Stereo RX (dvě antény, viz níže); při TCI zašedlé |
| Transmit via | Off (jen příjem), TCI (AFSK), EasyFSK / TinyFSK, nebo Sound card (AFSK). Tlačítko **Sound card…** otevře nastavení AFSK (kapitola 6.7) |
| Box port (FSK) | COM port krabičky EasyFSK, WinKeyeru nebo FSK port z microHAM Routeru |
| TCI server | adresa a port, výchozí `localhost:40001` |
| TCI log >> | rozbalí diagnostický log (TCI, DXLog UDP, varování dekodéru C), s tlačítky Reconnect, Copy a Clear |
| PTT lead / tail ms | AFSK (TCI i zvuková karta): ticho s PTT před prvním tónem a po posledním. Rádio se přepne a ustálí bez RF, nosná nikdy nejde před ani po textu (výchozí 150 / 50 ms, nejméně 30 ms) |
| Mark / shift / baud, HAM | Mark je preset: vyberte 915, 1275, 1615 nebo 2125, nebo napište vlastní. HAM (i tlačítko HAM u prvního okna dekodéru) nastaví preset / 170 / 45,45 |
| DXLog UDP | Send text (zap./vyp.), IP adresa a port okna v DXLogu |
| Per decoder UDP | C, A, B: každý dekodér posílá svůj vlastní text na svůj port (výchozí 52061, 52062, 52063, vypnuto) |
| DXLog waterfall | posílá spektrum oknu „IonoTTY waterfall“ v DXLogu (kapitola 6.4), na IP adresu z DXLog UDP a vlastní port (výchozí 52064, zapnuto) |
| AFC, Rev, UOS, SQ, WF | jsou zde, když je skrytý Controls bar |
| SCP, -> logger, Get DB | návrhy značek (zapnout/vypnout); „-> logger“ je pošle i loggeru; Get DB stáhne zapnuté databáze |
| Logger: A / B / C / A+C / B+C | z kterého okna jde text do loggeru |
| Always on top | okno IonoTTY je vždy nahoře, nic ho nepřekryje (od 0.11.0) |
| Dark mode | tmavé barvy: hlavní okno, okna s textem, Settings, databáze, About. Přepne se hned. Titulek okna a menu ztmavnou ve Windows 10 (od verze 1903) a 11 (od 0.11.0) |
| Gold theme | zlaté barvy ve světlém i tmavém režimu (od 1.0.0, výchozí zapnuto) |

Krátké vysvětlení přepínačů:

- **AFC**: dotáhne se na signál až ±60 Hz od nastavené frekvence.
- **Rev**: prohodí mark a space. Polaritu ale IonoTTY rozpozná i sám.
- **UOS**: po mezeře se vrací do písmen.
- **SQ**: squelch jako v MMTTY. Úroveň nastavuje logger.

### Settings → Callsign databases… (od 0.10.0)

Odkud se berou modré návrhy značek `(CALL)`. Každý zdroj jde zapnout zvlášť,
zapnuté seznamy se sloučí do jednoho.

<img src="docs/databaze.png" alt="Okno Callsign databases" width="460">

| Zdroj | Co dělá | Odkud |
|---|---|---|
| **MASTER.SCP** | značky z deníků ze závodů za poslední 2 roky (asi 50 000) | supercheckpartial.com, nová verze 2× týdně |
| **cty.dat** | kontrola prefixu: je přečtené slovo vůbec možná značka (tvar a existující prefix)? Když ano, IonoTTY ho „opravuje“ opatrněji, protože to může být skutečná stanice, která v seznamech chybí | country-files.com (AD1C) |
| **LoTW users** | uživatelé ARRL LoTW, kteří nahráli QSO za posledních N dní (výchozí 730). Velký seznam i stanic mimo závody, proto má menší váhu než SCP | lotw.arrl.org, týdně |
| **Call history** | soubor pro konkrétní závod ve formátu N1MM (např. `CQWWRTTY.txt`), vyberte ho tlačítkem **Browse…** | stránka N1MM+ → Downloads → Call History Files |

- Tlačítka **Download** stáhnou jeden soubor, **Download all enabled** všechny
  zapnuté. Soubory se ukládají vedle EXE (`MASTER.SCP`, `cty.dat`,
  `lotw-user-activity.csv`). Když stažení selže, zůstane starý soubor.
- **At start, offer to download files older than N days**: při spuštění se
  IonoTTY zeptá, zda stáhnout zapnuté soubory, které chybí nebo jsou starší
  než N dní (výchozí 7).
- Pod každým zdrojem je počet načtených značek a datum souboru, dole celkový
  počet po sloučení.
- **Settings → Download callsign databases** a tlačítko **Get DB** stáhnou
  všechny zapnuté zdroje.
- Výchozí nastavení: MASTER.SCP a cty.dat zapnuté, LoTW a call history vypnuté.

### Settings → Stereo RX (two antennas)…

Dvě antény do dvou přijímačů **se společným taktem** (jeden oscilátor, např.
TRX‑DUO / Red Pitaya se dvěma ADC): anténa A do levého kanálu, B do pravého.
IonoTTY je před dekodéry sloučí jednou komplexní váhou na každou anténu, takže
dekodéry A, B a C i spektrum dostanou jeden lepší signál. Postup je převzatý
z fázování dvou antén v IonoSpotteru (OK1HRA).

<img src="docs/stereo-rx.png" alt="Okno Stereo RX" width="680">

- Zapíná se v **Settings → Channel: Stereo RX** (nebo zaškrtnutím v okně).
  Funguje se zvukovou kartou i s TCI, pokud levý a pravý kanál nesou dvě
  antény.
- **Mode**:
  - **Auto** (doporučeno): sečte obě antény pro nejvyšší SNR (MRC) a když je
    šum na obou anténách jeden koherentní zdroj (místní rušení), dá na něj
    null. Nikdy není horší než lepší anténa samotná.
  - **MRC**: jen sčítání, nikdy null.
  - **Null a signal**: potlačí signál na zadaném kmitočtu (šířka v Hz);
    nejsnáze **pravým klikem ve spektru** → *null the signal at …*.
    Potlačený signál je ve spektru označený červeně.
  - **Manual**: posuvníky fáze B proti A a poměru B / A, jako analogový
    fázovač. Pohnutím posuvníku se přepne na Manual.
  - **A + B**, **Antenna A only**, **Antenna B only**: pro srovnání.
  - **Null the stronger station on the pair**: když na našem kmitočtu sedí
    silnější stanice z jiného směru, tahle volba ji vynuluje a zbude ta
    slabší (i z pravého kliku ve spektru).
- Ukazatele: SNR na A, na B a na výstupu, zisk proti lepší anténě, co se
  právě používá (obě / A / B), koherence šumu a váha B proti A, i jako šipka
  (fázor). Zisk ukazuje i stavový řádek.
- **LED bary** SNR A, SNR B, SNR out a Gain: SNR −6 až +42 dB po 2 dB
  (červená pod 6 dB, žlutá 6–12 dB, zelená nad 12 dB); Gain −6 až +12 dB
  od bílé značky 0 dB (zelená doprava = kombinace pomáhá, červená doleva).
  Jeden segment drží špičku 2 s. SNR out a Gain svítí, jen když je na páru
  stanice.
- **Hold weight** převezme právě použitou váhu do ručního režimu.
- **Averaging**: časová konstanta odhadů (výchozí 1 s).
- Dvě samostatné zvukové karty mají každá svůj takt a fáze mezi nimi se
  točí; Auto to pozná a zůstane na lepší anténě. Nejlepší je jeden stereo
  vstup.
- Nastavení je v `ionotty.ini` (`div_mode`, `div_phase`, `div_ratio`,
  `div_null_hz`, `div_null_bw`, `div_tc`). Podrobnosti a měření:
  `docs/STEREO-RX.md`.

### Help
- **About**: verze, odkazy (klikací) a kontakt.

## 5. Volba „Logger“: který text jde ven

Stejný text jde do loggeru přes rozhraní MMTTY i do okna DXLogu přes UDP.

- **C** (výchozí, od 0.9.0 i pro starší nastavení): text z DeepRTTY. Chodí plynule, po
  pár znacích každého půl sekundy.
- **A** nebo **B**: text daného dekodéru, znak po znaku.
- **A+C**, **B+C**: živý text z A (B) a mezi jeho slova se vkládají slova
  z C na samostatném řádku. Když živý dekodér přes 1 s mlčí, text C plyne
  rovnou.

Když C běžet nemůže (je vypnuté, nebo je nastaveno jiné než 45,45 Bd /
170 Hz), jde do loggeru místo C text z A.

**Výstup z každého dekodéru (od 0.9.0):** v Settings → **Per decoder UDP**
může každý dekodér posílat svůj vlastní text na vlastní UDP port, nezávisle
na volbě Logger. Na každý port se pak dá připojit další okno, typicky další
okno „Ext RTTY decoder“ v DXLogu. Formát je stejný jako u hlavního výstupu
(`HELLO|IonoTTY 0.9.0 C`, `TXT|…`, `CALL|…`, `CLR|`), IP adresa je společná
s DXLog UDP. Výchozí porty: C 52061, A 52062, B 52063.

> [!TIP]
> Pro plynulý text zvolte **C**. A+C se hodí tehdy, když chcete vidět
> rychlý A a zároveň přesnější přepis z C.

## 6. Možnosti zapojení

### 6.1 Jen příjem, bez loggeru
Zvuk z rádia jde do zvukové karty, IonoTTY spustíte samostatně a dekódovaný
text čtete v jeho oknech. Ruční vysílání jde přes View → TX bar.

### 6.2 N1MM Logger+ (místo MMTTY)
1. *Config > Configure Ports, Mode Control, Winkey, etc.*, záložka
   *Digital Modes*: jako cestu k MMTTY zadejte `C:\IonoTTY\ionotty.exe`.
2. *Window > Digital Interface*, tam *Interface > MMTTY*.
3. N1MM spustí IonoTTY a ovládá ho: nastaví mark/space/rychlost, dostává
   text, spektrum a úroveň signálu. Makra N1MM vysílají přes IonoTTY.

![IonoTTY jako dekodér N1MM Logger+ (vlevo IonoTTY, vpravo okna N1MM)](docs/n1mm.png)

### 6.3 DXLog (místo MMTTY)
1. **Přejmenujte `ionotty.exe` na `mmtty.exe`.** Bez toho ho DXLog jako
   hlavní dekodér nepoužije.
2. *Options > RTTY Configuration*: jako dekodér vyberte MMTTY a zadejte cestu
   k `mmtty.exe`.
3. Okno dekodéru otevřete z menu *Windows*.

![IonoTTY s DXLogem: nahoře IonoTTY a GRITTY, dole okna DXLogu včetně „Ext RTTY decoder (IonoTTY)“](docs/dxlog.png)

### 6.4 DXLog + okno „Ext RTTY decoder“ (UDP)
Toto okno (Custom Form DLL ze složky `DXlog/` v repozitáři) ukazuje text
z IonoTTY a kliknutím na značku ji přenese do logovacího řádku.

1. Nainstalujte DLL podle `DXlog/docs/INSTALL.md`.
2. V DXLogu otevřete *Custom → Ext RTTY decoder*.
3. V IonoTTY: Settings → DXLog UDP → **Send text** zapnuto, IP `127.0.0.1`,
   port `52060`.
4. Port musí být stejný jako v `%APPDATA%\DXLog.net\ExtDecoder.ini`
   (`port=52060`). Pro DXLog na jiném PC zadejte jeho IP adresu.

Klik pravým tlačítkem na značku, která není v MASTER.SCP, nabídne nahoře
v menu podobné značky z MASTER.SCP (našeptávání); vybraná se přenese do
logovacího řádku.

**Vodopád a spektrum v DXLogu:** samostatné okno z vlastní DLL
(`DXLogExtWaterfall.dll`), v DXLogu *Custom → IonoTTY waterfall*. Ukazuje
stejný rozsah jako spektrum v IonoTTY, se značkami mark a space, a při
vysílání vlastní signál. Pravé tlačítko: vodopád, spektrum nebo obojí,
barvy, jas, kontrast, rychlost překreslování (přes vzdálenou plochu zvolte
pomalejší) a UDP port. Kolečko mění jas, Ctrl + kolečko kontrast, stupnici
mezi spektrem a vodopádem lze posouvat myší. V IonoTTY musí být zapnuto
Settings → DXLog waterfall → **Send spectrum**.

<img src="docs/dxlog-spektrum.png" alt="Okno IonoTTY waterfall v DXLogu: vlastní signál při vysílání" width="427">

<img src="docs/dxlog-call.png" alt="Okno Ext RTTY decoder: našeptávání značek po kliknutí pravým tlačítkem na značku" width="460">

Toto okno jde použít vedle hlavního dekodéru DXLogu, nebo i bez něj.

Chcete-li v DXLogu vidět text všech dekodérů zvlášť, zapněte v IonoTTY
**Per decoder UDP** (C 52061, A 52062, B 52063) a ke každému portu připojte
vlastní okno.

### 6.5 Vysílání FSK přes EasyFSK / TinyFSK / EasyFSK PLUS
1. Krabičku připojte přes USB. Klíčuje FSK a PTT rádia sama.
2. Settings → Transmit via: **EasyFSK / TinyFSK**, Box port (FSK): její COM port.
3. Tento COM port nesmí mít otevřený logger (CAT ani PTT).
4. Logger vysílá jako s MMTTY. IonoTTY pošle krabičce text a krabička sama
   dělá Baudot, časování, FSK, PTT a sekvencer PA.
5. Tlačítko **EasyFSK…** vedle portu (nebo Settings → EasyFSK box…) otevře
   nastavení krabičky: polaritu FSK (mark = HIGH / LOW) a časy PTT lead /
   tail a PA lead / tail v ms. Nahoře je vidět, co krabička právě hlásí
   (verze firmware, rychlost, polarita, časy). **Read from box** načte
   hodnoty z krabičky do polí, **Write to box** je uloží a pošle do
   krabičky. Prázdné pole = nechat hodnotu krabičky. Krabička si hodnoty
   drží v EEPROM; když se připojí krabička s jinými hodnotami, IonoTTY je
   nastaví znovu. Rychlost se řídí rychlostí RTTY (45,45 / 50 / 75 Bd).
   Časy PTT / PA umí firmware 2.2.0 a novější.

### 6.6 SDR přes TCI (ExpertSDR2/3 a další)
1. V SDR zapněte TCI server (výchozí port 40001).
2. Settings → Receive from: **TCI** (zvuk z SDR místo zvukové karty),
   a/nebo Transmit via: **TCI (AFSK)**.
3. TCI server: `localhost:40001`, nebo IP adresa PC se SDR.
4. Mód (DIGU/DIGL) a výkon nastavte v SDR.
5. Když se nedaří spojit, otevřete **TCI log >>**. Ukáže chybu spojení,
   příkazy a souhrn zvuku každých 5 s.

Příjem i vysílání přes TCI jde použít i zvlášť, třeba příjem ze zvukové karty
a vysílání přes TCI.

### 6.7 AFSK ze zvukové karty
1. Rádio přepněte do **LSB** (podle rádia DIGL, LSB-D, DATA-L). Vysílá se
   na stejných tónech jako příjem: mark 2125, space 2295 Hz (nebo jiný
   preset). Vysoké tóny jsou lepší, jejich harmonické padnou mimo filtr SSB.
   Kdo vysílá v USB, zapne **Rev** (otočí příjem i vysílání, jako v MMTTY).
2. Settings → Transmit via: **Sound card (AFSK)**, pak tlačítko
   **Sound card…** vedle (nebo Settings → Sound card AFSK…).
3. **Audio output**: zvuková karta rádia (USB codec nebo interface).
   **Channel**: obě strany, nebo jen levá / pravá.
4. **PTT**:
   - **None**: VOX rádia, nebo PTT klíčuje logger. N1MM: Configurer →
     Hardware → port rádia → Set → *PTT via Radio Command Digital Mode*.
   - **COM port RTS / DTR / RTS + DTR**: druhý virtuální COM rádia (např.
     Yaesu FTdx101 „Standard“, Kenwood TS-890), nebo USB-sériový interface.
     Port nesmí mít otevřený logger. Icom (IC-7300, IC-7610) má jen jeden
     COM, ten drží logger kvůli CATu: tam nechte PTT na loggeru.
   - **EasyFSK / TinyFSK box (PTT + PA)**: krabička jen klíčuje PTT a PA
     sekvencer. Port je v Settings (Box port (FSK)), časy PTT / PA v okně
     EasyFSK. Tóny začnou až po PA lead + PTT lead krabičky. FSK výstup
     krabičky nemusí být zapojený.
5. **Level** a **Tune**: Tune vysílá čistý mark (nejdéle 15 s). Úroveň
   nastavte tak, aby rádio neukazovalo ALC, výkon řiďte výkonem rádia.
   Ve Windows na tomto výstupu vypněte zvukové efekty (vylepšení) a nechte
   hlasitost výstupu pevnou.
6. Ticho s PTT před tóny a po nich nastavíte v Settings (PTT lead / tail ms).
   Tón začne hned zarážkou (1,5 bitu mark) a skončí posledním stop bitem.
7. PTT se pustí až po dohrání zvuku z bufferu (obvykle 50–100 ms), takže se
   poslední znak neusekne. Stop nebo Esc z loggeru utne tóny hned, PTT
   ale ještě drží po dobu PTT tail a do dohrání bufferu.
8. **Using VAC (PTT +300 ms)**: zaškrtněte, když jde zvuk přes virtuální
   kabel (VAC) do SDR. SDR čte kabel jen během TX, takže by v něm po
   puštění PTT zůstal konec textu a vyšel by na začátku dalšího vysílání.
   PTT pak zůstane o 300 ms déle po posledním tónu, i po Stop / Esc.

### 6.8 Vysílání FSK přes WinKeyer 3.1
WinKeyer od K1EL s firmwarem **3.1 nebo novějším** umí klíčovat RTTY FSK
(WKUSB, WKmini, WK3 a další s čipem WK3). Kabel k rádiu má zem, **FSK** a
**PTT**; zapojení a piny popisuje [manuál WKUSB od K1EL](https://k1elsystems.com/files/WKUSB_Manual_v1.3.pdf).
1. Settings → Transmit via: **WinKeyer 3.1 (FSK)**, Box port (FSK): COM port
   WinKeyeru. Port nesmí mít otevřený logger (CW přes WinKeyer v loggeru
   vypněte).
2. IonoTTY otevře WinKeyer v host módu (1200 Bd), přečte verzi a zapne RTTY:
   rychlost podle RTTY rychlosti (45,45 / 50 / 75 / 100 Bd), echo
   odvysílaných znaků a PTT lead / tail (po 10 ms, nejvýš 2500 ms; stejné
   hodnoty jsou v Settings i v okně WinKeyer…). Časuje je WinKeyer sám.
   Stav je vidět v řádku pod textem TX (např. „WinKeyer COM5 ready,
   version 3.1 rev 2").
3. Tlačítko **WinKeyer…** vedle portu (nebo Settings → WinKeyer…): diddle
   (nic / blanky / LTRS, výchozí LTRS), stop bity (1,5 nebo 2, 1 stop bit
   WinKeyer neumí), **Reverse** (když rádio klíčuje mark a space obráceně),
   **FSKMAP** (když jsou v kabelu prohozené piny PTT a FSK), PTT lead / tail
   a **USOS**.
   USOS patří k vysílání (po mezeře znovu pošle FIGS), UOS v hlavním okně
   k příjmu: zapnuté můžou být obě. USOS nechte zapnuté, jinak stanice
   s UOS přečtou „599 001“ jako „599 PPQ“.
4. FIGS / LTRS přidává WinKeyer sám; konec řádku pošle jako CR CR LF LTRS.
   Stop / Esc z loggeru vyprázdní buffer WinKeyeru a vysílání hned ukončí.

### 6.9 Vysílání FSK přes microHAM
Rozhraní microHAM (microKEYER, MK2R a další s kanálem FSK) klíčují FSK přes
virtuální port, který vytvoří microHAM Router.
1. V Routeru vytvořte virtuální port, přiřaďte ho kanálu **FSK** a zaškrtněte
   vedle něj **PTT** (PTT jde po lince RTS). „Strict bps“ nechte vypnuté.
2. Settings → Transmit via: **microHAM (FSK)**, Box port (FSK): tento port.
   Logger ho nesmí mít otevřený.
3. PTT lead / tail se berou ze Settings. Rychlost je podle RTTY rychlosti,
   vždy 5 bitů a 1,5 stop bitu.
4. Když rádio klíčuje mark a space obráceně, otočte polaritu v Routeru nebo
   v rádiu. **Rev** v IonoTTY na FSK z microHAM vliv nemá.
5. Stop / Esc z loggeru ukončí vysílání hned.

Volba je určená pro microHAM. Obyčejné převodníky USB–COM často neumí
45 Bd s 5 bity; stav „cannot open“ pod textem TX znamená, že port je
obsazený nebo takové nastavení odmítl.

## 7. Řešení problémů

| Problém | Co zkusit |
|---|---|
| Nic se nedekóduje | zkontrolujte zvukovou kartu a kanál; signál ve spektru musí být mezi M a S; zapněte AFC |
| Text je obrácený nesmysl | zkuste Rev |
| C nic nepíše | C umí jen 45,45 Bd / 170 Hz; zkontrolujte, že je zapnuté v menu Decode |
| C píše pozdě a po dávkách | PC nestíhá: Decode → C: low CPU; varování je v logu v Settings |
| TCI se nespojí | TCI log >>; je v SDR zapnutý TCI server a souhlasí port? |
| DXLog okno je prázdné | stejný port v IonoTTY a v `ExtDecoder.ini`, firewall, Send text zapnuto |
| DXLog nepoužívá IonoTTY | přejmenovat na `mmtty.exe` |
| EasyFSK nevysílá | správný COM port, port nemá otevřený logger; krabička po zapnutí pošle `cmd:` |
| AFSK: rádio nevysílá | Sound card…: řádek stavu dole v hlavním okně ukáže „cannot open“ u výstupu nebo PTT portu; COM port nesmí držet logger |
| AFSK: protistanice čte nesmysl | rádio v USB: zapněte Rev, nebo přepněte rádio do LSB |
| AFSK: široký signál, ALC | snižte Level (Tune), vypněte zvukové efekty Windows, kompresor v rádiu vypnout |

## 8. Příklad komunikace s okny DXLogu

### 8.1 Okno „Ext RTTY decoder“ (UDP, port 52060)

IonoTTY posílá UDP datagramy, na nic nečeká a nic neposlouchá. Každá zpráva
je řádek `PŘÍKAZ|data` ukončený znakem LF. Nový řádek uvnitř textu se posílá
jako dva znaky `\` a `n`.

Text se odesílá po mezeře nebo konci řádku, nejpozději 150 ms po prvním
čekajícím znaku, nebo když čeká 200 znaků.

Příklad průběhu, když IonoTTY dekóduje `CQ TEST OK2ZAW`, uživatel dvojklikne
na značku a pak smaže okno:

```
čas      datagram (co přijde na UDP port 52060)
0,000 s  HELLO|IonoTTY 0.10.0↵           ← start programu / zapnutí Send text
2,400 s  TXT|CQ ↵                       ← po mezeře, mezera zůstává
2,550 s  TXT|TE↵                        ← 150 ms bez mezery
2,850 s  TXT|ST ↵
3,700 s  TXT|OK2ZAW\n↵                  ← konec řádku z dekodéru = znaky \ a n
5,100 s  CALL|OK2ZAW↵                   ← dvojklik na značku v IonoTTY
7,000 s  CLR|↵                          ← Clear okna, které jde do loggeru
```

(`↵` je bajt LF, který zprávu ukončuje.)

Okno v DXLogu text skládá za sebe, `\n` zalomí řádek, `CALL` vloží značku
do logovacího řádku a `CLR` smaže okno. `TX|…` nese odvysílaný text
(kódovaný stejně jako `TXT`); okna od verze 1.5.0 ho píší jinou barvou,
starší ho ignorují.

Kontrola bez DXLogu: zavřete okno v DXLogu a spusťte

```
python -c "import socket;s=socket.socket(2,2);s.bind(('127.0.0.1',52060));[print(s.recv(2000)) for _ in iter(int,1)]"
```

Vypíše se např. `b'HELLO|IonoTTY 0.10.0\n'`, `b'TXT|CQ \n'` a tak dále.

### 8.2 Hlavní dekodér DXLogu / N1MM (rozhraní MMTTY)

Logger a IonoTTY si posílají zprávy Windows s registrovaným názvem `"MMTTY"`
a sdílí paměť `COMARRAY` (spektrum, verze, přetečení). Zjednodušený průběh:

```
logger → spustí  mmtty.exe -r -m -h<okno loggeru> -C<sdílená paměť>
IonoTTY → logger  TXM_THREAD, TXM_HANDLE, TXM_START     (každých 0,5 s)
logger  → IonoTTY RXM_HANDLE                            (handshake hotový)
logger  → IonoTTY RXM_SETMARK 2125, RXM_SETSPACE 2295, RXM_SETBAUD 45,45
IonoTTY → logger  TXM_MARK, TXM_SPACE, TXM_BAUD          (potvrzení)
IonoTTY → logger  TXM_LEVEL (každých 100 ms), spektrum v arrayFFT
IonoTTY → logger  TXM_CHAR 'C', TXM_CHAR 'Q', TXM_CHAR ' ', …  (dekódovaný text)

vysílání (makro):
logger  → IonoTTY RXM_PTT 2                             (zapnout TX)
logger  → IonoTTY RXM_CHAR 'C', 'Q', ' ', 'T', …
logger  → IonoTTY RXM_PTT 1                             (po dovysílání zpět na RX)
IonoTTY → logger  TXM_PTTEVENT 1 … TXM_PTTEVENT 0        (TX začal / skončil)

ukončení:
logger  → IonoTTY RXM_EXIT
```

`RXM_PTT 0` (nebo 5) vysílání okamžitě přeruší a zahodí zbylý text. Kolik
textu ještě čeká, je ve sdílené paměti (`txBuffCount`).

## 9. Příklad komunikace s EasyFSK / TinyFSK

Krabička je na COM portu 9600 Bd, 8-N-1. IonoTTY jí posílá ASCII:

| IonoTTY posílá | význam |
|---|---|
| `[` | zapni TX (PTT) |
| text | znaky k odvysílání (krabička je převede do Baudotu) |
| `]` | po dovysílání textu zpět na příjem |
| `\` | okamžitě zpět na příjem, zbytek textu zahoď |
| `~4` / `~5` / `~7` | rychlost 45,45 / 50 / 75 Bd (jen když se změní, ukládá se do EEPROM) |

Krabička vrací **ozvěnu** každého odvysílaného znaku a po vypnutí PTT
napíše na samostatný řádek `cmd:`. Totéž pošle po zapnutí napájení.
IonoTTY podle ozvěny ví, co už odešlo, a podle `cmd:` pozná konec
vysílání (pak pošle loggeru `TXM_PTTEVENT 0`).

Příklad, když logger odvysílá makro `CQ TEST OK2ZAW` a pak dá RX:

```
směr          data na COM portu
IonoTTY → box [                    ← RXM_PTT 2 od loggeru: PTT zapnout
IonoTTY → box CQ TEST OK2ZAW       ← RXM_CHAR od loggeru
IonoTTY → box ]                    ← RXM_PTT 1: po dovysílání zpět na RX
box → IonoTTY CQ TEST OK2ZAW       ← ozvěna, znak po znaku, jak odchází do éteru
box → IonoTTY ↵cmd:↵               ← PTT vypnuto, vysílání skončilo
```

Přerušení uprostřed (např. Esc v loggeru, `RXM_PTT 0`):

```
IonoTTY → box [CQ TEST OK2Z…
IonoTTY → box \                    ← okamžitě RX, zbytek se zahodí
box → IonoTTY CQ TE↵cmd:↵
```

Změna rychlosti na 50 Bd z loggeru (`RXM_SETBAUD`):

```
IonoTTY → box ~5
```

Krabička znaky, které ITA2 nemá, vynechá. Malá písmena převede na velká.
Přepínání LTRS/FIGS a 1,5 stop bitu řeší sama.

## 10. Soubory

| Soubor | Co obsahuje |
|---|---|
| `ionotty.exe` | program |
| `ionotty.ini` | nastavení (vedle EXE) |
| `MASTER.SCP` | seznam značek pro návrhy (vedle EXE, volitelné) |
| `cty.dat` | prefixy zemí pro kontrolu značek (vedle EXE, volitelné) |
| `lotw-user-activity.csv` | uživatelé LoTW (vedle EXE, volitelné) |
| `deeprtty.NOTICE` | licence vah DeepRTTY (MIT) |
| `testhost.exe` | emulovaný logger pro zkoušku bez N1MM/DXLog |
| `decode_wav.exe` | dekóduje WAV soubor z příkazové řádky (`IONOTTY_DEC=A/B/C`) |
| `WAV-test/` (na GitHubu) | testovací nahrávky s referenčním textem |

Kontakt a připomínky: honza@ok2zaw.com, https://github.com/ok2zaw/IonoTTY

VY73 Jan OK2ZAW
