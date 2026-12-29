@echo off
setlocal EnableExtensions

set "ROOT=%~dp0"
if "%ROOT:~-1%"=="\" set "ROOT=%ROOT:~0,-1%"
cd /d "%ROOT%"

set "NO_PAUSE=0"
if /I "%~1"=="--no-pause" set "NO_PAUSE=1"

set "SERVER_DIR=%ROOT%\server"
set "BUILD_DIR=%SERVER_DIR%\build"
set "EXE_PATH=%BUILD_DIR%\kgp_nav.exe"
set "REQ_FILE=%ROOT%\requirements.txt"
set "DATA_DIR=%SERVER_DIR%\data"
set "CLIENT_DIR=%ROOT%\client"

echo KGP Navigator - Build
echo.

if exist "%REQ_FILE%" (
    echo [OK] requirements.txt
) else (
    echo [WARN] requirements.txt not found
)

if not exist "%SERVER_DIR%\Cmakelists.txt" (
    echo [FAIL] Missing server\Cmakelists.txt
    goto :fail
)
if not exist "%SERVER_DIR%\src\main.cpp" (
    echo [FAIL] Missing server\src\main.cpp
    goto :fail
)
if not exist "%CLIENT_DIR%\index.html" echo [WARN] client\index.html not found

if not exist "%DATA_DIR%\outdoor\campus_graph.json" (
    echo [FAIL] Missing server\data\outdoor\campus_graph.json
    goto :fail
)
if not exist "%DATA_DIR%\outdoor\campus_buildings.json" (
    echo [FAIL] Missing server\data\outdoor\campus_buildings.json
    goto :fail
)
if not exist "%DATA_DIR%\indoor\*.json" echo [WARN] No indoor graph files in server\data\indoor
if not exist "%CLIENT_DIR%\data\outdoor\*.geojson" echo [WARN] No GeoJSON files in client\data\outdoor

set "CMAKE_EXE="
set "CXX_EXE="
set "MAKE_EXE="
set "GENERATOR="
set "MINGW_BIN="

call :find_tool cmake.exe CMAKE_EXE
call :find_tool g++.exe CXX_EXE
call :find_tool mingw32-make.exe MAKE_EXE

if not defined CMAKE_EXE call :check_msys_dirs cmake.exe CMAKE_EXE
if not defined CXX_EXE call :check_msys_dirs g++.exe CXX_EXE
if not defined MAKE_EXE call :check_msys_dirs mingw32-make.exe MAKE_EXE

if defined MAKE_EXE set "GENERATOR=MinGW Makefiles"
if defined GENERATOR goto :toolchain_ready

call :find_tool ninja.exe MAKE_EXE
if not defined MAKE_EXE call :check_msys_dirs ninja.exe MAKE_EXE
if defined MAKE_EXE set "GENERATOR=Ninja"

:toolchain_ready
if not defined CMAKE_EXE (
    echo [FAIL] cmake.exe not found. Install MSYS2: pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-make
    goto :fail
)
if not defined CXX_EXE (
    echo [FAIL] g++.exe not found. Install MSYS2: pacman -S mingw-w64-ucrt-x86_64-gcc
    goto :fail
)
if not defined MAKE_EXE (
    echo [FAIL] Neither mingw32-make.exe nor ninja.exe found.
    goto :fail
)

for %%F in ("%CXX_EXE%") do set "MINGW_BIN=%%~dpF"
if "%MINGW_BIN:~-1%"=="\" set "MINGW_BIN=%MINGW_BIN:~0,-1%"
set "PATH=%MINGW_BIN%;%PATH%"

echo [OK] cmake: %CMAKE_EXE%
echo [OK] g++  : %CXX_EXE%
echo [OK] make : %MAKE_EXE% (%GENERATOR%)

"%CXX_EXE%" --version >nul 2>&1
if errorlevel 1 (
    echo [FAIL] g++.exe failed to run
    goto :fail
)

"%CMAKE_EXE%" --version 2>&1 | findstr /C:"CMake Error" >nul
if not errorlevel 1 (
    echo [FAIL] cmake.exe reported an error:
    "%CMAKE_EXE%" --version
    goto :fail
)
"%CMAKE_EXE%" --version >nul 2>&1
if errorlevel 1 (
    echo [FAIL] cmake.exe failed to run
    goto :fail
)

set "PYTHON_EXE="
call :find_tool python.exe PYTHON_EXE
if not defined PYTHON_EXE call :find_tool py.exe PYTHON_EXE
if defined PYTHON_EXE if exist "%REQ_FILE%" (
    "%PYTHON_EXE%" -c "import importlib.metadata as m, re, sys; reqs=[re.match(r'[A-Za-z0-9_.-]+', l.strip()).group(0) for l in open(sys.argv[1], encoding='utf-8') if l.strip() and not l.strip().startswith('#')]; inst={(d.metadata.get('Name') or '').lower().replace('_','-') for d in m.distributions()}; miss=[p for p in reqs if p.lower().replace('_','-') not in inst]; print('MISSING=' + ','.join(miss))" "%REQ_FILE%" > "%TEMP%\kgp_req_check.txt" 2>nul
    if exist "%TEMP%\kgp_req_check.txt" (
        for /f "usebackq tokens=1,* delims==" %%A in ("%TEMP%\kgp_req_check.txt") do (
            if "%%A"=="MISSING" (
                if "%%B"=="" (
                    echo [OK] Optional Python requirements installed
                ) else (
                    echo [INFO] Optional Python packages missing: %%B
                )
            )
        )
        del /f /q "%TEMP%\kgp_req_check.txt" >nul 2>&1
    )
)

