# Zaregistruje nahravac jako ulohu Planovace uloh, ktera bezi na pozadi
# od startu PC, i kdyz nikdo neni prihlaseny (AnyDesk, odhlaseni ani zamceni ji nevadi).
#
# Spusteni: PowerShell "Spustit jako spravce", pak
#   cd C:\rtty-rec
#   powershell -ExecutionPolicy Bypass -File .\install_task.ps1
#
# Odinstalace: Unregister-ScheduledTask -TaskName "RTTY nahravani" -Confirm:$false

$ErrorActionPreference = "Stop"
$name = "RTTY nahravani"
$dir  = Split-Path -Parent $MyInvocation.MyCommand.Path

# plna cesta k python.exe (uloha na pozadi nemusi videt PATH)
$py = $null
try { $py = (& py -3 -c "import sys; print(sys.executable)").Trim() } catch {}
if (-not $py) { $py = (Get-Command python -ErrorAction Stop).Source }
& $py -c "import numpy" ; if ($LASTEXITCODE -ne 0) { throw "numpy neni nainstalovane pro $py" }
Write-Host "Python: $py"

New-Item -ItemType Directory -Force -Path "$dir\logs" | Out-Null
$arguments = "`"$dir\rtty_rec.py`" -c `"$dir\config.toml`" --forever --log `"$dir\logs\rtty_rec.log`""
$action    = New-ScheduledTaskAction -Execute $py -Argument $arguments -WorkingDirectory $dir
$trigger   = New-ScheduledTaskTrigger -AtStartup
# S4U = bezi pod tvym uctem bez prihlaseni a bez ukladani hesla
$principal = New-ScheduledTaskPrincipal -UserId "$env:USERDOMAIN\$env:USERNAME" -LogonType S4U -RunLevel Limited
$settings  = New-ScheduledTaskSettingsSet -ExecutionTimeLimit ([TimeSpan]::Zero) `
             -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable `
             -RestartCount 999 -RestartInterval (New-TimeSpan -Minutes 1) -MultipleInstances IgnoreNew

Unregister-ScheduledTask -TaskName $name -Confirm:$false -ErrorAction SilentlyContinue
Register-ScheduledTask -TaskName $name -Action $action -Trigger $trigger -Principal $principal -Settings $settings | Out-Null
Start-ScheduledTask -TaskName $name
Start-Sleep -Seconds 8
Write-Host "Uloha '$name' bezi. Posledni radky logu:"
Get-Content "$dir\logs\rtty_rec.log" -Tail 8 -ErrorAction SilentlyContinue
Write-Host ""
Write-Host "Nahled: http://127.0.0.1:8073/   Log: $dir\logs\rtty_rec.log"
Write-Host "Zastavit: Stop-ScheduledTask '$name'   Spustit: Start-ScheduledTask '$name'"
