@echo off
rem Run this in the "x64 Native Tools Command Prompt for VS 2022"
rem 1. cursor_prison.exe: console version (shows the messages)
cl /EHsc cursor_prison.cpp user32.lib /Fe:cursor_prison.exe
rem 2. cursor_prison_background.exe: no console window, runs in the background
cl /EHsc cursor_prison.cpp user32.lib /Fe:cursor_prison_background.exe /link /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup
