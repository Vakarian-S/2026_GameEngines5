@echo off
setlocal
REM Builds and runs MemoryMonitorTests, EcsTests, ArenaTests, PhysicsTests, MessageTests,
REM ReplicationTests, FacingTests and ModelFileTests in every configuration, and GpuTests, NetTests and
REM PhysicsSystemTests on x64.
REM
REM Each suite is its own program. The monitor's tests make deliberate mistakes (double free,
REM writing before an allocation) and that output does not belong in the demo. The ECS tests
REM moved out of Main.cpp once Main had to become a real program rather than a test runner.
REM The arena's tests check the allocator the World and the frame loop take their memory from.
REM
REM   scripts\run-tests.bat            all four configurations
REM   scripts\run-tests.bat x64 Debug  just one

set "PROJ=%~dp0.."

REM cmake --preset and ctest --preset read CMakePresets.json from the current directory,
REM so run from the project root whatever directory the script was called from. setlocal
REM puts the old one back on the way out.
cd /d "%PROJ%"

where cmake >nul 2>&1
if errorlevel 1 (
    echo Could not find cmake on PATH. Install CMake, or open a Developer Prompt.
    exit /b 1
)

set FAILED=0

if "%~1"=="" (
    call :run x64   Debug
    call :run x64   Release
    call :run Win32 Debug
    call :run Win32 Release
) else (
    call :run %1 %2
)

echo.
if %FAILED%==0 (echo ALL TEST RUNS PASSED) else (echo SOME TEST RUNS FAILED)
exit /b %FAILED%

:run
set "PLAT=%~1"
set "CFG=%~2"
set "TREE=%PROJ%\build\cmake-%PLAT%"

echo.
echo ================= %CFG%-%PLAT% =================

REM One build tree per platform, each holding both configurations. Written once and reused.
REM The preset names are the platform names, and CMakePresets.json holds the generator, the
REM toolset and the build directory, so an IDE configures the same way this script does.
if exist "%TREE%\CMakeCache.txt" goto :configured

REM Never name the exit code variable RC: CMake reads RC as the path of the resource compiler.
cmake --preset %PLAT%
set "EXIT_CODE=%errorlevel%"
if not "%EXIT_CODE%"=="0" (
    echo   CONFIGURE FAILED
    set FAILED=1
    goto :eof
)

:configured

REM GpuTests needs Vulkan, NetTests GNS and PhysicsSystemTests SDL, which only the x64 tree builds
set "TARGETS=MemoryMonitorTests EcsTests ArenaTests PhysicsTests MessageTests ReplicationTests FacingTests ModelFileTests"
if /i "%PLAT%"=="x64" set "TARGETS=%TARGETS% GpuTests NetTests PhysicsSystemTests"

cmake --build --preset %PLAT%-%CFG% --target %TARGETS%
set "EXIT_CODE=%errorlevel%"
if not "%EXIT_CODE%"=="0" (
    echo   BUILD FAILED
    set FAILED=1
    goto :eof
)

REM The test preset asks for verbose output, so the checks and their counts are printed
REM rather than just "Passed".
REM
REM CTest is what makes the exit code safe here. The tests return a large negative number
REM when they crash, and "if errorlevel 1" means "1 or more", so the old hand written check
REM had to compare against 0 instead. CTest treats a crash as a failure by itself.
ctest --preset %PLAT%-%CFG%
set "EXIT_CODE=%errorlevel%"
if not "%EXIT_CODE%"=="0" (
    echo   ^<-- %CFG%-%PLAT% did not finish cleanly, exit %EXIT_CODE%
    set FAILED=1
)
goto :eof
