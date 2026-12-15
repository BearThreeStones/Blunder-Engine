@echo off
setlocal EnableExtensions
rem Cursor stdio bridge onto the windowed editor named pipe.
rem Cursor may ignore mcp.json cwd. Always start from this Debug tree.
set "DEBUG_DIR=%~dp0..\build\vs2026-debug\bin\Debug"
cd /d "%DEBUG_DIR%" || (
  echo blunder-editor-mcp: failed to cd to "%DEBUG_DIR%" 1>&2
  exit /b 1
)
set "PATH=%DEBUG_DIR%;C:\VulkanSDK\1.4.350.0\Bin;%PATH%"
if "%~1"=="" (
  "engine_editor.exe" --mcp-attach
) else (
  "engine_editor.exe" %*
)
