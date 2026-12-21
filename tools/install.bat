@echo off
setlocal

rem Installs Jimusho's apps for this Windows user: builds each app in release, copies the
rem programs into %LOCALAPPDATA%\Programs\Jimusho, puts that folder on the user's PATH (so
rem `kami notes.md` works in any new terminal) and adds Start Menu shortcuts. Run it again to
rem update. No admin rights needed.
rem
rem     tools\install.bat             build, then install
rem     tools\install.bat --no-build  install what's already built

set "ROOT=%~dp0.."
set "INSTALL=%LOCALAPPDATA%\Programs\Jimusho"
set "START_MENU=%APPDATA%\Microsoft\Windows\Start Menu\Programs\Jimusho"
set "BUILD=1"
if "%~1"=="--no-build" set "BUILD="

if not exist "%INSTALL%" mkdir "%INSTALL%"
if not exist "%START_MENU%" mkdir "%START_MENU%"

rem One line per app: folder, name, what it replaces.
call :app soroban Soroban Calculator || exit /b 1
call :app fude Fude Paint || exit /b 1
call :app kami Kami WordPad || exit /b 1

rem Path is read and written raw (REG_EXPAND_SZ), so entries like %USERPROFILE%\bin stay
rem unexpanded. Clearing a variable that doesn't exist changes nothing but tells running
rem programs (Explorer, new terminals) that the environment changed.
powershell -NoProfile -Command ^
  "$key = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('Environment', $true);" ^
  "$path = $key.GetValue('Path', '', 'DoNotExpandEnvironmentNames');" ^
  "$entries = @($path -split ';' | Where-Object { $_ } | ForEach-Object { $_.TrimEnd('\') });" ^
  "if ($entries -contains $env:INSTALL) { Write-Output ('{0} is already on your PATH' -f $env:INSTALL); exit }" ^
  "$key.SetValue('Path', (@($path -split ';' | Where-Object { $_ }) + $env:INSTALL) -join ';', 'ExpandString');" ^
  "[Environment]::SetEnvironmentVariable('JIMUSHO_NOTHING', $null, 'User');" ^
  "Write-Output ('added {0} to your PATH: open a new terminal to use it' -f $env:INSTALL)"
if errorlevel 1 exit /b 1

echo Start Menu: %START_MENU%
exit /b 0

rem :app folder name description
:app
if defined BUILD (
    echo building %2...
    call "%ROOT%\%1\build.bat" release >nul
    if errorlevel 1 (
        echo error: building %1 failed; run %1\build.bat release to see why
        exit /b 1
    )
)
set "SOURCE=%ROOT%\%1\bin\%1.exe"
if not exist "%SOURCE%" (
    echo error: %SOURCE% isn't built; run without --no-build
    exit /b 1
)
copy /y "%SOURCE%" "%INSTALL%\" >nul 2>nul
if errorlevel 1 (
    echo error: couldn't replace %INSTALL%\%1.exe; if %2 is running, close it and run this again
    exit /b 1
)
powershell -NoProfile -Command ^
  "$s = (New-Object -ComObject WScript.Shell).CreateShortcut('%START_MENU%\%2.lnk');" ^
  "$s.TargetPath = '%INSTALL%\%1.exe'; $s.WorkingDirectory = '%INSTALL%';" ^
  "$s.Description = '%2: %3 (Jimusho)'; $s.Save()"
if errorlevel 1 exit /b 1
echo installed %INSTALL%\%1.exe
exit /b 0
