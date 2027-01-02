@echo off
setlocal
cd /d "%~dp0"
rem Folders named Dropa-xxx build Dropa-xxx.exe, so two working copies do not close each other
set "APP=Dropa"
for %%i in ("%~dp0.") do set "FOLDER=%%~nxi"
if /i "%FOLDER:~0,6%"=="Dropa-" set "APP=%FOLDER%"
rem %1 inside "call :build" is the label's own argument, so keep the script argument here
set "MODE=%~1"
echo Building Dropa... (first time takes a few minutes)
call :build > build.log 2>&1
set "RESULT=%ERRORLEVEL%"
type build.log
if not "%RESULT%"=="0" (
  echo.
  echo BUILD FAILED. Details are in build.log
  if "%~1"=="" pause
  exit /b 1
)
rem Only the main copy opens after a build, so a window from another copy never pops up
if not "%~1"=="ci" if not "%~1"=="release" if "%APP%"=="Dropa" start "" "bin\%APP%.exe"
exit /b 0

:build
call :progress 0 "Finding build tools"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (echo ERROR: vswhere.exe not found & exit /b 1)
set "VSDIR="
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (echo ERROR: C++ build tools not found & exit /b 1)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1

call :progress 10 "Checking libraries"
set "WV=third_party\webview2"
set "MZ=third_party\miniz"
set "JS=third_party\json"
if not exist "%WV%\build\native\include\WebView2.h" call :fetch_zip https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/1.0.4443.33 "%WV%" a570cb0767db31c525040c4f889aa32cedbd71ff92d5fc2e0e98b85f9530d44b || exit /b 1
if not exist "%MZ%\miniz.c" call :fetch_zip https://github.com/richgel999/miniz/releases/download/3.0.2/miniz-3.0.2.zip "%MZ%" ada38db0b703a56d3dd6d57bf84a9c5d664921d870d8fea4db153979fb5332c5 || exit /b 1
if not exist "%JS%\nlohmann\json.hpp" (
  if not exist "%JS%\nlohmann" mkdir "%JS%\nlohmann"
  curl -L --fail -o "%JS%\nlohmann\json.hpp" https://github.com/nlohmann/json/releases/download/v3.11.3/json.hpp || exit /b 1
  call :verify "%JS%\nlohmann\json.hpp" 9bea4c8066ef4a1c206b2be5a36302f8926f7fdc6087af5d20b417d0cf103ea6 || exit /b 1
)

rem Ogg Vorbis for audio export (BSD-3-Clause)
set "OGG=third_party\ogg"
set "VORBIS=third_party\vorbis"
if not exist "%OGG%\src\framing.c" (
  if not exist "%OGG%" mkdir "%OGG%"
  curl -L --fail -o third_party\ogg.zip https://github.com/xiph/ogg/releases/download/v1.3.5/libogg-1.3.5.zip || exit /b 1
  call :verify third_party\ogg.zip fd4e5ba7e93b84b3ec41cdf01494cc586ef6e912b313dbab25512dd02665dfaf || exit /b 1
  tar -xf third_party\ogg.zip -C "%OGG%" --strip-components=1 || exit /b 1
  del third_party\ogg.zip
)
if not exist "%VORBIS%\lib\vorbisenc.c" (
  if not exist "%VORBIS%" mkdir "%VORBIS%"
  curl -L --fail -o third_party\vorbis.zip https://github.com/xiph/vorbis/releases/download/v1.3.7/libvorbis-1.3.7.zip || exit /b 1
  call :verify third_party\vorbis.zip 57c8bc92d2741934b8dc939af49c2639edc44b8879cba2ec14ad3189e2814582 || exit /b 1
  tar -xf third_party\vorbis.zip -C "%VORBIS%" --strip-components=1 || exit /b 1
  del third_party\vorbis.zip
)

