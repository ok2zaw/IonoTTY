# Dekódovací okna pro DXLog.net: instalace a nastavení

[English](INSTALL.md) · [Česky](INSTALL_cs.md) · [Deutsch](INSTALL_de.md)

Dvě přídavná okna pro DXLog (*Custom Forms*), která zobrazují dekódovaný RTTY text z **IonoTTY** a **GRITTY** přímo v DXLog.net. Kliknutím na značku nebo číslo je přeneseš do vstupního řádku.

![DXLog s okny IonoTTY a GRITTY](img/dxlog1.png)

*Vpravo dole: Ext RTTY decoder (IonoTTY) a Ext RTTY decoder (GRITTY) vedle vestavěných oken MMTTY a 2Tone. Značky mají barevné pozadí: modrá = nová, šedá = už v logu.*

## Dvě možnosti instalace

| | Možnost 1: zkopírovat DLL | Možnost 2: kompilace přes .NET |
|---|---|---|
| Co uděláš | Zkopíruješ hotovou DLL z GitHubu | Zkompiluješ DLL na svém PC pomocí `build.bat` |
| Co potřebuješ | Nic navíc | .NET SDK 8 |
| Čas | 1 minuta | asi 5 minut napoprvé |
| Kdy použít | Obvykle: stejná nebo podobná verze DXLogu | DLL se nenačte, nebo po velké aktualizaci DXLogu |

> [!TIP]
> Nejdřív zkus **možnost 1**. Možnost 2 použij, jen když se okno ve tvé verzi DXLogu neotevře.

## Možnost 1: zkopírovat hotovou DLL

