@echo off
rem Courbes d'un enregistrement de l'interface. Voir courbes.py.
where py >nul 2>nul && (py -3 "%~dp0courbes.py" --ouvrir %* & goto fin)
where python >nul 2>nul && (python "%~dp0courbes.py" --ouvrir %* & goto fin)
echo Python 3 est necessaire : https://www.python.org/downloads/
:fin
pause
