@echo off
rem LoudMix (Nine Hands DSP) : compilation locale du VST3 sous Windows
rem Prerequis : Visual Studio 2022 ("Developpement Desktop en C++") et CMake 3.22+
rem JUCE 8.0.15 : dossier JUCE\ a cote de ce fichier s'il existe, sinon archive zip telechargee (sans git)
rem Usage : build_windows.bat          -> dist\LoudMix.vst3
rem         build_windows.bat install  -> copie aussi dans C:\Program Files\Common Files\VST3 (admin)
setlocal
cd /d "%~dp0"
set "HERE=%CD%"
if not "%HERE:~200%"=="" echo ATTENTION : chemin tres long, risque de depasser la limite de 260 caracteres de Windows.
if exist build\_deps\juce-subbuild if not exist build\_deps\juce-src\CMakeLists.txt rmdir /s /q build\_deps\juce-subbuild
cmake -B build -G "Visual Studio 17 2022" -A x64 || goto :err
cmake --build build --config Release --parallel || goto :err
if exist dist\LoudMix.vst3 rmdir /s /q dist\LoudMix.vst3
xcopy /e /i /q /y "build\Loudmix_artefacts\Release\VST3\LoudMix.vst3" "dist\LoudMix.vst3" >nul || goto :err
echo.
echo Termine : dist\LoudMix.vst3
if /i "%~1"=="install" (
  xcopy /e /i /q /y "dist\LoudMix.vst3" "C:\Program Files\Common Files\VST3\LoudMix.vst3" >nul && echo Installe dans C:\Program Files\Common Files\VST3
)
echo Dans REAPER : Options ^> Preferences ^> Plug-ins ^> VST ^> Re-scan
exit /b 0
:err
echo ECHEC de la compilation.
exit /b 1
