@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem One-command A + C/D pure C++ regression run. B has its separate PartBContentTest.
pushd "%~dp0" || exit /b 2
if not exist "run_a_tests.cmd" goto wrong_root
if not exist "run_cd_tests.cmd" goto wrong_root

echo ==========================================
echo projectSTS A + C/D regression test suites
echo ==========================================
echo.

echo [1/2] A battle-core tests
call "%~dp0run_a_tests.cmd"
set "A_RC=%ERRORLEVEL%"
echo.

echo [2/2] C/D flow, save and network integration tests
call "%~dp0run_cd_tests.cmd"
set "CD_RC=%ERRORLEVEL%"
echo.

echo ============ COMBINED SUMMARY ============
echo A suite exit code:   %A_RC%
echo C/D suite exit code: %CD_RC%
if not "%A_RC%"=="0" goto failed
if not "%CD_RC%"=="0" goto failed
echo RESULT: PASS
popd
exit /b 0

:failed
echo RESULT: FAIL
popd
exit /b 1

:wrong_root
echo ERROR: Save this script to the projectSTS repository root.
popd
exit /b 2