DLL najdeš ve složce [`DXlog/release`](https://github.com/ok2zaw/IonoTTY/tree/main/DXlog/release) na GitHubu:

| Soubor | Okno v menu Custom |
|---|---|
| `DXLogExtDecoder.dll` | Ext RTTY decoder (IonoTTY), IonoTTY UDP A, IonoTTY UDP B |
| `DXLogExtDecoder_gritty.dll` | Ext RTTY decoder (GRITTY) |
| `DXLogExtWaterfall.dll` | IonoTTY waterfall (vodopád a spektrum) |

1. **Zavři DXLog.**
2. Stáhni jednu nebo obě DLL: otevři soubor na GitHubu a klikni na **Download raw file**.
3. Pokud Windows stažený soubor zablokuje, klikni na něj pravým tlačítkem, zvol **Vlastnosti** a zaškrtni **Odblokovat**.
4. Otevři `%APPDATA%\DXLog.net\` (napiš to do adresního řádku Průzkumníka). Pokud tam není podsložka `CustomForms`, vytvoř ji.
5. Zkopíruj DLL do `%APPDATA%\DXLog.net\CustomForms\`.
6. Spusť DXLog. Otevři **Custom → Ext RTTY decoder (IonoTTY)** a/nebo **Custom → Ext RTTY decoder (GRITTY)**.

> [!NOTE]
> Přenášíš okna na jiný PC? Zkopíruj i `ExtDecoder.ini` a `ExtDecoder_gritty.ini` z `%APPDATA%\DXLog.net\`. Zachováš tak barvy, písmo, porty i cestu k MASTER.SCP.

## Možnost 2: kompilace přes .NET

Postup proveď na Windows PC, kde je nainstalovaný DXLog. Visual Studio není potřeba.

1. Nainstaluj [.NET SDK 8](https://dotnet.microsoft.com/download) (x64).
2. Stáhni tento repozitář (**Code → Download ZIP**) a rozbal ho.
3. **Zavři DXLog.**
4. Dvakrát klikni na `DXlog\IonoTTY\build.bat` a/nebo `DXlog\Gritty\build_gritty.bat`. Každý skript:
   - najde DXLog v `C:\Program Files (x86)\DXLog.net` (nebo `C:\Program Files\DXLog.net`),
   - sestaví DLL (x86, .NET Framework 4.8) proti tvé verzi DXLogu,
   - zkopíruje ji do `%APPDATA%\DXLog.net\CustomForms\`.
5. Spusť DXLog a otevři okna z menu **Custom**.

> [!NOTE]
> První sestavení stahuje referenční knihovny .NET Framework 4.8, takže potřebuje internet. Pokud máš DXLog nainstalovaný jinde, uprav v BAT souboru řádek `set DXLOG=...`.

## Připojení dekodérů

| Okno | Spojení | Nastavení |
|---|---|---|
| IonoTTY | UDP `127.0.0.1:52060` | V IonoTTY nastav cíl pro DXLog na `127.0.0.1` a port `52060`. |
| IonoTTY UDP A | UDP `127.0.0.1:52062` | Dekodér A v IonoTTY posílá na port `52062`. |
| IonoTTY UDP B | UDP `127.0.0.1:52063` | Dekodér B v IonoTTY posílá na port `52063`. |
| GRITTY | TCP `127.0.0.1:7500` | Spusť GRITTY na stejném PC. Okno se připojí samo a při výpadku se každé 3 s připojuje znovu. V titulku je vidět *connected* nebo *waiting for GRITTY*. |

**IonoTTY na jiném počítači** (Mac, jiné PC, i přes routovanou LAN): pravým tlačítkem v okně zapni **Receive from the network** (`lan=1` v jeho `.ini`). Okno pak poslouchá na všech síťových rozhraních, ne jen na `127.0.0.1`. V IonoTTY zadej jako cíl pro DXLog IP adresu tohoto PC. Ve Windows firewallu povol pro DXLog.net příslušný port (UDP 52060, 52062, 52063); když jsou počítače v různých podsítích, pravidlo nesmí být omezené na místní podsíť. Každé okno se zapíná zvlášť.

Okna **IonoTTY UDP A** a **B** fungují stejně jako okno IonoTTY, každé má vlastní port a vlastní soubor nastavení (`ExtDecoder_A.ini`, `ExtDecoder_B.ini`). Port je vidět v titulku okna. Jiný port nastavíš klíčem `port=` v `.ini` souboru daného okna (viz níže).

## Práce s oknem

| Akce | Výsledek |
|---|---|
| **Klik na značku** | Vymaže vstupní řádek (Alt+W) a zapíše značku. |
| **Klik na číslo** (např. `015`) | Zapíše číslo spojení. Stojí-li kurzor v poli značky nebo RST, skočí nejdřív na další pole; jinak přepíše pole s kurzorem (číslo spojení, zóna…). |
| **Ctrl+klik na libovolné slovo** | Přepíše aktuální pole tímto slovem (jméno, stát…). |
| **Klik na číslo s chybou** (např. `1T4`) | Opraví chybu přeřazení písmena/číslice v RTTY (QWERTYUIOP = 1234567890) a zapíše `154` do aktuálního pole. |
| **Shift+klik na řádek QTC** | Vyplní Time, Call a Serial v okně QTC v DXlogu (WAE), viz níže. |
| **Shift+klik na jiné slovo** | Vynutí převod písmen na číslice (`TOO` → `599`) a zapíše do aktuálního pole. |
| **Posun nahoru** | Okno přestane sledovat nový text, takže si můžeš číst. Když sjedeš dolů, začne zase posouvat samo. |
| **Tlačítko Pauza** (vpravo nahoře, nebo mezerník) | Zastaví text, takže si ho můžeš v klidu přečíst a vybrat. Nový text čeká v bufferu, oranžové tlačítko ukazuje, kolik znaků čeká. Dalším klikem (Play) se čekající text doplní. |

> [!IMPORTANT]
> Alt+W maže celý vstupní řádek. Vždy klikni **nejdřív na značku** a **potom na číslo**.

### Speciální znaky a QTC (WAE)

Slova se dělí i na speciálních znacích jako `- = ' ? ! " ( )`, takže u `599-015` nebo `1300-DL1ABC-015` jde kliknout na každou část zvlášť. Lomítko ve značce zůstává (`OK2ZAW/P`). Jinde slovo také dělí, takže `QTC 3/10` dá `3` nebo `10`.

Pro příjem QTC ve WAE otevři v DXlogu okno QTC (**Alt+L**) a postav kurzor do pole **Time** prvního řádku. Pak:

- Se zapnutou volbou **QTC – mouse right button** (v menu pravého tlačítka nebo pod tlačítkem **≡** vlevo od pauzy): **pravé tlačítko** na řádku QTC nebo na hlavičce série dělá totéž co Shift+klik. Na neznámé značce ukáže návrhy; menu s nastavením se pak otevře jen tlačítkem ≡.
- **Shift+klik na hlavičku série** `QTC 3/10` s kurzorem v poli **Gr/Num**: napíše `3/10` a Tab.
- **Shift+klik na řádek QTC**, např. `1300 DL1ABC 015`, `1300-DL1ABC-015` nebo `1300/DL1ABC/015`. Klikněte kamkoli na QTC: najde se i se šumem na stejném řádku, při víc QTC na jednom řádku (Shift+klik na to, které chcete) i se zkráceným časem (`19 DL1ABC 015` vezme hodinu z QTC nad ním). Okno napíše Time, Tab, Call, Tab, Serial, Tab, takže DXlog přeskočí na další řádek QTC. Chyby přeřazení písmena/číslice v čase a čísle se opraví. QTC nikdy nejde do vstupního řádku: když okno QTC není otevřené (nebo je aktivní hlavní okno), klik na QTC jen pípne.
- Nebo klikej na části jednu po druhé. Značka při otevřeném okně QTC nepoužije Alt+W, jen přepíše aktuální pole.

Okno si pamatuje poslední aktivní okno QTC a vrací do něj fokus. Když se vrátíš do hlavního okna DXlogu, kliky jdou zase do vstupního řádku.

## Zvýraznění značek

Každá značka v textu dostane **barevné pozadí**:

| Pozadí (výchozí) | Význam |
|---|---|
| **Modrá** `#00468C` | Nová značka (a je v MASTER.SCP, pokud je kontrola zapnutá). |
| **Šedá** `#6E6E6E` | Značka už je v aktuálním logu DXLogu **na pásmu, na kterém právě jsi** (stanice spojená jen na jiném pásmu zůstane modrá). Okno se aktualizuje po každém uloženém spojení a po přepnutí pásma. |
| **Oranžová** `#965000` | Značka není v MASTER.SCP, nejspíš jde o chybu dekódování. |

V okně GRITTY jsou **nejisté znaky** (GRITTY je označuje jako weak) zobrazené šedým písmem. Dodatečné opravy z GRITTY přepisují znaky, které už jsou na obrazovce.

**MASTER.SCP (databáze značek):** okno používá stejný soubor jako DXLog. Hledá ho v `%APPDATA%\DXLog.net\Database\` (sem DXLog stahuje databáze), potom v `%APPDATA%\DXLog.net\`, ve složce programu DXLog a nakonec jakýkoli `*.scp` pod `%APPDATA%\DXLog.net\`. Jiný soubor vybereš přes **Select MASTER.SCP file…**. V menu pod pravým tlačítkem je stavový řádek, např. *SCP: 45 000 calls – cesta* nebo *MASTER.SCP not found*.

**Našeptávání značek:**
- **Najetí myší** na značku: bublina ukáže, jestli je značka v logu a v MASTER.SCP. U neznámé značky nabídne podobné značky z MASTER.SCP (*Did you mean…*).
- **Pravé tlačítko** na neznámé (oranžové) značce: návrhy se objeví nahoře v menu. Kliknutím návrh zapíšeš do vstupního řádku.

![Našeptávání značek z MASTER.SCP v menu pod pravým tlačítkem](img/dxlog_call.png)

*Pravé tlačítko na EA4PY: nahoře podobné značky z MASTER.SCP, uprostřed stavový řádek SCP (50 019 značek z `%APPDATA%\DXLog.net\Database\MASTER.SCP`). Barvy jsou v tomto příkladu změněné v menu.*

## Vzhled a nastavení

**Pravým tlačítkem** v okně otevřeš menu (položky jsou anglicky):

| Položka menu | Co dělá |
|---|---|
| Background color… | Barva pozadí okna. |
| Text color… | Barva dekódovaného textu. |
| My TX text color… | Jen okna IonoTTY: barva textu, který sám vysíláš. |
| My TX text color – automatic | Jen okna IonoTTY: zpět na výchozí barvu (oranžová na tmavém pozadí, hnědá na světlém). |
| Font and size… | Písmo a velikost (nejlépe neproporcionální, např. Consolas). |
| Larger font / Smaller font | Zvětší nebo zmenší písmo o krok. Totéž dělá **Ctrl + kolečko myši**. |
| Highlight callsigns | Zapne nebo vypne barevné pozadí značek. |
| Check against MASTER.SCP | Zapne nebo vypne oranžové označení „není v SCP“. |
| Select MASTER.SCP file… | Výběr souboru SCP pro kontrolu. |
| Callsign color… | Pozadí nových značek. |
| Callsign color – already in log… | Pozadí značek, které už jsou v logu. |
| Callsign color – not in SCP… | Pozadí značek, které chybí v MASTER.SCP. |
| Uncertain characters color… | Jen okno GRITTY: barva písma nejistých znaků. |
| Log raw GRITTY data to file | Jen okno GRITTY: zapisuje vše, co GRITTY posílá, do `%APPDATA%\DXLog.net\ExtDecoder_gritty_raw.log` (pro hledání chyb). |
| Show raw log file | Jen okno GRITTY: otevře složku se záznamem. |
| Clear window | Smaže všechen text v okně. |

Všechna nastavení se ukládají automaticky, pro každé okno do vlastního souboru v `%APPDATA%\DXLog.net\`:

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

| Klíč | Význam |
|---|---|
| `port` | IonoTTY: UDP port (52060). GRITTY: TCP port (7500). |
| `host` | Jen GRITTY: adresa PC, na kterém GRITTY běží (127.0.0.1). |
| `wipekey` | Klávesa pro vymazání vstupního řádku v syntaxi SendKeys (`%w` = Alt+W). |
| `backcolor`, `forecolor` | Barva pozadí a textu okna. |
| `txcolor` | Jen IonoTTY: barva textu, který sám vysíláš (prázdné = automaticky). |
| `fontname`, `fontsize` | Písmo a velikost. |
| `highlight`, `usescp` | Zvýraznění značek a kontrola MASTER.SCP (1 = zapnuto, 0 = vypnuto). |
| `callback`, `dupeback`, `unknownback` | Pozadí nových značek / značek v logu / značek mimo SCP. |
| `scpfile` | Cesta k MASTER.SCP (prázdné = hledat automaticky). |
| `weakcolor` | Jen GRITTY: barva písma nejistých znaků. |
| `rawlog` | Jen GRITTY: 1 = zapisovat surová data z GRITTY do `ExtDecoder_gritty_raw.log`. |

Na řádek s hodnotou nepiš komentář.

## Řešení problémů

| Problém | Řešení |
|---|---|
| Chybí menu **Custom** | DLL není v `%APPDATA%\DXLog.net\CustomForms\`, nebo DXLog nebyl restartován. |
| Chyba při otevření okna | DLL byla sestavena pro jinou verzi DXLogu. Použij **možnost 2**. |
| Okno IonoTTY zůstává prázdné | Zkontroluj, že port je stejný v IonoTTY i v `.ini` daného okna (52060, A = 52062, B = 52063). Zkontroluj firewall. |
| V titulku je *port … is busy* | Port už používá jiný program nebo okno. Změň `port=` v `.ini` daného okna. |
| Okno GRITTY ukazuje *waiting for GRITTY* | GRITTY neběží, nebo používá jiný TCP port než `ExtDecoder_gritty.ini`. |
| Značky nejsou zvýrazněné | Zapni **Highlight callsigns** v menu pod pravým tlačítkem. |
| Žádné oranžové značky ani návrhy | Stavový řádek v menu ukazuje *MASTER.SCP not found*. Aktualizuj databáze v DXLogu (*Options → Data files → Update database*) nebo vyber soubor přes **Select MASTER.SCP file…**. |
| Text z GRITTY je divný (zdvojená písmena, krátké řádky) | Zapni **Log raw GRITTY data to file**, nech běžet minutu a pošli `ExtDecoder_gritty_raw.log` autorovi. |

> [!WARNING]
> DXLog nemá zdokumentované API pro vstupní řádek, proto okna posílají stisky kláves. Pokud v tu chvíli převezme fokus jiný program, text se může zapsat tam.
