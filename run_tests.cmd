@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem Run in the x86 Native Tools Command Prompt for VS 2022.
call "%~dp0run_acd_tests.cmd" || exit /b 1
call "%~dp0run_b_tests.cmd" || exit /b 1
call "%~dp0run_cd_tests.cmd" --stage || exit /b 1
echo [PASS] All four suites passed.
exit /b 0