rem VST3 interfaces (MIT)
set "VST=third_party\vst3\pluginterfaces"
if not exist "%VST%\base\funknown.h" (
  if not exist "%VST%" mkdir "%VST%"
  curl -L --fail -o third_party\vst3.zip https://github.com/steinbergmedia/vst3_pluginterfaces/archive/refs/tags/v3.8.1_build_84.zip && call :verify third_party\vst3.zip 1822ab6940b9b3be9a95b58b758710c7ac564c74ec0ec820fd8140639413fe8b && tar -xf third_party\vst3.zip -C "%VST%" --strip-components=1 || echo ERROR: VST3 interfaces were not downloaded
  if exist third_party\vst3.zip del third_party\vst3.zip
)
if not exist "%VST%\base\funknown.h" (echo ERROR: VST3 interfaces are missing & exit /b 1)

rem ASIO SDK (GPL-3.0), pinned to one commit
set "ASIO=third_party\asio"
if not exist "%ASIO%\common\iasiodrv.h" (
  if not exist "%ASIO%" mkdir "%ASIO%"
  curl -L --fail -o third_party\asio.zip https://github.com/audiosdk/asio/archive/496a0765b8bb9c26f764f22f9a9712a937177db2.zip || exit /b 1
  call :verify third_party\asio.zip 56357934cba7dc81836841fdeaeb5d4565fe1d6adc7f5f03ceb369c492d95d2e || exit /b 1
  tar -xf third_party\asio.zip -C "%ASIO%" --strip-components=1 || exit /b 1
  del third_party\asio.zip
)

if not exist bin mkdir bin
if not exist obj mkdir obj
rem Only a release build has a version, so a local build is never overwritten by the updater
set "RELEASE="
if "%MODE%"=="release" set "RELEASE=%DROPA_VERSION%"
>obj\version.h echo #define DROPA_RELEASE_VERSION "%RELEASE%"
set "CFLAGS=/nologo /c /utf-8 /O2 /MT /DUNICODE /D_UNICODE /I"%WV%\build\native\include" /I"%MZ%" /I"%JS%" /I"third_party\vst3" /I"third_party\ogg\include" /I"third_party\vorbis\include" /I"obj" /Fo"obj\\""
set "CPPFLAGS=%CFLAGS% /std:c++17 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS"
set "CORE=obj\Player.obj obj\PlayerWait.obj obj\TrackRenderer.obj obj\Lookahead.obj obj\DiskCache.obj obj\Schedule.obj obj\Strum.obj obj\GuitarPlay.obj obj\GuitarString.obj obj\Metronome.obj obj\TempoFinder.obj obj\ChordFinder.obj obj\Project.obj obj\Drums.obj obj\PadShape.obj obj\PadCommands.obj obj\PluginCatalog.obj obj\ProjectArchive.obj obj\ProjectStore.obj obj\FolderBrowser.obj obj\FileOps.obj obj\MainViewModel.obj obj\Commands.obj obj\TrackCommands.obj obj\AutomationCommands.obj obj\ProjectAutomation.obj obj\Publish.obj obj\Playback.obj obj\Recording.obj obj\Recorder.obj obj\WavReader.obj obj\CakewalkReader.obj obj\CakewalkImport.obj obj\ImportCommands.obj obj\MidiFile.obj obj\MidiCommands.obj obj\Pitch.obj obj\UpdateCommands.obj obj\PluginCommands.obj obj\Release.obj obj\Install.obj obj\Exporter.obj obj\PlayerEffects.obj obj\ProjectEffects.obj obj\EffectCommands.obj obj\EffectPlugins.obj obj\WavWriter.obj obj\ExportCommands.obj obj\miniz.obj"

