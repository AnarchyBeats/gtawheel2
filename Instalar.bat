@echo off
net session >nul 2>&1
if errorlevel 1 (
  echo Ejecuta este archivo como administrador ^(clic derecho - Ejecutar como administrador^).
  pause
  exit /b 1
)
set "DEST=%CommonProgramFiles%\VST3"
if exist "%~dp0PluginWheelFX.vst3"   xcopy /E /I /Y "%~dp0PluginWheelFX.vst3"   "%DEST%\PluginWheelFX.vst3"
if exist "%~dp0PluginWheelINST.vst3" xcopy /E /I /Y "%~dp0PluginWheelINST.vst3" "%DEST%\PluginWheelINST.vst3"
echo.
echo Listo. Abre FL Studio y haz un escaneo de plugins (Options - Manage plugins - Find installed plugins).
pause
