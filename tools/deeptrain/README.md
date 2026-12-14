# Doučení dekodéru C (DeepRTTY)

Model v PyTorch (`drtty.py`, výstupy shodné s C kódem), generátor syntetického RTTY
v reálném šumu z celopásmových IQ nahrávek (`data.py`) a trénink (`train.py`).
Startuje z vah e04 (`weights/deeprtty.bin`), drží je poblíž (L2-SP), vstupní část je zmrazená.

## Mac

    pip3 install torch numpy
    cd IonoTTY
    caffeinate -i python3 tools/deeptrain/train.py \
        --recordings ~/VisualCode-git/IonoX/IonoTTY/IonoRec --out ~/deeprtty-run1

* Přerušení (Ctrl+C, uspání, restart, odpojení disku) nevadí: stejný příkaz znovu
  naváže od posledního checkpointu (`ckpt.pt`, ukládá se každých 200 kroků).
* `caffeinate -i` jen brání uspání během běhu; bez něj to funguje taky.
* Na Apple Silicon jede na GPU (MPS), jinak CPU. `--device cpu` vynutí CPU.
* Nahrávky: složka s IQ WAV (Red Pitaya, 24 bit), prohledává se i podsložky.
  Lepší je lokální disk; z OL7M2 to jde, jen pomaleji.
* Výstup: `log.csv` (ztráta, chybovost na syntetice při 20/5/0/−4 dB),
  `deeprtty-stepNNNNNN.bin` každých 2000 kroků a `deeprtty-latest.bin`.

## Zkouška nových vah

    IONOTTY_DEEP_BLOB=~/deeprtty-run1/deeprtty-latest.bin decode_wav kanal.wav 2125 2295 45.45 1

Stejná proměnná funguje i pro `ionotty.exe`.
