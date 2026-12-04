@echo off
rem Native core tests with MSVC (no Emscripten). Usage: scripts\test-native.cmd [test_name]
rem vcvars can leave ERRORLEVEL 1 after a harmless vswhere warning, so test for the compiler instead of its exit code.
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
where cl >nul 2>&1 || exit /b 1
set "PATH=C:\Users\Administrator\AppData\Roaming\Python\Python312\Scripts;%PATH%"
rem Ninja cannot read the non-ASCII repo path; build through an ASCII junction (mklink /J C:\grw <repo>).
if not exist C:\grw\CMakeLists.txt mklink /J C:\grw "%~dp0.." >nul
cd /d C:\grw
if not exist build-native\build.ninja cmake -G Ninja -S . -B build-native -DGRWAVE_BUILD_TESTS=ON || exit /b 1
cmake --build build-native || exit /b 1
if "%~1"=="" (build-native\grwave_tests.exe) else (build-native\grwave_tests.exe %1)
rem End with the runner's own code: it is 0 only when every test passed (whatever an earlier line left behind).
exit /b %ERRORLEVEL%