if not exist "%SERVER_DIR%\include\nlohmann" mkdir "%SERVER_DIR%\include\nlohmann"
set "CURL_EXE="
call :find_tool curl.exe CURL_EXE
if not defined CURL_EXE if exist "%SystemRoot%\System32\curl.exe" set "CURL_EXE=%SystemRoot%\System32\curl.exe"

if exist "%SERVER_DIR%\include\httplib.h" (
    for %%F in ("%SERVER_DIR%\include\httplib.h") do if %%~zF LEQ 0 del /f /q "%SERVER_DIR%\include\httplib.h" >nul 2>&1
)
if not exist "%SERVER_DIR%\include\httplib.h" (
    if not defined CURL_EXE (
        echo [FAIL] Missing server\include\httplib.h and curl.exe not found
        goto :fail
    )
    echo [INFO] Downloading httplib.h...
    "%CURL_EXE%" -sSL --fail "https://raw.githubusercontent.com/yhirose/cpp-httplib/master/httplib.h" -o "%SERVER_DIR%\include\httplib.h"
    if errorlevel 1 (
        del /f /q "%SERVER_DIR%\include\httplib.h" >nul 2>&1
        echo [FAIL] Failed to download httplib.h
        goto :fail
    )
)

if exist "%SERVER_DIR%\include\nlohmann\json.hpp" (
    for %%F in ("%SERVER_DIR%\include\nlohmann\json.hpp") do if %%~zF LEQ 0 del /f /q "%SERVER_DIR%\include\nlohmann\json.hpp" >nul 2>&1
)
if not exist "%SERVER_DIR%\include\nlohmann\json.hpp" (
    if not defined CURL_EXE (
        echo [FAIL] Missing server\include\nlohmann\json.hpp and curl.exe not found
        goto :fail
    )
    echo [INFO] Downloading nlohmann\json.hpp...
    "%CURL_EXE%" -sSL --fail "https://raw.githubusercontent.com/nlohmann/json/develop/single_include/nlohmann/json.hpp" -o "%SERVER_DIR%\include\nlohmann\json.hpp"
    if errorlevel 1 (
        del /f /q "%SERVER_DIR%\include\nlohmann\json.hpp" >nul 2>&1
        echo [FAIL] Failed to download json.hpp
        goto :fail
    )
)

tasklist /FI "IMAGENAME eq kgp_nav.exe" 2>nul | find /I "kgp_nav.exe" >nul
if not errorlevel 1 (
    echo [FAIL] kgp_nav.exe is running. Stop it before rebuilding.
    goto :fail
)

set "EXPECTED_SRC=%SERVER_DIR:\=/%"
set "NEED_CLEAN=0"
set "CACHED_SRC="
set "CACHED_GEN="
if not exist "%BUILD_DIR%\CMakeCache.txt" goto :cache_ok

for /f "usebackq tokens=2 delims==" %%A in (`findstr /B /C:"CMAKE_HOME_DIRECTORY:INTERNAL=" "%BUILD_DIR%\CMakeCache.txt"`) do set "CACHED_SRC=%%A"
for /f "usebackq tokens=2 delims==" %%A in (`findstr /B /C:"CMAKE_GENERATOR:INTERNAL=" "%BUILD_DIR%\CMakeCache.txt"`) do set "CACHED_GEN=%%A"

if not defined CACHED_SRC set "NEED_CLEAN=1"
if defined CACHED_SRC if /I not "%CACHED_SRC%"=="%EXPECTED_SRC%" set "NEED_CLEAN=1"
if defined CACHED_GEN if /I not "%CACHED_GEN%"=="%GENERATOR%" set "NEED_CLEAN=1"

:cache_ok
if "%NEED_CLEAN%"=="1" (
    echo [INFO] Clearing stale CMake cache...
    if exist "%BUILD_DIR%\CMakeCache.txt" del /f /q "%BUILD_DIR%\CMakeCache.txt" >nul 2>&1
    if exist "%BUILD_DIR%\CMakeFiles" rmdir /s /q "%BUILD_DIR%\CMakeFiles" >nul 2>&1
)

if not exist "%BUILD_DIR%" mkdir "%BUILD_DIR%"

"%CMAKE_EXE%" -S "%SERVER_DIR%" -B "%BUILD_DIR%" -G "%GENERATOR%" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER="%CXX_EXE%" -DCMAKE_MAKE_PROGRAM="%MAKE_EXE%" -Wno-dev
if errorlevel 1 (
    echo [FAIL] CMake configure failed
    goto :fail
)

"%CMAKE_EXE%" --build "%BUILD_DIR%" --parallel
if errorlevel 1 (
    echo [FAIL] Build failed
    goto :fail
)

if not exist "%EXE_PATH%" (
    echo [FAIL] Missing output: %EXE_PATH%
    goto :fail
)

for %%F in ("%EXE_PATH%") do echo [OK] Built %EXE_PATH% (%%~zF bytes)
echo Run run.bat to start the server.
if "%NO_PAUSE%"=="0" pause
exit /b 0

:find_tool
set "%~2="
for /f "delims=" %%I in ('where %~1 2^>nul') do (
    if not defined %~2 set "%~2=%%I"
)
exit /b 0

:check_msys_dirs
set "%~2="
for %%D in (
    "C:\msys64\ucrt64\bin"
    "C:\msys64\mingw64\bin"
    "C:\msys64\clang64\bin"
    "C:\mingw64\bin"
    "C:\MinGW\bin"
) do (
    if not defined %~2 if exist "%%~D\%~1" set "%~2=%%~D\%~1"
)
exit /b 0

:fail
if "%NO_PAUSE%"=="0" pause
exit /b 1
