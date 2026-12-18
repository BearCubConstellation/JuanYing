@echo off
setlocal
cd /d "%~dp0"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat"
rc /nologo JuanYing.rc || exit /b 1
cl /nologo /utf-8 /O1 /MT /EHsc /W4 /DUNICODE /D_UNICODE main.cpp JuanYing.res /Fe:JuanYing.exe /link /MANIFEST:EMBED /SUBSYSTEM:WINDOWS shell32.lib user32.lib gdi32.lib gdiplus.lib comdlg32.lib
