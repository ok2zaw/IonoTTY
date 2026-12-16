# Stereo RX – testovací WAV (L = anténa A, P = anténa B)

16bit stereo, 11025 Hz, ~90 s, RTTY 45,45 Bd / 170 Hz, mark 2125 Hz, 20 výzev (CQ/TEST).
`NN_*.txt` = referenční text. SNR = stanice na anténě A vůči šumu v 3 kHz.
Výsledky: dekodér C, úspěšně přečtené značky z 20 (L / P / Auto / Other).

| Soubor | Co v něm je | L | P | Auto | Other |
|---|---|---|---|---|---|
| 01 lepší L | P o 10 dB slabší, −8 dB | 19 | 0 | 19 | 0 |
| 02 lepší P | L o 10 dB slabší, P −8 dB | 0 | 20 | 20 | – |
| 03 stejné antény, slabý | obě −12 dB, jiná fáze | 8 | 11 | **19** | 0 |
| 04 nezávislý QSB | každá anténa slábne jinak, −6 dB | 15 | 16 | 17 | 11 |
| 05 místní rušení na obou | koherentní šum (měnič/vedení) 15 dB nad šumem, −6 dB | 20 | 20 | 20 | 0 |
| 06 silná stanice vedle | +250 Hz, o 20 dB silnější, jiný směr | 20 | 20 | 20 | 13 |
| 07 silnější stanice na kmitočtu | +40 Hz, o 6 dB silnější, jiný směr | 0 | 0 | 0 | **20** |
| 08 fáze se otáčí | 10°/s mezi přijímači, −8 dB | 20 | 17 | 20 | 0 |
| 09 bez společného LO | P o 0,5 Hz jinde (dvě rádia) – Auto nesmí kombinovat | 18 | 20 | 18 | 10 |

Pozn.: Other záměrně nuluje silnější stanici – v 07 tím vytáhne slabší, jinde zabije tu naši.
V IonoTTY: Settings → Channel = Stereo RX, pak spustit `ionotty.exe --wav soubor.wav`.
