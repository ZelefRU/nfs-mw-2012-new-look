@echo off
rem Builds the 32-bit NewLook.asi into ..\build
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul || exit /b 1
cd /d "%~dp0"
if not exist ..\build mkdir ..\build
rem (2.2.0-dev.434: + /Zi and a PDB for tools\cpuprof.py; /OPT:REF /OPT:ICF keep the release's size; no local path in the asi)
cl /nologo /utf-8 /O2 /GS- /Zi /MT /W3 /EHsc /arch:SSE2 /D_CRT_SECURE_NO_WARNINGS /LD newlook.cpp /Fo..\build\ /Fd..\build\newlook_cc.pdb /Fe..\build\NewLook.asi /link /DEBUG /OPT:REF /OPT:ICF /PDB:..\build\NewLook.pdb /PDBALTPATH:NewLook.pdb || exit /b 1
del ..\build\NewLook.exp ..\build\NewLook.lib 2>nul
echo OK