call :progress 20 "Compiling miniz"
cl %CFLAGS% /W0 "%MZ%\miniz.c" || exit /b 1
call :progress 22 "Compiling ogg vorbis"
if not exist obj\vorbis mkdir obj\vorbis
for %%f in (bitwise framing) do cl %CFLAGS% /W0 /Fo"obj\vorbis\\" "%OGG%\src\%%f.c" || exit /b 1
for %%f in (analysis bitrate block codebook envelope floor0 floor1 info lookup lpc lsp mapping0 mdct psy registry res0 sharedbook smallft synthesis vorbisenc window) do cl %CFLAGS% /W0 /I"%VORBIS%\lib" /Fo"obj\vorbis\\" "%VORBIS%\lib\%%f.c" || exit /b 1
call :compile 25 src\core\Metronome.cpp || exit /b 1
call :compile 26 src\core\Player.cpp || exit /b 1
call :compile 26 src\core\PlayerWait.cpp || exit /b 1
call :compile 26 src\core\Recorder.cpp || exit /b 1
call :compile 26 src\core\TempoFinder.cpp || exit /b 1
call :compile 26 src\core\ChordFinder.cpp || exit /b 1
call :compile 26 src\core\WavReader.cpp || exit /b 1
call :compile 26 src\core\CakewalkReader.cpp || exit /b 1
call :compile 26 src\core\CakewalkImport.cpp || exit /b 1
call :compile 26 src\viewmodel\ImportCommands.cpp || exit /b 1
call :compile 26 src\core\MidiFile.cpp || exit /b 1
call :compile 26 src\viewmodel\MidiCommands.cpp || exit /b 1
call :compile 26 src\core\Pitch.cpp || exit /b 1
call :compile 27 src\core\Lookahead.cpp || exit /b 1
call :compile 27 src\core\DiskCache.cpp || exit /b 1
call :compile 27 src\core\TrackRenderer.cpp || exit /b 1
call :compile 28 src\core\Schedule.cpp || exit /b 1
call :compile 28 src\core\Strum.cpp || exit /b 1
call :compile 29 src\core\GuitarString.cpp || exit /b 1
call :compile 29 src\core\GuitarPlay.cpp || exit /b 1
call :compile 30 src\core\Project.cpp || exit /b 1
call :compile 32 src\core\Drums.cpp || exit /b 1
call :compile 32 src\core\PadShape.cpp || exit /b 1
call :compile 33 src\core\PluginCatalog.cpp || exit /b 1
call :compile 35 src\core\ProjectArchive.cpp || exit /b 1
call :compile 40 src\core\ProjectStore.cpp || exit /b 1
call :compile 50 src\core\FolderBrowser.cpp || exit /b 1
call :compile 52 src\core\FileOps.cpp || exit /b 1
call :compile 55 src\viewmodel\MainViewModel.cpp || exit /b 1
call :compile 55 src\viewmodel\Commands.cpp || exit /b 1
call :compile 55 src\viewmodel\PadCommands.cpp || exit /b 1
call :compile 55 src\viewmodel\TrackCommands.cpp || exit /b 1
call :compile 55 src\viewmodel\AutomationCommands.cpp || exit /b 1
call :compile 55 src\core\ProjectAutomation.cpp || exit /b 1
call :compile 55 src\viewmodel\Publish.cpp || exit /b 1
call :compile 55 src\viewmodel\Playback.cpp || exit /b 1
call :compile 55 src\viewmodel\Recording.cpp || exit /b 1
call :compile 55 src\viewmodel\ExportCommands.cpp || exit /b 1
call :compile 55 src\core\Exporter.cpp || exit /b 1
call :compile 55 src\core\PlayerEffects.cpp || exit /b 1
call :compile 55 src\core\ProjectEffects.cpp || exit /b 1
call :compile 55 src\viewmodel\EffectCommands.cpp || exit /b 1
call :compile 55 src\core\WavWriter.cpp || exit /b 1
call :compile 55 src\codec\OggWriter.cpp || exit /b 1
call :compile 56 src\viewmodel\UpdateCommands.cpp || exit /b 1
call :compile 56 src\viewmodel\PluginCommands.cpp || exit /b 1
call :compile 56 src\viewmodel\EffectPlugins.cpp || exit /b 1
call :compile 57 src\core\Release.cpp || exit /b 1
call :compile 58 src\core\Install.cpp || exit /b 1
call :compile 60 tests\viewmodel_test.cpp || exit /b 1
call :compile 61 src\plugin\Vst3Instrument.cpp || exit /b 1
call :compile 62 src\plugin\Vst3Iids.cpp || exit /b 1
call :compile 63 "%VST%\base\funknown.cpp" || exit /b 1
call :compile 64 "%VST%\base\coreiids.cpp" || exit /b 1
set "VSTOBJ=obj\Vst3Instrument.obj obj\Vst3Iids.obj obj\funknown.obj obj\coreiids.obj"
call :compile 65 tests\vst3_test.cpp || exit /b 1
call :compile 66 tests\fake_vst3.cpp || exit /b 1
call :progress 68 "Building the test synth"
link /nologo /DLL /OUT:"obj\FakeSynth.vst3" obj\fake_vst3.obj obj\funknown.obj obj\coreiids.obj obj\Vst3Iids.obj ole32.lib || exit /b 1

