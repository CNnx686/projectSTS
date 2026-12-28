@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem Run from any directory; requires the x86 Native Tools Command Prompt.
pushd "%~dp0" || exit /b 2
if not exist "tests\test_main.cpp" goto wrong_root
if not exist "Classes\net\CoopSession.cpp" goto wrong_root
where cl.exe >nul 2>&1
if errorlevel 1 goto no_compiler

rem Resolve the original Cocos2d-x SDK only for its bundled RapidJSON headers.
set "ENGINE_ROOT="
if exist "%~dp0cocos2d\external\json\document.h" set "ENGINE_ROOT=%~dp0cocos2d"
if not defined ENGINE_ROOT if defined COCOS2DX_ROOT if exist "%COCOS2DX_ROOT%\external\json\document.h" set "ENGINE_ROOT=%COCOS2DX_ROOT%"
if not defined ENGINE_ROOT if exist "%~dp0cocos2d\external\rapidjson\include\json\document.h" set "ENGINE_ROOT=%~dp0cocos2d"
if not defined ENGINE_ROOT goto no_engine

set "OUT=%TEMP%\projectSTS-CD-%RANDOM%-%RANDOM%"
if exist "%OUT%" goto log_error
mkdir "%OUT%" >nul 2>&1
if errorlevel 1 goto log_error
set "PROJECTSTS_CONTENT_DIR=%CD%\Resources"

set "SUITE_SOURCES=tests\test_main.cpp tests\test_map_generator.cpp tests\test_runstate_reward.cpp tests\test_save_rest.cpp tests\test_net_coop.cpp tests\test_stage_a_bridge.cpp"
if /I "%~1"=="--stage" set "SUITE_SOURCES=tests\StageABridgeTest.cpp"
if /I "%~1"=="--expedition" set "SUITE_SOURCES=tests\ExpeditionTest.cpp"
echo C+D integration regression tests - MSVC C++17
echo Content: "%PROJECTSTS_CONTENT_DIR%"
echo Logs: "%OUT%"
echo.

cl /nologo /EHsc /std:c++17 /utf-8 /UNDEBUG /I"Classes" /I"%ENGINE_ROOT%\external" /I"%ENGINE_ROOT%\external\rapidjson\include" ^
  %SUITE_SOURCES% ^
  Classes\adventure\MapGenerator.cpp ^
  Classes\adventure\Reward.cpp ^
  Classes\adventure\RunState.cpp ^
  Classes\adventure\SaveManager.cpp ^
  Classes\adapters\MockGameData.cpp ^
  Classes\adapters\DefaultContentSource.cpp ^
  Classes\content\CardLibrary.cpp ^
  Classes\net\CoopSession.cpp ^
  Classes\net\NetProtocol.cpp ^
  Classes\net\TcpClient.cpp ^
  Classes\net\RoomDiscovery.cpp ^
  Classes\net\TcpServer.cpp ^
  /Fo"%OUT%\\" /Fe"%OUT%\cd_tests.exe" /link Ws2_32.lib > "%OUT%\build.log" 2>&1
if errorlevel 1 goto build_failed
if not exist "%OUT%\cd_tests.exe" goto build_failed

"%OUT%\cd_tests.exe" > "%OUT%\run.log" 2>&1
set "RC=%ERRORLEVEL%"
type "%OUT%\run.log"
echo.
echo Logs: "%OUT%"
popd
exit /b %RC%

:build_failed
echo [FAIL] C+D test suite compilation
type "%OUT%\build.log"
echo Logs: "%OUT%"
popd
exit /b 1

:wrong_root
echo ERROR: This script must be stored in the projectSTS repository root.
popd
exit /b 2

:no_compiler
echo ERROR: Open the x86 Native Tools Command Prompt for Visual Studio.
popd
exit /b 2

:no_engine
echo ERROR: Set COCOS2DX_ROOT to the original Cocos2d-x 3.17.2 SDK root,
echo or create the repository-local cocos2d directory link.
popd
exit /b 2

:log_error
echo ERROR: Cannot create a fresh test output directory in TEMP.
popd
exit /b 2
