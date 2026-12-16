# WAE DX Contest s QTC (16 nahrávek)

Test příjmu QTC v IonoTTY a v okně DXLog (DXLogExtDecoder.dll, Shift+klik na
QTC). Každá nahrávka je to, co slyší evropská stanice OK2ZAW od DX stanice,
která s ní udělá spojení a pak jí pošle sérii QTC, jak to posílají makra
N1MM / DXLog:

```
CQ WAE ZL3GC ZL3GC CQ
OK2ZAW 599 369 369 OK2ZAW
QTC 1/10 QRV?
QTC 1/10 1/10
1401 ON5LYU 142        <- 10 řádků QTC (čas, značka, číslo), za každým CR LF
...
END QTC 1/10 QSL?
TU QSL QTC 1/10 73 ZL3GC TEST
```

- `NN_název.wav`: 16 bit, mono, 11 025 Hz, 45,45 Bd, mark 2125 Hz, space 2295 Hz, normální polarita
- `NN_název.txt`: přesný vyslaný text, jedna relace na řádek
- `NN_název.qtc.csv`: QTC, jak mají skončit v logu (série, řádek, čas, značka, číslo)
- `manifest.csv`: parametry každé nahrávky
- `tools/score_qtc.py ADRESÁŘ`: vyhodnocení, `tools/gen_wae_qtc.py`: generátor

| č. | co testuje |
|----|------------|
| 01 | čistý signál, dvě série QTC (1/10 a 2/5) |
| 02–06 | bílý šum: +10, +6, +3, 0, −3 dB (SNR v pásmu 3 kHz) |
| 07 | únik CCIR moderate 1 ms / 0,5 Hz, +6 dB |
| 08 | pomalý Rayleighův QSB 0,2 Hz, +6 dB |
| 09 | flutter 0,5 ms / 10 Hz, +10 dB |
| 10 | QRM: jiná RTTY stanice o 250 Hz výš, o 6 dB silnější |
| 11 | formát `1401-ON5LYU-142` (pomlčky) |
| 12 | formát `1401/ON5LYU/142` (lomítka) |
| 13 | všech 10 QTC na jednom řádku, oddělené dvěma mezerami |
| 14 | řádky končí jen CR (bez LF) |
| 15 | zkrácený čas: `1317 YO1AL 267`, pak `19 F5JAG 268` (stejná hodina) |
| 16 | čísla bez nul na začátku (`42` místo `042`) |

## Výsledky (2026-12-16, decode_wav, IonoTTY 1.0.0)

Počet řádků QTC: viděno v textu dekodéru / Shift+klik ve verzi 1.1.0 /
Shift+klik po opravě (DXLog okno + IonoTTY win/dxlog.c, viz DXlog/CHANGELOG.md).

| nahrávka | QTC | A | B | C |
|----------|-----|---|---|---|
| 01_clean_crlf | 15 | 15 / 15 / 15 | 15 / 15 / 15 | 15 / 15 / 15 |
| 02_awgn_+10dB | 10 | 10 / 10 / 10 | 10 / 10 / 10 | 10 / 10 / 10 |
| 03_awgn_+6dB | 10 | 10 / 10 / 10 | 10 / 10 / 10 | 10 / 10 / 10 |
| 04_awgn_+3dB | 10 | 10 / 10 / 10 | 10 / 10 / 10 | 10 / 10 / 10 |
| 05_awgn_0dB | 10 | 10 / 10 / 10 | 10 / 10 / 10 | 10 / 10 / 10 |
| 06_awgn_-3dB | 10 | 10 / 10 / 10 | 9 / 9 / 9 | 10 / 10 / 10 |
| 07_ccir-moderate_+6dB | 10 | 7 / 5 / 7 | 5 / 5 / 5 | 10 / 10 / 10 |
| 08_qsb-rayleigh_+6dB | 10 | 8 / 6 / 6 | 8 / 6 / 6 | 9 / 9 / 9 |
| 09_flutter_+10dB | 10 | 1 / 0 / 0 | 6 / 3 / 4 | 8 / 8 / 8 |
| 10_qrm-rtty_+250Hz_+10dB | 10 | 10 / 10 / 10 | 10 / 10 / 10 | 10 / 10 / 10 |
| 11_format-dashes_+10dB | 10 | 10 / 10 / 10 | 10 / 10 / 10 | 10 / 10 / 10 |
| 12_format-slashes_+10dB | 10 | 10 / 10 / 10 | 10 / 10 / 10 | 10 / 10 / 10 |
| 13_format-one-line_+10dB | 10 | 10 / 0 / 10 | 10 / 0 / 10 | 10 / 0 / 10 |
| 14_format-cr-only_+10dB | 10 | 10 / 0 / 10 | 10 / 0 / 10 | 10 / 0 / 10 |
| 15_format-short-time_+10dB | 10 | 10 / 1 / 10 | 10 / 1 / 10 | 10 / 1 / 10 |
| 16_format-no-zero-pad_+10dB | 10 | 10 / 10 / 10 | 10 / 10 / 10 | 10 / 10 / 10 |
| **celkem** | **165** | **151 / 117 / 148** | **153 / 119 / 149** | **162 / 133 / 162** |

Ve verzi 1.1.0 nešly převzít: QTC na jednom řádku (13), řádky jen s CR (14,
IonoTTY CR zahodil a v okně DXLog se řádky slepily) a zkrácený čas (15),
při úniku i řádky se smetím navíc. Rozdíl „viděno“ a „po opravě“ jsou
chyby samotného příjmu (špatná značka nebo číslo).

## Jak testovat s DXLog

1. V DXLogu otevřete WAE, okno **Custom → Ext RTTY decoder (IonoTTY)** a okno QTC (**Alt+L**), kurzor do pole **Time** prvního řádku.
2. Spusťte `ionotty.exe --wav 01_clean_crlf.wav` (nebo nahrávku pusťte přes virtuální kabel).
3. Shift+klik na každý řádek QTC v okně dekodéru. Výsledek porovnejte s `01_clean_crlf.qtc.csv`.
