@echo off
rem Builds the 64-bit NewLookBake.exe (the map lamps' light baked from their shadow maps on disk) into ..\build
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul || exit /b 1
cd /d "%~dp0"
if not exist ..\build mkdir ..\build
cl /nologo /utf-8 /O2 /MT /W3 /EHsc /fp:fast /D_CRT_SECURE_NO_WARNINGS nlbake.cpp /Fo..\build\nlbake.obj /Fe..\build\NewLookBake.exe || exit /b 1
echo OK
