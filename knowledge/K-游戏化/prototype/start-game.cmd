@echo off
chcp 65001 >nul
cd /d "%~dp0"

echo.
echo   修理厂原型 · 接入 mvp 服务端
echo.

set "NODE="
where node >nul 2>nul && set "NODE=node"
if not defined NODE (
  for /d %%D in ("%LOCALAPPDATA%\Doubao\User Data\sandbox_runtime\bases\*") do (
    if exist "%%D\node\node.exe" set "NODE=%%D\node\node.exe"
  )
)
if not defined NODE (
  if exist "%ProgramFiles%\nodejs\node.exe" set "NODE=%ProgramFiles%\nodejs\node.exe"
)
if not defined NODE (
  echo   [x] 没找到 node.exe。装 Node 22.5+（内置 node:sqlite）。
  echo.
  pause
  exit /b 1
)

REM 先探 mvp 是否在 8787 上活着；不在就直接说清楚，不要让人对着空面板猜
"%NODE%" -e "const h=require('node:http');const r=h.get('http://127.0.0.1:8787/api/v1/health',x=>{process.exit(x.statusCode===200?0:1)});r.on('error',()=>process.exit(1));r.setTimeout(2000,()=>{r.destroy();process.exit(1)});"
if errorlevel 1 (
  echo   [!] mvp 服务没在 8787 上跑。
  echo       先启动它：E:\code\AICU-SS\bizflow-server\mvp\start.cmd
  echo       起来之后再双击本脚本。
  echo.
  pause
  exit /b 1
)
echo   mvp 健康检查：OK（8787）
echo.

REM 1.5 秒后开浏览器（网关同时就开始监听 8790）
start "" /b powershell -NoProfile -WindowStyle Hidden -Command "Start-Sleep -Milliseconds 1500; Start-Process 'http://127.0.0.1:8790/'"

"%NODE%" "%~dp0mvp-bridge.js"
echo.
echo   网关已停止。按任意键关闭窗口。
pause >nul