# Prebuilt DLLs

Ready-made DLLs (Option 1 in [INSTALL.md](../docs/INSTALL.md)):
- `DXLogExtDecoder.dll`: IonoTTY text windows (main, UDP A, UDP B), 1.7.0
- `DXLogExtDecoder_gritty.dll`: GRITTY window
- `DXLogExtWaterfall.dll`: waterfall and spectrum from IonoTTY, a second window for the SDR's VFO B
- `DXLogExtSdr.dll`: control of the SDR (TRX-DUO) in IonoTTY, and the text of its other VFO

They are created by `IonoTTY\build.bat`, `Gritty\build_gritty.bat` , `Waterfall\build.bat` and `Sdr\build.bat` in `bin\Release\net48\` and in `%APPDATA%\DXLog.net\CustomForms\`. Installation: see [../docs/INSTALL.md](../docs/INSTALL.md).
