@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "home=%~dp0"

set "mode="
if /I "%~1"=="run" set "mode=run"
if /I "%~1"=="asm" set "mode=asm"
if /I "%~1"=="build" set "mode=build"
if not defined mode goto usage
if "%~2"=="" goto usage
set "source=%~f2"
set "target=%~dpn2.exe"
set "extension=%~x2"
set "optimize="
set "arguments="
shift
shift
:options
if "%~1"=="" goto options_done
if "%~1"=="--" if "%mode%"=="run" goto program_arguments
if /I not "%~1"=="-O" goto usage
set "optimize=-O"
shift
goto options
rem What follows -- is passed to the program, with its quotes.
:program_arguments
shift
if [%1]==[] goto options_done
set arguments=%arguments% %1
goto program_arguments
:options_done
if /I not "%extension%"==".sugya" goto not_sugya
if not exist "%source%" goto no_source
if "%mode%"=="build" if exist "%target%" goto exists

where cl >nul 2>nul
if errorlevel 1 goto no_tools
where ml64 >nul 2>nul
if errorlevel 1 goto no_tools

set "work=%TEMP%\sugya-%RANDOM%-%RANDOM%"
mkdir "%work%"
if errorlevel 1 exit /b 1
set "status=1"
set "log=%work%\log.txt"

rem The tools print file names even on success, so show their output only on failure.
cl /nologo /std:c++17 /utf-8 /O2 /EHsc /Fo"%work%\sugyac.obj" /Fe"%work%\sugyac.exe" "%home%sugya.cpp" >"%log%" 2>&1
if errorlevel 1 goto tool_failed

"%work%\sugyac.exe" "%source%" %optimize% --platform windows --arch x86_64 >"%work%\out.asm"
if errorlevel 1 goto finish
if "%mode%"=="asm" goto show

rem Exceptions need another version of these.
set "exceptions="
findstr /C:"sugya_land" "%work%\out.asm" >nul
if not errorlevel 1 set "exceptions=/DSUGYA_EXCEPTIONS"
cl /nologo /c /TC /utf-8 /O2 %exceptions% /Fo"%work%\runtime.obj" "%home%runtime.c" >"%log%" 2>&1
if errorlevel 1 goto tool_failed
ml64 /nologo /c /Fo "%work%\program.obj" "%work%\out.asm" >"%log%" 2>&1
if errorlevel 1 goto tool_failed
rem Only programs with async functions or promises need async.c.
set "tasks="
set "define="
findstr /C:"sugya_task_" "%work%\out.asm" >nul
if errorlevel 1 goto check_window
cl /nologo /c /TC /utf-8 /O2 %exceptions% /Fo"%work%\async.obj" "%home%async.c" >"%log%" 2>&1
if errorlevel 1 goto tool_failed
set "tasks="%work%\async.obj""
set "define=/DSUGYA_ASYNC"
:check_window
rem Only programs that open a window need the graphics libraries.
set "window="
findstr /C:"sugya_window_" "%work%\out.asm" >nul
if errorlevel 1 goto link
cl /nologo /c /TC /utf-8 /O2 %define% /Fo"%work%\window.obj" "%home%window.c" >"%log%" 2>&1
if errorlevel 1 goto tool_failed
cl /nologo /c /std:c++17 /utf-8 /O2 /EHsc /Fo"%work%\window_windows.obj" "%home%window_windows.cpp" >"%log%" 2>&1
if errorlevel 1 goto tool_failed
set "window="%work%\window.obj" "%work%\window_windows.obj" user32.lib gdi32.lib gdiplus.lib usp10.lib ole32.lib"
:link
cl /nologo /Fe"%work%\program.exe" "%work%\program.obj" "%work%\runtime.obj" %tasks% %window% >"%log%" 2>&1
if errorlevel 1 goto tool_failed
if "%mode%"=="build" goto install

"%work%\program.exe" %arguments%
set "status=%ERRORLEVEL%"
goto finish

:show
type "%work%\out.asm"
set "status=0"
goto finish

:install
move "%work%\program.exe" "%target%" >nul
if errorlevel 1 goto finish
for %%F in ("%target%") do echo %%~fF
set "status=0"
goto finish

:tool_failed
type "%log%" 1>&2

:finish
rd /s /q "%work%" 2>nul
exit /b %status%

:not_sugya
echo Expected .sugya file 1>&2
exit /b 1

:no_source
echo Cannot open "%source%" 1>&2
exit /b 1

:exists
echo Output already exists: "%target%". Move it first or use run. 1>&2
exit /b 1

:no_tools
echo cl.exe and ml64.exe are required. 1>&2
echo Run this command from an x64 Native Tools Command Prompt for Visual Studio. 1>&2
exit /b 1

:usage
echo Usage: sugya.cmd build^|run^|asm file.sugya [-O] [-- arguments] 1>&2
exit /b 1
