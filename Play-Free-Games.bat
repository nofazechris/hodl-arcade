@echo off
rem Private, non-commercial demo. See FREE-GAMES-NOTICE.md.
rem Keys: 5 coin, 1 start, arrows move, left Ctrl and left Alt buttons, Esc back.
cd /d "%~dp0"
if not exist "mame\hodltest.exe" (
    echo The demo has not been built yet.
    pause
    exit /b 1
)
rem List only the games whose files are in the roms folder.
if not exist "build\demo" mkdir "build\demo"
>"build\demo\ui.ini" echo last_used_filter Available
"mame\hodltest.exe" -inipath build\demo -rompath roms -window -skip_gameinfo
