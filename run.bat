@echo off
setlocal EnableExtensions

set "ROOT=%~dp0"
if "%ROOT:~-1%"=="\" set "ROOT=%ROOT:~0,-1%"
cd /d "%ROOT%"

set "NO_PAUSE=0"
set "PORT=8080"
set "DATA_DIR=server/data"
set "POS_INDEX=0"

:parse_args
if "%~1"=="" goto :args_done
if /I "%~1"=="--no-pause" (
    set "NO_PAUSE=1"
    shift
    goto :parse_args
)
if "%POS_INDEX%"=="0" (
    set "PORT=%~1"
    set "POS_INDEX=1"
    shift
    goto :parse_args
)
if "%POS_INDEX%"=="1" (
    set "DATA_DIR=%~1"
    set "POS_INDEX=2"
    shift
    goto :parse_args
)
shift
goto :parse_args

:args_done
set "EXE_PATH=%ROOT%\server\build\kgp_nav.exe"

if not exist "%EXE_PATH%" (
    echo [INFO] Binary not found, running build.bat...
    call "%ROOT%\build.bat" --no-pause
    if errorlevel 1 goto :fail
    if not exist "%EXE_PATH%" goto :fail
)

if not exist "%DATA_DIR%\outdoor\campus_graph.json" (
    echo [FAIL] Missing %DATA_DIR%\outdoor\campus_graph.json
    goto :fail
)
if not exist "%DATA_DIR%\outdoor\campus_buildings.json" (
    echo [FAIL] Missing %DATA_DIR%\outdoor\campus_buildings.json
    goto :fail
)
if not exist "%ROOT%\client\index.html" echo [WARN] client\index.html not found

where libstdc++-6.dll >nul 2>&1
if errorlevel 1 (
    for %%D in (
        "C:\msys64\ucrt64\bin"
        "C:\msys64\mingw64\bin"
        "C:\msys64\clang64\bin"
        "C:\mingw64\bin"
        "C:\MinGW\bin"
    ) do (
        if exist "%%~D\libstdc++-6.dll" (
            set "PATH=%%~D;%PATH%"
            goto :dll_ready
        )
    )
)
:dll_ready

netstat -ano 2>nul | findstr /R /C:":%PORT% .*LISTENING" >nul
if not errorlevel 1 echo [WARN] Port %PORT% is already in use.

echo Starting KGP Navigator at http://127.0.0.1:%PORT%/
"%EXE_PATH%" %PORT% "%DATA_DIR%"
set "EXIT_CODE=%ERRORLEVEL%"

if not "%EXIT_CODE%"=="0" echo [FAIL] Server exited with code %EXIT_CODE%
if "%NO_PAUSE%"=="0" pause
exit /b %EXIT_CODE%

:fail
if "%NO_PAUSE%"=="0" pause
exit /b 1
