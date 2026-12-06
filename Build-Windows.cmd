@echo off
setlocal EnableExtensions DisableDelayedExpansion
title Build Click Before Frames 4.0.3 Legacy for Windows
pushd "%~dp0" || exit /b 1
if not exist "src\main.cpp" goto :extract
if not exist "mod.json" goto :extract

echo This builds basu.input-buffer-v4.0.3-legacy.geode beside this file.
echo The first build downloads the Geode SDK and dependencies.
echo Missing development tools can be installed with Windows Package Manager.
echo Visual Studio C++ Build Tools can require several GB.
echo.
choice /m "Continue with the build and install any missing tools"
if errorlevel 2 goto :cancel

call :findVS
if defined CBF_VS goto :loadVS
where winget.exe >nul 2>nul || goto :noWinget
winget install -e --id Microsoft.VisualStudio.2022.BuildTools --source winget --override "--passive --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
call :findVS
if not defined CBF_VS goto :noVS

:loadVS
call "%CBF_VS%\VC\Auxiliary\Build\vcvars64.bat" || goto :failed
set "PATH=%ProgramFiles%\LLVM\bin;%CBF_VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%CBF_VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%ProgramFiles%\CMake\bin;%ProgramFiles%\Git\cmd;%LOCALAPPDATA%\Microsoft\WinGet\Links;%PATH%"
call :tool git Git.Git || goto :failed
call :tool cmake Kitware.CMake || goto :failed
call :tool ninja Ninja-build.Ninja || goto :failed
call :tool clang++ LLVM.LLVM || goto :failed
call :tool geode GeodeSDK.GeodeCLI || goto :failed

set "CBF_CACHE=%LOCALAPPDATA%\CBF-build\v4.0.0"
set "GEODE_SDK=%CBF_CACHE%\geode-v6.0.0"
set "CPM_SOURCE_CACHE=%CBF_CACHE%\deps"
if not exist "%CBF_CACHE%" mkdir "%CBF_CACHE%" || goto :failed
if not exist "%GEODE_SDK%\CMakeLists.txt" (
    git -c core.longpaths=true clone --depth 1 --branch v6.0.0 --recurse-submodules --shallow-submodules https://github.com/geode-sdk/geode.git "%GEODE_SDK%" || goto :failed
)
geode sdk install-binaries --platform win --version 6.0.0 || goto :failed
cmake -S . -B build-win-v4 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_CXX_SCAN_FOR_MODULES=OFF "-DGEODE_CODEGEN_CMAKE_ARGS=-DCMAKE_C_COMPILER=clang;-DCMAKE_CXX_COMPILER=clang++;-G Ninja" -DGEODE_DONT_INSTALL_MODS=ON -DGEODE_TARGET_PLATFORM=Win64 || goto :failed
cmake --build build-win-v4 --config Release --parallel 4 || goto :failed
set "CBF_PACKAGE="
for /r "build-win-v4" %%P in (basu.input-buffer.geode) do if exist "%%P" set "CBF_PACKAGE=%%P"
if not defined CBF_PACKAGE goto :failed
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Verify-Windows-Package.ps1" -Package "%CBF_PACKAGE%" || goto :failed
copy /y "%CBF_PACKAGE%" "basu.input-buffer-v4.0.3-legacy.geode" >nul || goto :failed
echo.
echo Finished. Your file is "%CD%\basu.input-buffer-v4.0.3-legacy.geode".
pause
popd
exit /b 0

:findVS
set "CBF_VS="
set "CBF_VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%CBF_VSWHERE%" exit /b 0
for /f "usebackq delims=" %%I in (`"%CBF_VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "CBF_VS=%%I"
exit /b 0

:tool
where "%~1.exe" >nul 2>nul && exit /b 0
where winget.exe >nul 2>nul || (echo Install Windows App Installer to obtain winget, then retry. & exit /b 1)
winget install -e --id "%~2" --source winget
rem Keep the active Visual Studio environment and append newly registered installer paths.
for /f "usebackq delims=" %%D in (`powershell -NoProfile -Command "[Environment]::GetEnvironmentVariable('Path','Machine') + ';' + [Environment]::GetEnvironmentVariable('Path','User')"`) do set "PATH=%PATH%;%%D"
where "%~1.exe" >nul 2>nul && exit /b 0
echo Could not find %~1 after installing %~2. Open a fresh window and run this file again.
exit /b 1

:extract
echo Choose Extract All on the ZIP first, then open Build-Windows.cmd in the extracted folder.
goto :failed
:noWinget
echo Install App Installer from the Microsoft Store, then run this file again.
goto :failed
:noVS
echo In Visual Studio Installer, add Desktop development with C++ and a Windows SDK, then retry.
:failed
echo.
echo Build did not finish. The first error above explains where it stopped.
pause
popd
exit /b 1
:cancel
popd
exit /b 0
