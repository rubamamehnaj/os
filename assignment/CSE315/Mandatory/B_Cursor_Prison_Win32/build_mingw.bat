@echo off
rem MinGW-w64 (for example from MSYS2 or Code::Blocks)
rem 1. cursor_prison.exe: console version (shows the messages)
g++ cursor_prison.cpp -o cursor_prison.exe -luser32 -static
rem 2. cursor_prison_background.exe: no console window, runs in the background
g++ cursor_prison.cpp -o cursor_prison_background.exe -luser32 -static -mwindows
