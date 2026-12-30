@echo off
rem Plays Fallout with the Pencil controls of the iPad version. The mouse stands
rem in for Pencil. Keeps its saves and settings in this folder, and changes
rem nothing where the game is installed.
setlocal
cd /d "%~dp0"
if not exist fallout2-ce.exe goto unzip

rem In the folder of the game, or in the one of Fallout Et Tu.
if exist master.dat goto here
if exist ..\master.dat goto here

rem Anywhere else: read the files of the game from where it is installed.
set "GAME="
for /f "tokens=2,*" %%A in ('reg query "HKLM\SOFTWARE\WOW6432Node\GOG.com\Games" /s /v path 2^>nul') do call :look "%%B"
call :look "C:\Program Files\GOG Galaxy\Games\Fallout 2"
call :look "C:\Program Files (x86)\GOG Galaxy\Games\Fallout 2"
call :look "C:\Program Files (x86)\GOG.com\Fallout 2"
call :look "C:\GOG Games\Fallout 2"
call :look "C:\Program Files (x86)\Steam\steamapps\common\Fallout 2"
if defined GAME goto there

echo Could not find Fallout 2 on this computer.
echo.
echo Drag the folder of Fallout 2 into this window, then press Enter.
set "ANSWER="
set /p ANSWER=
if not defined ANSWER exit /b
set "ANSWER=%ANSWER:"=%"
call :look "%ANSWER%"
if defined GAME goto there
echo.
echo There is no Fallout 2 in this folder.
pause
exit /b

:here
start "" fallout2-ce.exe "[pencil]simulate_with_mouse=1" "[screen]windowed=2"
exit /b

:there
if not exist patch000.dat if exist "%GAME%\patch000.dat" copy "%GAME%\patch000.dat" patch000.dat >nul
start "" fallout2-ce.exe "[pencil]simulate_with_mouse=1" "[screen]windowed=2" "[system]master_dat=%GAME%\master.dat" "[system]critter_dat=%GAME%\critter.dat" "[sound]music_path1=%GAME%\data\sound\music\\" "[sound]music_path2=%GAME%\sound\music\\"
exit /b

:unzip
echo Please unzip all files into a folder first, then start this from there.
pause
exit /b

rem Takes a folder if it has Fallout 2 in it, and not the first Fallout.
:look
if defined GAME exit /b
if exist "%~1\master.dat" if exist "%~1\critter.dat" if exist "%~1\fallout2*.exe" set "GAME=%~1"
exit /b
