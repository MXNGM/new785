@echo off
rem bar = build and run 785.exe (builds only when sources changed). Usage: bar [game|launcher|editor] [args for 785.exe]
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0bar.ps1" %*
