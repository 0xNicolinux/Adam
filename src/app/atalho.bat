@echo off
rem Cria um atalho do jogo na area de trabalho e no menu Iniciar deste usuario. Com --remover, tira.
rem O atalho aponta para esta pasta: se ela mudar de lugar, rode de novo.
set "PASTA=%~dp0"
set "PEDIDO=%~1"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$jogo = Get-ChildItem -LiteralPath $env:PASTA -Filter *.exe | Select-Object -First 1; $ws = New-Object -ComObject WScript.Shell; foreach ($onde in 'Desktop', 'Programs') { $lnk = Join-Path ([Environment]::GetFolderPath($onde)) ($jogo.BaseName + '.lnk'); if ($env:PEDIDO -eq '--remover') { Remove-Item -LiteralPath $lnk -ErrorAction SilentlyContinue } else { $a = $ws.CreateShortcut($lnk); $a.TargetPath = $jogo.FullName; $a.WorkingDirectory = $jogo.DirectoryName; $a.Save() } }"
if errorlevel 1 pause
