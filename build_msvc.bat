@echo off
setlocal
pushd "%~dp0" || exit /b 1
where cmake >nul 2>nul
if errorlevel 1 (
    echo Install CMake 3.20 or later and try again.
    goto failed
)

echo Preparing libraries in build-msvc\_deps
cmake -S . -B build-msvc -A x64 -DBUILD_TESTING=OFF -DFETCHCONTENT_BASE_DIR:PATH="%CD%\build-msvc\_deps" %*
if errorlevel 1 goto failed

cmake --build build-msvc --config Release --target gta_vcs --parallel 3
if errorlevel 1 goto failed

echo Built build-msvc\Release\gta_vcs.exe
popd
exit /b 0

:failed
popd
exit /b 1
