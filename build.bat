@echo off
rem Builds NotMeow.exe with MinGW-w64 gcc (https://winlibs.com or MSYS2).
setlocal
if not exist build mkdir build
windres src\win\notmeow.rc -O coff -o build\res.o || exit /b 1
gcc -std=c11 -Os -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DUNICODE -D_UNICODE -Wno-missing-field-initializers -Wall -Wextra -mwindows -municode -s ^
    src\win\main.c src\app.c src\ui.c src\model.c src\gfx.c src\font.c src\sprites.c src\totp.c src\json.c src\canvas.c src\ical.c src\checks.c src\bridge.c src\update.c src\shop.c src\groups.c src\repeat.c src\history.c src\notice.c src\vendor\qrcodegen.c build\res.o ^
    -o NotMeow.exe -ldwmapi -lwinhttp -lbcrypt -lversion -lole32 -lshell32 -luuid || exit /b 1
echo Built NotMeow.exe
