@echo off
REM Build the IonoTTY SDR window for DXLog.net (requires .NET SDK 8: https://dotnet.microsoft.com/download)
set DXLOG=C:\Program Files (x86)\DXLog.net
if not exist "%DXLOG%\DXLog.net.exe" set DXLOG=C:\Program Files\DXLog.net
dotnet build "%~dp0ExtSdr.csproj" -c Release -p:DXLogDir="%DXLOG%"
if errorlevel 1 goto :eof
if not exist "%APPDATA%\DXLog.net\CustomForms" mkdir "%APPDATA%\DXLog.net\CustomForms"
copy /Y "%~dp0bin\Release\net48\DXLogExtSdr.dll" "%APPDATA%\DXLog.net\CustomForms\"
echo Done. Restart DXLog and open menu Custom - IonoTTY SDR.
pause
