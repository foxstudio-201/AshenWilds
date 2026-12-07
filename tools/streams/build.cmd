@echo off
setlocal
if "%~4"=="" (
  echo Usage: build.cmd GRAALVM_HOME extracted-mod slf4j-api.jar scratch-directory
  exit /b 2
)
set "GRAAL=%~f1"
set "MOD=%~f2"
set "SLF=%~f3"
set "WORK=%~f4"
if not exist "%WORK%" mkdir "%WORK%"
pushd "%WORK%" || exit /b 1
"%GRAAL%\bin\jar.exe" --create --file streams-core.jar -C "%MOD%" dev/streamsreflowing/core -C "%MOD%" streamsreflowing/proprietary || exit /b 1
"%GRAAL%\bin\javac.exe" --add-modules org.graalvm.nativeimage -cp streams-core.jar -d . "%~dp0AshenStreams.java" || exit /b 1
call "%GRAAL%\bin\native-image.cmd" --shared -O1 -march=compatibility -J-Xmx5g --parallelism=4 --no-fallback -cp ".;streams-core.jar;%SLF%" -o ashenstreams || exit /b 1
if not exist "%~dp0..\..\assets\worldgen\streams\win64" mkdir "%~dp0..\..\assets\worldgen\streams\win64"
copy /y ashenstreams.dll "%~dp0..\..\assets\worldgen\streams\win64\ashenstreams.dll" >nul || exit /b 1
popd
