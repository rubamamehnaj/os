@echo off
rem Compile all classes into the folder "out"
cd /d "%~dp0"
if not exist out mkdir out
javac -d out src\common\*.java src\server\*.java src\client\*.java && echo Built into .\out