call :progress 70 "Running tests"
link /nologo /OUT:"bin\viewmodel_test.exe" obj\viewmodel_test.obj %CORE% || exit /b 1
bin\viewmodel_test.exe || exit /b 1

call :compile 75 src\main.cpp || exit /b 1
call :compile 80 src\platform\Places.cpp || exit /b 1
call :compile 80 src\platform\PluginHost.cpp || exit /b 1
call :compile 80 src\platform\ReaderProcess.cpp || exit /b 1
call :compile 80 src\platform\PluginEditor.cpp || exit /b 1
link /nologo /OUT:"bin\vst3_test.exe" obj\vst3_test.obj %VSTOBJ% obj\PluginHost.obj obj\ReaderProcess.obj obj\PluginEditor.obj %CORE% user32.lib gdi32.lib ole32.lib shell32.lib dwmapi.lib || exit /b 1
bin\vst3_test.exe obj\FakeSynth.vst3 || exit /b 1
del bin\vst3_test.exe
rem Built-in effects, each one a VST3 that also works in other DAWs
call :progress 80 "Building effects"
if not exist obj\fx mkdir obj\fx
if not exist bin\effects-preview mkdir bin\effects-preview
set "FXLIBS=user32.lib gdi32.lib ole32.lib d2d1.lib dwrite.lib windowscodecs.lib"
for %%f in (Effect Factory Iids Canvas Editor) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" src\effects\common\%%f.cpp || exit /b 1
if not exist bin\effects\DropaGain.vst3\Contents\x86_64-win mkdir bin\effects\DropaGain.vst3\Contents\x86_64-win
for %%f in (gain\GainDsp gain\GainPanel gain\GainPlugin) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" src\effects\%%f.cpp || exit /b 1
for %%f in (gain_test gain_view_test) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" tests\%%f.cpp || exit /b 1
set "FXCORE=obj\fx\Effect.obj obj\fx\Iids.obj obj\fx\GainDsp.obj obj\funknown.obj obj\coreiids.obj"
link /nologo /OUT:"obj\fx\gain_test.exe" obj\fx\gain_test.obj %FXCORE% ole32.lib || exit /b 1
obj\fx\gain_test.exe || exit /b 1
link /nologo /DLL /IMPLIB:"obj\fx\DropaGain.lib" /OUT:"bin\effects\DropaGain.vst3\Contents\x86_64-win\DropaGain.vst3" obj\fx\Factory.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\GainPanel.obj obj\fx\GainPlugin.obj %FXCORE% %FXLIBS% || exit /b 1
link /nologo /OUT:"obj\fx\gain_view_test.exe" obj\fx\gain_view_test.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\GainPanel.obj %FXCORE% %FXLIBS% || exit /b 1
obj\fx\gain_view_test.exe bin\effects\DropaGain.vst3\Contents\x86_64-win\DropaGain.vst3 bin\effects-preview || exit /b 1
if not exist bin\effects\DropaLimiter.vst3\Contents\x86_64-win mkdir bin\effects\DropaLimiter.vst3\Contents\x86_64-win
for %%f in (limiter\LimiterDsp limiter\LimiterPanel limiter\LimiterPlugin) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" src\effects\%%f.cpp || exit /b 1
cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" tests\limiter_test.cpp || exit /b 1
cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" tests\effect_test.cpp || exit /b 1
set "FXCORE=obj\fx\Effect.obj obj\fx\Iids.obj obj\fx\LimiterDsp.obj obj\funknown.obj obj\coreiids.obj"
link /nologo /OUT:"obj\fx\limiter_test.exe" obj\fx\limiter_test.obj obj\fx\Factory.obj %FXCORE% ole32.lib || exit /b 1
obj\fx\limiter_test.exe || exit /b 1
link /nologo /DLL /IMPLIB:"obj\fx\DropaLimiter.lib" /OUT:"bin\effects\DropaLimiter.vst3\Contents\x86_64-win\DropaLimiter.vst3" obj\fx\Factory.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\LimiterPanel.obj obj\fx\LimiterPlugin.obj %FXCORE% %FXLIBS% || exit /b 1
link /nologo /OUT:"obj\fx\effect_test.exe" obj\fx\effect_test.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\LimiterPanel.obj %FXCORE% %FXLIBS% || exit /b 1
obj\fx\effect_test.exe bin\effects\DropaLimiter.vst3\Contents\x86_64-win\DropaLimiter.vst3 bin\effects-preview || exit /b 1
if not exist bin\effects\DropaEq.vst3\Contents\x86_64-win mkdir bin\effects\DropaEq.vst3\Contents\x86_64-win
for %%f in (eq\EqDsp eq\EqPanel eq\EqPlugin) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" src\effects\%%f.cpp || exit /b 1
for %%f in (eq_test eq_view_test) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" tests\%%f.cpp || exit /b 1
set "FXCORE=obj\fx\Effect.obj obj\fx\Iids.obj obj\fx\EqDsp.obj obj\funknown.obj obj\coreiids.obj"
link /nologo /OUT:"obj\fx\eq_test.exe" obj\fx\eq_test.obj %FXCORE% ole32.lib || exit /b 1
obj\fx\eq_test.exe || exit /b 1
link /nologo /DLL /IMPLIB:"obj\fx\DropaEq.lib" /OUT:"bin\effects\DropaEq.vst3\Contents\x86_64-win\DropaEq.vst3" obj\fx\Factory.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\EqPanel.obj obj\fx\EqPlugin.obj %FXCORE% %FXLIBS% || exit /b 1
link /nologo /OUT:"obj\fx\eq_view_test.exe" obj\fx\eq_view_test.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\EqPanel.obj %FXCORE% %FXLIBS% || exit /b 1
obj\fx\eq_view_test.exe bin\effects\DropaEq.vst3\Contents\x86_64-win\DropaEq.vst3 bin\effects-preview || exit /b 1
if not exist bin\effects\DropaSub.vst3\Contents\x86_64-win mkdir bin\effects\DropaSub.vst3\Contents\x86_64-win
for %%f in (sub\SubDsp sub\SubPanel sub\SubPlugin) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" src\effects\%%f.cpp || exit /b 1
for %%f in (sub_test sub_view_test) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" tests\%%f.cpp || exit /b 1
set "FXCORE=obj\fx\Effect.obj obj\fx\Iids.obj obj\fx\SubDsp.obj obj\funknown.obj obj\coreiids.obj"
link /nologo /OUT:"obj\fx\sub_test.exe" obj\fx\sub_test.obj %FXCORE% ole32.lib || exit /b 1
obj\fx\sub_test.exe || exit /b 1
link /nologo /DLL /IMPLIB:"obj\fx\DropaSub.lib" /OUT:"bin\effects\DropaSub.vst3\Contents\x86_64-win\DropaSub.vst3" obj\fx\Factory.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\SubPanel.obj obj\fx\SubPlugin.obj %FXCORE% %FXLIBS% || exit /b 1
link /nologo /OUT:"obj\fx\sub_view_test.exe" obj\fx\sub_view_test.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\SubPanel.obj %FXCORE% %FXLIBS% || exit /b 1
obj\fx\sub_view_test.exe bin\effects\DropaSub.vst3\Contents\x86_64-win\DropaSub.vst3 bin\effects-preview || exit /b 1
for %%f in (common\Hardware blend\Rack blend\RackArt) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" src\effects\%%f.cpp || exit /b 1
if not exist bin\effects\Dropa76Comp.vst3\Contents\x86_64-win mkdir bin\effects\Dropa76Comp.vst3\Contents\x86_64-win
for %%f in (comp76\Comp76Art comp76\Comp76Dsp comp76\Comp76Panel comp76\Comp76Plugin) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" src\effects\%%f.cpp || exit /b 1
for %%f in (comp76_test comp76_view_test) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" tests\%%f.cpp || exit /b 1
set "FXCORE=obj\fx\Effect.obj obj\fx\Iids.obj obj\fx\Comp76Dsp.obj obj\funknown.obj obj\coreiids.obj"
link /nologo /OUT:"obj\fx\comp76_test.exe" obj\fx\comp76_test.obj %FXCORE% ole32.lib || exit /b 1
obj\fx\comp76_test.exe || exit /b 1
link /nologo /DLL /IMPLIB:"obj\fx\Dropa76Comp.lib" /OUT:"bin\effects\Dropa76Comp.vst3\Contents\x86_64-win\Dropa76Comp.vst3" obj\fx\Factory.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\Comp76Panel.obj obj\fx\Comp76Art.obj obj\fx\Rack.obj obj\fx\RackArt.obj obj\fx\Hardware.obj obj\fx\Comp76Plugin.obj %FXCORE% %FXLIBS% || exit /b 1
link /nologo /OUT:"obj\fx\comp76_view_test.exe" obj\fx\comp76_view_test.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\Comp76Panel.obj obj\fx\Comp76Art.obj obj\fx\Rack.obj obj\fx\RackArt.obj obj\fx\Hardware.obj %FXCORE% %FXLIBS% || exit /b 1
obj\fx\comp76_view_test.exe bin\effects\Dropa76Comp.vst3\Contents\x86_64-win\Dropa76Comp.vst3 bin\effects-preview || exit /b 1
if not exist bin\effects\DropaBlend.vst3\Contents\x86_64-win mkdir bin\effects\DropaBlend.vst3\Contents\x86_64-win
for %%f in (blend\BlendDsp blend\BlendPanel blend\BlendPlugin) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" src\effects\%%f.cpp || exit /b 1
for %%f in (blend_test blend_view_test) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" tests\%%f.cpp || exit /b 1
set "FXCORE=obj\fx\Effect.obj obj\fx\Iids.obj obj\fx\BlendDsp.obj obj\funknown.obj obj\coreiids.obj"
link /nologo /OUT:"obj\fx\blend_test.exe" obj\fx\blend_test.obj %FXCORE% ole32.lib || exit /b 1
obj\fx\blend_test.exe || exit /b 1
link /nologo /DLL /IMPLIB:"obj\fx\DropaBlend.lib" /OUT:"bin\effects\DropaBlend.vst3\Contents\x86_64-win\DropaBlend.vst3" obj\fx\Factory.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\BlendPanel.obj obj\fx\Rack.obj obj\fx\RackArt.obj obj\fx\Hardware.obj obj\fx\BlendPlugin.obj %FXCORE% %FXLIBS% || exit /b 1
link /nologo /OUT:"obj\fx\blend_view_test.exe" obj\fx\blend_view_test.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\BlendPanel.obj obj\fx\Rack.obj obj\fx\RackArt.obj obj\fx\Hardware.obj %FXCORE% %FXLIBS% || exit /b 1
obj\fx\blend_view_test.exe bin\effects\DropaBlend.vst3\Contents\x86_64-win\DropaBlend.vst3 bin\effects-preview || exit /b 1
if not exist bin\effects\DropaOneknobComp.vst3\Contents\x86_64-win mkdir bin\effects\DropaOneknobComp.vst3\Contents\x86_64-win
for %%f in (oneknob\OneknobDsp oneknob\OneknobPanel oneknob\OneknobPlugin) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" src\effects\%%f.cpp || exit /b 1
for %%f in (oneknob_test oneknob_view_test) do cl %CPPFLAGS% /DNOMINMAX /Fo"obj\fx\\" tests\%%f.cpp || exit /b 1
set "FXCORE=obj\fx\Effect.obj obj\fx\Iids.obj obj\fx\OneknobDsp.obj obj\funknown.obj obj\coreiids.obj"
link /nologo /OUT:"obj\fx\oneknob_test.exe" obj\fx\oneknob_test.obj %FXCORE% ole32.lib || exit /b 1
obj\fx\oneknob_test.exe || exit /b 1
link /nologo /DLL /IMPLIB:"obj\fx\DropaOneknobComp.lib" /OUT:"bin\effects\DropaOneknobComp.vst3\Contents\x86_64-win\DropaOneknobComp.vst3" obj\fx\Factory.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\OneknobPanel.obj obj\fx\OneknobPlugin.obj %FXCORE% %FXLIBS% || exit /b 1
link /nologo /OUT:"obj\fx\oneknob_view_test.exe" obj\fx\oneknob_view_test.obj obj\fx\Canvas.obj obj\fx\Editor.obj obj\fx\OneknobPanel.obj %FXCORE% %FXLIBS% || exit /b 1
obj\fx\oneknob_view_test.exe bin\effects\DropaOneknobComp.vst3\Contents\x86_64-win\DropaOneknobComp.vst3 bin\effects-preview || exit /b 1
call :compile 81 src\platform\Trash.cpp || exit /b 1
call :compile 82 src\platform\Http.cpp || exit /b 1
call :compile 83 src\platform\Updater.cpp || exit /b 1
call :compile 84 src\view\WebViewRuntime.cpp || exit /b 1
call :compile 85 src\view\WebViewHost.cpp || exit /b 1
call :compile 90 src\view\WindowFrame.cpp || exit /b 1
call :compile 91 src\view\PanelWindow.cpp || exit /b 1
call :compile 92 src\platform\AudioEngine.cpp || exit /b 1
call :compile 92 src\platform\WasapiOutput.cpp || exit /b 1
call :compile 92 src\platform\WasapiInput.cpp || exit /b 1
call :progress 92 "Compiling AsioOutput"
cl %CPPFLAGS% /I"%ASIO%\common" src\platform\AsioOutput.cpp || exit /b 1

