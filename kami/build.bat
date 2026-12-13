@echo off
setlocal

rem Builds bin\kami.exe (the word processor) and bin\kami-test.exe (the core's tests).
rem "build.bat" for debug, "build.bat release" for optimized.

cd /d "%~dp0"

where cl >nul 2>nul
if not errorlevel 1 goto have_cl

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_msvc
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS_PATH=%%i"
if not defined VS_PATH goto no_msvc
rem vcvars64.bat calls vswhere itself and expects it on PATH.
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
call "%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat" >nul
where cl >nul 2>nul
if errorlevel 1 goto no_msvc

:have_cl
if not exist bin mkdir bin
if not exist obj mkdir obj
del /q obj\*.obj obj\*.res 2>nul

rem /external: Windows SDK headers are not ours, so their warnings can't fail the build.
rem /we4062: a switch on an enum must handle every member.
rem _CRT_SECURE_NO_WARNINGS: portable code uses fopen and sscanf, not MSVC's _s versions.
set DEFINES=/DWIN32_LEAN_AND_MEAN /DNOMINMAX /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS
set FLAGS=/nologo /std:c++20 /utf-8 /W4 /WX /we4062 /EHsc /external:anglebrackets /external:W0 /Isrc %DEFINES% /Fo:obj\ /Fd:obj\
set MODE=/Zi /Od /MTd
set LINK_FLAGS=/nologo /WX /DEBUG
if "%1"=="release" set MODE=/O2 /DNDEBUG /MT
if "%1"=="release" set LINK_FLAGS=/nologo /WX

rem The core, shared by the app and the tests. Only RTF's legacy code pages need the platform
rem (Windows' code page converter), so the tests link platform_win32.obj too.
set CORE=src\document.cpp src\rtf.cpp src\markdown.cpp src\text_file.cpp src\log.cpp
set APP=src\main.cpp src\app.cpp src\view.cpp src\editor.cpp src\ui.cpp src\platform_win32.cpp
set TEST=src\test\kami_test.cpp
set CORE_OBJ=obj\document.obj obj\rtf.obj obj\markdown.obj obj\text_file.obj obj\log.obj
set APP_OBJ=obj\main.obj obj\app.obj obj\view.obj obj\editor.obj obj\ui.obj obj\platform_win32.obj
set TEST_OBJ=obj\kami_test.obj
set APP_LIBS=user32.lib ole32.lib oleaut32.lib d2d1.lib dwrite.lib windowscodecs.lib dwmapi.lib shell32.lib shlwapi.lib imm32.lib uuid.lib

if "%2"=="core" goto core_only

rem Icon, version info and manifest. Paths in app.rc are from the project root. The manifest
rem comes from there, so the linker must not make its own (/MANIFEST:NO).
rc /nologo /I src /fo obj\app.res src\app.rc
if errorlevel 1 exit /b 1

cl /c %FLAGS% %MODE% %CORE% %APP% %TEST%
if errorlevel 1 exit /b 1

rem A GUI program with a portable main(): no console, no WinMain.
link %LINK_FLAGS% /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup /MANIFEST:NO /OUT:bin\kami.exe %CORE_OBJ% %APP_OBJ% obj\app.res %APP_LIBS%
if errorlevel 1 exit /b 1

link %LINK_FLAGS% /SUBSYSTEM:CONSOLE /OUT:bin\kami-test.exe %CORE_OBJ% %TEST_OBJ% obj\platform_win32.obj %APP_LIBS%
if errorlevel 1 exit /b 1

exit /b 0

rem "build.bat debug core" builds only the tests, before the app exists or while it runs.
:core_only
cl /c %FLAGS% %MODE% %CORE% %TEST% src\platform_win32.cpp
if errorlevel 1 exit /b 1
link %LINK_FLAGS% /SUBSYSTEM:CONSOLE /OUT:bin\kami-test.exe %CORE_OBJ% %TEST_OBJ% obj\platform_win32.obj %APP_LIBS%
if errorlevel 1 exit /b 1
exit /b 0

:no_msvc
echo error: MSVC not found. Install Visual Studio with the C++ workload.
exit /b 1
