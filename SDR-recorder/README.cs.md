# Nahrávání RTTY provozu z Red Pitaya STEMlab 125-14

*[English](README.md) · Česky*

Sada skriptů, která z Red Pitaye s aplikací Pavla Demina
[SDR receiver compatible with HPSDR](https://pavel-demin.github.io/red-pitaya-notes/sdr-receiver-hpsdr/)
nahrává až 8 pásmových výřezů najednou a ukládá je po hodinách jako IQ soubory.

Nahrávky slouží jako testovací materiál z reálného provozu pro dekodér
[IonoTTY](../README.md): z IQ souboru se dá kdykoli vyrobit audio pro libovolnou
stanici v pásmu a dekodér na něm zkoušet opakovaně (viz `WAV-test/`).

Stažení: celou složku `SDR-recorder` (všechny soubory níže) si ulož do jedné složky na PC.

| Soubor | K čemu je |
|---|---|
| `rtty_rec.py` | nahrávač: HPSDR klient bez GUI, ladí přijímače, zapisuje hodinové WAV soubory |
| `config.toml` | nastavení: IP, vzorkování, adresář, pásma (rozsahy) |
| `preview.py` | webový náhled spektra a vodopádu (načítá ho nahrávač) |
| `hdsdr_convert.py` | převod nahrávky na 16 bit / 24 bit extensible / float pro HDSDR a jiné programy |
| `iq2audio.py` | z IQ nahrávky udělá SSB audio WAV pro fldigi / MMTTY / vlastní dekodér |
| `fake_hermes.py` | simulátor Red Pitaye, umožní vyzkoušet vše bez hardwaru |
| `install_task.ps1` | Windows: zaregistruje trvalý běh na pozadí (Plánovač úloh) |
| `start_rtty_rec.bat` | Windows: ruční spuštění v okně |
| `rtty-rec.service` | ukázková služba systemd pro nepřetržitý běh na Linuxu |

## Jak to funguje

Demin emuluje modul Hermes s **8 přijímači (DDC)**, 0 až 61,44 MHz, výstup
48 / 96 / 192 kS/s IQ, protokol HPSDR Protocol 1 (Metis, UDP port 1024).
`rtty_rec.py` se chová jako klient (PowerSDR, Quisk…), ale nic nezobrazuje:
naladí přijímače na zadané kmitočty a každý přijímač zapisuje do vlastního souboru.

Výchozí pásma (IARU R1, RTTY/digi úseky), každé pokrývá ±24 kHz:

| Přijímač | Střed | Pokrytí |
|---|---|---|
| 80m | 3585 kHz | 3561 – 3609 kHz |
| 40m | 7045 kHz | 7021 – 7069 kHz |
| 20m | 14085 kHz | 14061 – 14109 kHz |
| 15m | 21090 kHz | 21066 – 21114 kHz |
| 30m, 17m, 12m, 10m | 10135 / 18100 / 24920 / 28090 kHz | v configu připravené, vypnuté |

Rozsah lze místo středu zadat i jako `range_khz = [14080, 14100]`.

### Rozvrh: přes den a v noci jiná pásma

Každé pásmo má v `config.toml` volbu `active`:

* `"always"`: nahrává pořád (výchozí, nastaveno pro 20 m),
* `"day"`: jen ve dne (nastaveno pro 15 m),
* `"night"`: jen v noci (nastaveno pro 80 a 40 m),
* seznam pevných oken v UTC, např. `active = ["16:00-08:00"]` (i přes půlnoc) nebo `["06:00-09:00", "15:00-20:00"]`.

Den a noc se počítají z východu a západu slunce pro polohu v sekci `[schedule]`
(výchozí je střed ČR, zadej svůj QTH). Každé pásmo může okno posunout:

* `start_offset_minutes`: posun začátku (den: vůči východu, noc: vůči západu),
* `end_offset_minutes`: posun konce (den: vůči západu, noc: vůči východu); záporné číslo znamená dřív.

Výchozí rozvrh:

| Pásmo | Nahrává |
|---|---|
| 20 m | pořád |
| 15 m | od východu do 1 h po západu slunce |
| 80 m | od západu do východu slunce |
| 40 m | od západu do 2 h po východu slunce |

Rozvrh na dnešek a zítřek si vypíšeš bez spuštění nahrávání:

```
py rtty_rec.py --plan 2
```

Pro 9. 12. v ČR to vychází: 80 m 14:58 – 06:44 UTC, 40 m 14:58 – 08:44 UTC, 15 m 06:44 – 15:58 UTC.
Pásmo se zapne nebo vypne nejpozději do minuty od změny; zapnuté pásmo začne nový soubor,
který skončí na nejbližší celé hodině. Přijímače v Red Pitayi běží pořád, rozvrh řídí jen zápis na disk.

## Proč IQ a ne audio

Doporučuji ukládat **IQ při 48 kS/s, 24 bit** (to skript dělá):

* Jeden soubor obsahuje celý RTTY úsek pásma (asi 42 kHz užitečně), tedy desítky stanic najednou.
* Kmitočet, šířku filtru, USB/LSB, AFC i chybné naladění si zvolíš až při zpracování; dekodér můžeš
  zkoušet opakovaně na stejném signálu s různým naladěním.
* 24 bit jsou přímo data z FPGA bez přepočtu, takže se neztratí slabé signály ani dynamika.
* Audio pro konkrétní stanici kdykoli vyrobí `iq2audio.py`.

Audio (3 kHz) by bylo asi 30× menší, ale zachytí jen jednu „naladěnou" stanici a nejde už přeladit.

### Místo na disku (bez komprese)

| Vzorkování | 1 přijímač / h | 6 přijímačů / h | 6 přijímačů / den |
|---|---|---|---|
| 48 kS/s | 1,04 GB | 6,2 GB | 149 GB (výchozí rozvrh 4 pásem: asi 69 GB v zimě) |
| 96 kS/s | 2,1 GB | 12,4 GB | 299 GB |
| 192 kS/s | 4,1 GB | 24,9 GB | 597 GB |

`compress = "flac"` v configu po uzavření každé hodiny soubor bezztrátově zkomprimuje
programem `flac` (musí být nainstalovaný). Úsporu na šumových IQ datech odhaduji na 20 až 40 %,
na reálném signálu jsem ji neměřil. Skript před každým novým úsekem kontroluje volné místo
(`min_free_gb`) a při nedostatku se zastaví.

96 kS/s se hodí, jen když chceš pokrýt širší kus pásma, např. 20 m při závodě (14080 – 14150).

## 1. Příprava Red Pitaye

1. Stáhni SD image z [red-pitaya-notes](https://pavel-demin.github.io/red-pitaya-notes/) (sekce Getting started / Alpine),
   rozbal obsah zipu na microSD kartu (FAT32).
2. Volitelně zkopíruj `apps/sdr_receiver_hpsdr/start.sh` do kořene karty, pak se přijímač spustí po zapnutí sám.
   Jinak ho spusť z webové stránky Red Pitaye (seznam aplikací).
3. Red Pitayu připoj kabelem do stejné sítě jako PC (Wi-Fi nedoporučuji, 6 přijímačů = asi 2 MB/s UDP).
4. Anténa do RF vstupu. Doporučení k hardwaru:
   * propojky vstupu na **LV (±1 V)**,
   * **dolní propust ~30 MHz** před vstupem (ADC běží na 125 MHz, bez filtru se do HF přeloží FM rozhlas a VHF),
   * u velké antény hlídej přebuzení silnými rozhlasovými stanicemi (skript loguje `ADC overload`),
     u malé antény nebo na 10/15 m pomůže předzesilovač 10 – 20 dB.

## 2. Instalace na PC (Windows)

1. Nainstaluj Python 3.11 nebo novější z [python.org](https://www.python.org/downloads/windows/)
   (při instalaci zaškrtni „Add python.exe to PATH").
2. V příkazovém řádku: `py -m pip install numpy`
3. Všechny soubory ze složky `SDR-recorder` dej do jedné složky, např. `C:\rtty-rec\`. Nahrávky se uloží do
   `C:\rtty-rec\nahravky\` (relativní cesta v configu se počítá od složky s `config.toml`),
   nebo do `dir` napiš jiný disk, třeba `dir = "D:/nahravky"` (lomítka dopředu, nebo `\\`).
4. Red Pitayu připoj kabelem do stejné sítě. Ověř, že je vidět:

```
cd C:\rtty-rec
py rtty_rec.py --discover
```

   Vypíše IP adresu, zapiš ji do `config.toml` jako `host = "192.168.x.y"`.
   Na Linuxu je postup stejný, jen místo `py` je `python3`.

**Firewall:** při prvním spuštění se Windows může zeptat na povolení Pythonu, povol
„Soukromé sítě". Když nahrávač hlásí `Zadna data 3 s`, je to nejčastěji firewall: povol
`python.exe` pro příchozí UDP, nebo ověř, že na Red Pitayi běží aplikace HPSDR.
Nesmí přitom běžet jiný HPSDR program (PowerSDR, Thetis…), Red Pitaya obsluhuje jen jednoho klienta.

**Úspora energie:** PC nesmí usnout, jinak se nahrávání zastaví. V Nastavení → Systém → Napájení
nastav režim spánku na „Nikdy" (nebo `powercfg /change standby-timeout-ac 0`).

**FLAC (volitelně):** stáhni `flac.exe` z [xiph.org](https://xiph.org/flac/download.html), dej ho do
`C:\rtty-rec\` nebo do PATH a v configu nastav `compress = "flac"`.

## 3. Nahrávání

```
py rtty_rec.py                    # běží, dokud ho nezastavíš Ctrl+C
py rtty_rec.py --duration 24h     # nahraje 24 hodin a skončí
start_rtty_rec.bat                # v okně, log do logs\rtty_rec.log, po chybě to zkouší znovu
```

Výsledek:

```
nahravky/2026-12-19/20m/20m_20261219_140000Z_14085kHz_RF.wav   (24bit stereo, L = I, R = Q)
nahravky/2026-12-19/20m/20m_20261219_140000Z_14085kHz_RF.json  (střed, vzorkování, čas začátku)
```

* Úseky jsou zarovnané na celou hodinu UTC (první soubor je kratší, do nejbližší celé hodiny).
* Hlavička WAV se aktualizuje každých 10 s, takže i při výpadku proudu zůstane soubor čitelný.
* Ztracené UDP pakety se nahradí nulami, aby časová osa seděla. Počet ztrát je v logu.
* Každou minutu se loguje úroveň signálu v dBFS pro každé pásmo a počet přebuzení ADC.
* Pokud Red Pitaya přestane posílat data (restart, výpadek sítě), skript ji po 3 s znovu spustí.
* Ve WAV je i blok `auxi` se středním kmitočtem (formát SpectraVue/HDSDR) a název souboru
  ve stylu HDSDR. HDSDR by tak měl soubor přehrát se správnou stupnicí, ověřené to ale nemám.

### Trvalý běh na Windows (doporučeno)

Spusť jednou PowerShell **jako správce** a v něm:

```
cd C:\rtty-rec
powershell -ExecutionPolicy Bypass -File .\install_task.ps1
```

Skript vytvoří v Plánovači úloh úlohu „RTTY nahravani", která:

* se spustí po startu PC a běží na pozadí, **i když nikdo není přihlášený**, takže jí nevadí
  odpojení AnyDesku, odhlášení ani zamčení obrazovky,
* nemá okno, takže ji nejde omylem zastavit kliknutím nebo zavřením,
* běží s `--forever`: když Red Pitaya vypadne nebo spadne síť, nahrávač to každých 30 s zkouší znovu,
* zakazuje uspání PC, dokud běží.

Stav uvidíš v `C:\rtty-rec\logs\rtty_rec.log` a v náhledu http://127.0.0.1:8073/.
Ovládání: `Stop-ScheduledTask "RTTY nahravani"`, `Start-ScheduledTask "RTTY nahravani"`,
odinstalace `Unregister-ScheduledTask "RTTY nahravani" -Confirm:$false`.
Po změně `config.toml` úlohu zastav a znovu spusť.

Ruční spuštění v okně je `start_rtty_rec.bat`. Při něm platí: nezavírat okno, neodhlašovat se.
Klik do okna už nahrávání nezastaví (nahrávač vypíná režim QuickEdit).

**Proč se nahrávání zastavovalo:** v okně příkazového řádku Windows je zapnutý QuickEdit.
Stačí jedno kliknutí do okna (třeba přes AnyDesk) a program stojí, dokud se nestiskne klávesa.
Dalšími možnými důvody jsou parametr `--duration`, nedostatek místa (`min_free_gb`, je v logu)
nebo uspání PC. Na konci AnyDesk relace se navíc Windows může odhlásit nebo zamknout podle
nastavení AnyDesku. Úloha na pozadí tohle všechno obchází.

### Nepřetržitý běh na Linuxu

Uprav cesty v `rtty-rec.service`, pak:

```
sudo cp rtty-rec.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now rtty-rec
journalctl -u rtty-rec -f
```

## Náhled pásma (kontrola antény)

Nahrávač má vestavěný lehký náhled. Když běží, otevři v prohlížeči
**http://127.0.0.1:8073/** a uvidíš spektrum a vodopád vybraného pásma (přepínáš nahoře),
úroveň v dBFS, počet přebuzení ADC a ztracených paketů. Náhled běží souběžně s nahráváním,
nic dalšího se instalovat nemusí a Red Pitaya si toho nevšimne (data jdou dál jednomu klientovi).

Jen ke kontrole antény, bez ukládání:

```
py rtty_rec.py --preview-only
```

Jak poznat, že je anténa v pořádku: s připojenou anténou šum ve spektru viditelně stoupne
(typicky o 10 dB a víc) a ve vodopádu jsou vidět stanice. Bez antény je čára šumu rovná a nízká.
`ADC overload` by měl zůstat na nule, jinak je potřeba útlum.

Port a dostupnost nastavíš v `config.toml` v sekci `[preview]` (`bind = "0.0.0.0"` zpřístupní
náhled i z mobilu v domácí síti, `port = 0` ho vypne).

![Ukázka náhledu se simulátorem](nahled-ukazka.png)

## 4. Zpracování nahrávek

### Přehrávání v HDSDR

Pokud HDSDR původní 24bit soubor nepřehraje celý, převeď ho:

```
py hdsdr_convert.py 20m_20261210_100000Z_14085kHz_RF.wav --length 120
```

Vzniknou složky `hdsdr_s16`, `hdsdr_s24x` a `hdsdr_f32` se stejně pojmenovaným souborem.
Bez `--length` se převede celý soubor, `--format s16` vytvoří jen jednu variantu.
Soubor, který se právě nahrává, otevírej až po jeho uzavření (na celé hodině).

### Audio pro dekodér

```
py iq2audio.py 20m_20261219_140000Z_14085kHz_RF.wav --mode lsb --dial 14085.71 -o stanice.wav
```

* `--dial` je kmitočet, který by ukazoval TRX. Při LSB a `dial = mark + 2,125 kHz` vyjdou
  standardní tóny 2125 / 2295 Hz bez přepínání „reverse".
* `--rate` (výchozí 12000), `--start` a `--length` (výřez v sekundách), `--low` / `--high` (propust, výchozí 200 – 3000 Hz).
* Hlasitost se normalizuje automaticky, pevné zesílení nastavíš přes `--gain-db`.
* Výsledný WAV pustíš např. ve fldigi přes File → Audio → Playback.

Chceš-li dekodér krmit celou šíří pásma (vícekanálový dekodér, skimmer), čti IQ přímo:

```python
import wave, numpy as np
w = wave.open("20m_..._RF.wav")
b = np.frombuffer(w.readframes(w.getnframes()), np.uint8).reshape(-1, 3).astype(np.int32)
v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
v = np.where(v >= 1 << 23, v - (1 << 24), v).reshape(-1, 2) / 2**23
iq = v[:, 0] + 1j * v[:, 1]     # 0 Hz = střední kmitočet z názvu souboru
```

## Test bez hardwaru

```
start py fake_hermes.py --drop 0.002      # simulátor s RTTY signály, zahazuje 0,2 % paketů
# v config.toml: host = "127.0.0.1"
py rtty_rec.py --duration 3m
```

Takto jsem skripty ověřil: 6 přijímačů po 48 kS/s, dělení souborů, doplnění ztracených paketů,
správná poloha signálů v nahrávce a převod na audio (tóny 2125 / 2295 Hz).
S reálnou Red Pitayou ani na Windows vyzkoušené nejsou (testováno na Linuxu), protokol je ale
standardní HPSDR Protocol 1 a skript nepoužívá nic, co by bylo jen pro Linux.

## Tip

**OK DX RTTY Contest je v sobotu 19. 12. 2026, 00:00 – 23:59 UTC** (80, 40, 20, 15 a 10 m)
a je to ideální příležitost nahrát hodně RTTY provozu najednou. Na 20 a 40 m
při závodu zvaž 96 kS/s nebo posunutí středu, provoz bývá širší než ±24 kHz.
