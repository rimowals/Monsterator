@echo off
setlocal enableextensions
rem Wgrywa Monsteratora na STM32H7S78-DK. Boot w pamieci wewnetrznej zostaje bez zmian (ten sam co w SeqH7).
rem UWAGA: program zastepuje na plytce SeqH7. Powrot: Debug projektu SeqH7 w STM32CubeIDE.
cd /d "%~dp0.."

set "CLI="
if defined STM32_PRG_PATH if exist "%STM32_PRG_PATH%\STM32_Programmer_CLI.exe" set "CLI=%STM32_PRG_PATH%\STM32_Programmer_CLI.exe"
if not defined CLI if exist "%ProgramFiles%\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe" set "CLI=%ProgramFiles%\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe"
if not defined CLI for /f "delims=" %%F in ('dir /b /s "C:\ST\STM32_Programmer_CLI.exe" 2^>nul') do set "CLI=%%F"
if not defined CLI (
  echo Nie znalazlem STM32_Programmer_CLI.exe. Zainstaluj STM32CubeProgrammer albo ustaw STM32_PRG_PATH.
  goto :fail
)
for %%F in ("%CLI%") do set "ELDIR=%%~dpFExternalLoader"
set "LOADER=%ELDIR%\SeqH7_ExtMemLoader.stldr"
if not exist "%LOADER%" set "LOADER=%ELDIR%\MX66UW1G45G_STM32H7S78-DK.stldr"
if not exist "%LOADER%" (
  echo Brak loadera pamieci zewnetrznej w "%ELDIR%".
  goto :fail
)
if not exist "build\monsterator.bin" (
  echo Brak build\monsterator.bin
  goto :fail
)
echo Programator: %CLI%
echo Loader:      %LOADER%
echo.

"%CLI%" -c port=SWD mode=UR freq=21000 -el "%LOADER%" -w "build\monsterator.bin" 0x70000000 -v
if errorlevel 1 goto :fail
if exist "bank\bank.bin" (
  "%CLI%" -c port=SWD mode=UR freq=21000 -el "%LOADER%" -w "bank\bank.bin" 0x71000000 -v
  if errorlevel 1 goto :fail
) else (
  echo Brak bank\bank.bin: plytka zagra tylko brzmienie INIT. Zrob go: python tools\make_bank.py bank\FactoryBank1.fxb
)
"%CLI%" -c port=SWD mode=UR -rst
echo.
echo Gotowe. Jesli ekran jest czarny, nacisnij RESET na plytce.
pause
exit /b 0

:fail
echo.
echo NIE WGRANO. Skopiuj powyzszy tekst.
pause
exit /b 1
