@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem Run from the repository root using the VS x86 Developer Command Prompt.
pushd "%~dp0" || exit /b 2
if not exist "Classes\Battle.h" goto wrong_root
if not exist "tests\" goto wrong_root
where cl.exe >nul 2>&1
if errorlevel 1 goto no_compiler
set "OUT=%TEMP%\projectSTS-A-%RANDOM%-%RANDOM%"
if exist "%OUT%" goto log_error
mkdir "%OUT%" >nul 2>&1
if errorlevel 1 goto log_error
set "TOTAL=0"
set "PASSED=0"
set "FAILED=0"
set "MISSING=0"
echo A module regression tests - MSVC C++17
echo Logs: "%OUT%"
echo.
for %%T in (
    CardInstanceTest
    CombatantInitTest
    CombatantTest
    DeckTest
    BattleInterfaceTest
    BattleTest
    BattleEffectTest
    BattleTurnTest
    BattleEnemyTest
    BattleOutcomeTest
    BattlePowerTest
    BattleRelicTest
    BattleChainTest
    BattleSpecialCardTest
    BattleSpecialEnemyTest
    BattleEventTest
    BattleGameDataTest
    CoopBattleHostTest
    CoopNetworkBridgeTest
    CoopNoticeBatchTest
) do call :run_one %%T

echo.
echo ============ SUMMARY ============
echo TOTAL:   %TOTAL%
echo PASS:    %PASSED%
echo FAIL:    %FAILED%
echo MISSING: %MISSING%
echo Logs: "%OUT%"
> "%OUT%\summary.txt" (
    echo TOTAL:   %TOTAL%
    echo PASS:    %PASSED%
    echo FAIL:    %FAILED%
    echo MISSING: %MISSING%
)
set "RC=0"
if not "%FAILED%"=="0" set "RC=1"
if not "%MISSING%"=="0" set "RC=1"
popd
exit /b %RC%

:run_one
set /a TOTAL+=1 >nul
if not exist "tests\%~1.cpp" (
    echo [MISSING] %~1.cpp
    set /a MISSING+=1 >nul
    > "%OUT%\%~1.log" echo Missing tests\%~1.cpp
    exit /b 0
)
echo [BUILD] %~1
cl /nologo /EHsc /std:c++17 /utf-8 /UNDEBUG /I"Classes" "tests\%~1.cpp" /Fo"%OUT%\%~1.obj" /Fe"%OUT%\%~1.exe" > "%OUT%\%~1.log" 2>&1
if errorlevel 1 (
    echo [FAIL: compile] %~1
    type "%OUT%\%~1.log"
    set /a FAILED+=1 >nul
    exit /b 0
)
if not exist "%OUT%\%~1.exe" (
    echo [FAIL: no executable] %~1
    set /a FAILED+=1 >nul
    exit /b 0
)
"%OUT%\%~1.exe" >> "%OUT%\%~1.log" 2>&1
if errorlevel 1 goto run_failed
if not "%ERRORLEVEL%"=="0" goto run_failed
echo [PASS] %~1
set /a PASSED+=1 >nul
exit /b 0

:run_failed
echo [FAIL: runtime] %~1
type "%OUT%\%~1.log"
set /a FAILED+=1 >nul
exit /b 0

:wrong_root
echo ERROR: Save this script to the projectSTS repository root.
popd
exit /b 2

:no_compiler
echo ERROR: Open the x86 Native Tools Command Prompt for Visual Studio 2026.
popd
exit /b 2

:log_error
echo ERROR: Cannot create a fresh test output directory in TEMP.
popd
exit /b 2
