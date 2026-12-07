@echo off
rem Builds the 64-bit NewLookCC.exe (the shader compile outside the game) into ..\build
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul || exit /b 1
cd /d "%~dp0"
if not exist ..\build mkdir ..\build
cl /nologo /utf-8 /O2 /MT /W3 /EHsc /D_CRT_SECURE_NO_WARNINGS nlcc.cpp /Fo..\build\nlcc.obj /Fe..\build\NewLookCC.exe || exit /b 1
echo OK
