@echo off
cmake -S . -B build -A Win32 || goto :e
cmake --build build --config Release || goto :e
echo Hasil: build\Release\KillEfekRawaRontok.asi
:e
pause
