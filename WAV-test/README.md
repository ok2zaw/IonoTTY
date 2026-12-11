# RTTY test recordings

Two sets of synthetic recordings with reference text, used to compare the
IonoTTY decoders (A, B, C) with MMTTY, GRITTY and 2Tone.

- `set1/`: 22 recordings: noise, CCIR fading, flutter, QRM, other speeds and shifts.
- `set2/`: harder conditions (weaker signals, fading combined with QRM).

Each folder describes its recordings in `CTIMNE.md` (in Czech) and lists their
parameters in `manifest.csv`. Scoring: `python3 tools/score.py`; test set
generator: `tools/gen_testset.py`.
