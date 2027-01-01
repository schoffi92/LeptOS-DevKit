@echo off
rem leptos-sim.cmd - run a LeptOS app on this PC, in the LeptOS simulator
rem (docs/simulator.md): leptos-sim's Windows twin, for cmd and PowerShell.
rem
rem   leptos-sim [options] myapp.lapp     the pack, as `make lapp` makes it
rem   leptos-sim [options] folder         an app's folder laid out as in its pack
rem   leptos-sim [options] -- program [args]   a program on the simulated
rem                                       LeptOS (lua --test /apps/myapp, with
rem                                       --mount myapp.lapp)
rem
rem Options as leptos-sim's: --as UID, --lang CODE, --screen WxH, --scale N,
rem --mount F, --cmodules DIR (Lua modules in C, built in WSL with
rem LEPTOS_SIM_HOST=windows leptos-cc --sim), --driver PROGRAM, --test SCRIPT, --fresh. The simulated
rem machine's disk is kept between runs in %LOCALAPPDATA%\leptos-sim
rem (LEPTOS_SIM_STATE names another folder).
setlocal EnableExtensions DisableDelayedExpansion
set "SIM=%~dp0..\sim\windows"
set "STATE=%LOCALAPPDATA%\leptos-sim"
if defined LEPTOS_SIM_STATE set "STATE=%LEPTOS_SIM_STATE%"
rem No ( ) blocks where a path is expanded: a ")" in it would end them.
if exist "%SIM%\simkernel.exe" goto have_sim
echo leptos-sim: this devkit has no Windows simulator, in "%SIM%" 1>&2
exit /b 1
:have_sim
set "ARGS="
set "FRESH="
set "APP="

:next
if "%~1"=="" goto run
if /i "%~1"=="--fresh" (set "FRESH=1" & shift & goto next)
if "%~1"=="--" goto program
if /i "%~1"=="--test" goto test
if /i "%~1"=="--mount" goto mount
if /i "%~1"=="--cmodules" goto cmodules
if /i "%~1"=="--as" goto pair
if /i "%~1"=="--lang" goto pair
if /i "%~1"=="--screen" goto pair
if /i "%~1"=="--scale" goto pair
if /i "%~1"=="--driver" goto pair
if /i "%~x1"==".lapp" goto lapp
if exist "%~f1\manifest.json" goto folder
echo leptos-sim: "%~1" is neither a .lapp nor an app's folder 1>&2
exit /b 2

:program
shift
if "%~1"=="" goto run
set "ARGS=%ARGS% --"
:program_arg
if "%~1"=="" goto have_program
set "ARGS=%ARGS% "%~1""
shift
goto program_arg
:have_program
set "APP=1"
goto run

:lapp
if exist "%~f1" goto lapp_ok
echo leptos-sim: no such pack: "%~1" 1>&2
exit /b 1
:lapp_ok
set "ARGS=%ARGS% --lapp "%~f1""
set "APP=1"
shift
goto next

:folder
call :folder_path "%~f1"
set "ARGS=%ARGS% --app "%FOLDER%""
set "APP=1"
shift
goto next

:pair
if "%~2"=="" goto no_value
set "ARGS=%ARGS% %~1 "%~2""
shift
shift
goto next
:no_value
echo leptos-sim: %~1 needs a value 1>&2
exit /b 2

:mount
if exist "%~f2" goto mount_ok
echo leptos-sim: --mount needs a pack or folder 1>&2
exit /b 2
:mount_ok
call :folder_path "%~f2"
set "ARGS=%ARGS% --mount "%FOLDER%""
shift
shift
goto next

:cmodules
if exist "%~f2\*" goto cmodules_ok
echo leptos-sim: --cmodules needs a folder 1>&2
exit /b 2
:cmodules_ok
call :folder_path "%~f2"
set "ARGS=%ARGS% --cmodules "%FOLDER%""
shift
shift
goto next

:test
if exist "%~f2" goto test_ok
echo leptos-sim: --test needs a script file 1>&2
exit /b 2
:test_ok
set "LEPTOS_SIM_SCRIPT=%~f2"
if not defined LEPTOS_SIM_SHOTS set "LEPTOS_SIM_SHOTS=%CD%"
set "ARGS=%ARGS% --driver simdriver"
shift
shift
goto next

:run
if defined APP goto have_app
echo usage: leptos-sim [options] myapp.lapp ^| folder ^| -- program [args] 1>&2
exit /b 2
:have_app
rem The disk: the devkit's root, copied on the first run, and again when
rem the devkit changes (or --fresh).
fc /b "%SIM%\VERSION" "%STATE%\VERSION" >nul 2>&1 || set "FRESH=1"
if not defined FRESH goto start
if not exist "%STATE%\root" goto fresh_disk
rem Only a disk the simulator made is replaced, never someone's own "root".
if exist "%STATE%\.leptos-sim" goto old_disk
findstr /b /c:"LeptOS" "%STATE%\VERSION" >nul 2>&1 && goto old_disk
echo leptos-sim: "%STATE%\root" is not a disk the simulator made; name another folder in LEPTOS_SIM_STATE, or move it away 1>&2
exit /b 1
:old_disk
echo leptos-sim: a fresh disk from the devkit's root, in "%STATE%"
type nul > "%STATE%\.leptos-sim"
del /q "%STATE%\VERSION" 2>nul
rmdir /s /q "%STATE%\root"
if exist "%STATE%\root" goto no_disk
:fresh_disk
if not exist "%STATE%" mkdir "%STATE%"
type nul > "%STATE%\.leptos-sim"
robocopy "%SIM%\root" "%STATE%\root" /E /NFL /NDL /NJH /NJS /NP >nul
if errorlevel 8 goto no_disk
del /q "%STATE%\root.owners" 2>nul
copy /y "%SIM%\root.modes" "%STATE%\root.modes" >nul
copy /y "%SIM%\VERSION" "%STATE%\VERSION" >nul
:start
"%SIM%\simkernel.exe" "%SIM%\bin\siminit" --root "%STATE%\root" %ARGS%
exit /b %ERRORLEVEL%
:no_disk
echo leptos-sim: cannot make the disk in "%STATE%" (is the simulator still running, or the drive full?) 1>&2
exit /b 1

rem FOLDER = the path without a last backslash, which would quote the " after
rem it in the simulator's command line ("D:\" becomes "D:\.").
:folder_path
set "FOLDER=%~1"
if not "%FOLDER:~-1%"=="\" exit /b 0
set "FOLDER=%FOLDER:~0,-1%"
if "%FOLDER:~-1%"==":" set "FOLDER=%FOLDER%\."
exit /b 0
