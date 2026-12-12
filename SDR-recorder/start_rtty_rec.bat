@echo off
rem Rucni spusteni nahravace na Windows (v okne). Pri chybe to sam zkousi znovu.
rem Pro trvaly beh na pozadi pouzij install_task.ps1 (viz README).
cd /d "%~dp0"
set PY=python
where py >nul 2>nul && set PY=py -3
%PY% "%~dp0rtty_rec.py" -c "%~dp0config.toml" --forever --log "%~dp0logs\rtty_rec.log" %*
pause
