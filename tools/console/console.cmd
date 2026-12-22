@echo off
rem Terminal de la RA4E2 par la sonde J-Link. Voir console.ps1.
rem PowerShell 32 bits : la bibliotheque J-Link d'e2 studio est en 32 bits.
"%SystemRoot%\SysWOW64\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0console.ps1" %*
if errorlevel 1 pause
