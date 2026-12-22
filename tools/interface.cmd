@echo off
rem Interface de pilotage du bras, dans sa propre fenetre. Voir interface.py.
where pyw >nul 2>nul && (start "" pyw -3 "%~dp0interface.py" & exit /b)
where pythonw >nul 2>nul && (start "" pythonw "%~dp0interface.py" & exit /b)
echo Python 3 est necessaire : https://www.python.org/downloads/
pause
