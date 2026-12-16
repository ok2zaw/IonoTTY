# RTTY test recordings

Two sets of synthetic recordings with reference text, used to compare the
IonoTTY decoders (A, B, C) with MMTTY, GRITTY and 2Tone.

- `set1/`: 22 recordings: noise, CCIR fading, flutter, QRM, other speeds and shifts.
- `set2/`: harder conditions (weaker signals, fading combined with QRM).
- `stereo/`: 9 two-antenna recordings for Stereo RX (left = antenna A,
  right = antenna B): better L, better R, equal weak, independent QSB,
  local noise on both, strong neighbour, stronger co-channel station,
  turning phase, no common LO. Described in `stereo/README.md` (in Czech);
  more scenarios: `tools/gen_stereo.py`, run all modes: `tools/run_div.sh`.

Each folder describes its recordings in `CTIMNE.md` (in Czech) and lists their
parameters in `manifest.csv`. Scoring: `python3 tools/score.py`; test set
generator: `tools/gen_testset.py`.
