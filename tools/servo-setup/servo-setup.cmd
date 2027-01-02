@echo off
rem Prepare les servos depuis le PC. Voir servo_setup.py.
where py >nul 2>nul && (py -3 "%~dp0servo_setup.py" %* & goto fin)
where python >nul 2>nul && (python "%~dp0servo_setup.py" %* & goto fin)
echo Python 3 est necessaire : https://www.python.org/downloads/
:fin
if errorlevel 1 pause