call :progress 93 "Linking"
rc /nologo /fo obj\app.res src\app.rc || exit /b 1
link /nologo /OUT:"bin\%APP%.exe" /SUBSYSTEM:WINDOWS obj\main.obj obj\Places.obj obj\Trash.obj obj\Http.obj obj\Updater.obj obj\WebViewRuntime.obj obj\WebViewHost.obj obj\WindowFrame.obj obj\PanelWindow.obj obj\AudioEngine.obj obj\WasapiOutput.obj obj\WasapiInput.obj obj\AsioOutput.obj obj\PluginHost.obj obj\ReaderProcess.obj obj\PluginEditor.obj obj\OggWriter.obj obj\vorbis\*.obj %VSTOBJ% obj\app.res %CORE% user32.lib gdi32.lib ole32.lib oleaut32.lib shell32.lib advapi32.lib shlwapi.lib version.lib dwmapi.lib avrt.lib winhttp.lib bcrypt.lib || exit /b 1
call :progress 97 "Copying UI"
xcopy /e /i /y /q ui bin\ui || exit /b 1
rem License texts go with the program (the screen also reads the GPL from ui)
copy /y LICENSE bin\ui\gpl.txt >nul || exit /b 1
rem What this build already has, so the update pane lists only newer lines
copy /y NOTES.md bin\ui\notes.md >nul || exit /b 1
copy /y LICENSE bin\LICENSE.txt >nul || exit /b 1
copy /y LICENSE-EXCEPTION bin\LICENSE-EXCEPTION.txt >nul || exit /b 1
copy /y ui\licenses.txt bin\THIRD-PARTY-LICENSES.txt >nul || exit /b 1
call :progress 100 "Done"
echo BUILD OK
exit /b 0

:compile
call :progress %1 "Compiling %~nx2"
cl %CPPFLAGS% %2
exit /b %ERRORLEVEL%

:fetch_zip
echo Downloading %1
if not exist %2 mkdir %2
curl -L --fail -o third_party\download.zip %1 || exit /b 1
call :verify third_party\download.zip %3 || exit /b 1
tar -xf third_party\download.zip -C %2 || exit /b 1
del third_party\download.zip
exit /b 0

:verify
rem stop if a downloaded file is not the one we expect (delete it so the next build downloads again)
certutil -hashfile %1 SHA256 | findstr /i /x %2 >nul && exit /b 0
echo ERROR: checksum mismatch %1
del %1
exit /b 1

:progress
rem show progress on screen and in build.log
if not defined CI >con echo [%~1%%] %~2
echo [%~1%%] %~2
exit /b 0
