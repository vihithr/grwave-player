@echo off
rem Native core tests after a full rebuild. Use after a header-only change: Ninja's MSVC dependency scan does not
rem always see headers through the C:\grw junction, so test-native.cmd can link stale objects.
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
where cl >nul 2>&1 || exit /b 1
set "PATH=C:\Users\Administrator\AppData\Roaming\Python\Python312\Scripts;%PATH%"
if not exist C:\grw\CMakeLists.txt mklink /J C:\grw "%~dp0.." >nul
cd /d C:\grw
if not exist build-native\build.ninja cmake -G Ninja -S . -B build-native -DGRWAVE_BUILD_TESTS=ON || exit /b 1
cmake --build build-native --clean-first || exit /b 1
if "%~1"=="" (build-native\grwave_tests.exe) else (build-native\grwave_tests.exe %1)
exit /b %ERRORLEVEL%
