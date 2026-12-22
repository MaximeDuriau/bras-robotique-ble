@echo off
rem Affichage de la NUCLEO-WB09KE par son port serie USB. Voir passerelle.ps1.
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0passerelle.ps1" %*
if errorlevel 1 pause
