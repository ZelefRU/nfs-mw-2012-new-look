@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul || exit /b 1
cd /d "%~dp0"
cl /nologo /utf-8 /O2 /MT /W3 /EHsc nlgbench.cpp /Fo..\build\nlgbench.obj /Fe..\build\NewLookGBench.exe || exit /b 1
echo OK
