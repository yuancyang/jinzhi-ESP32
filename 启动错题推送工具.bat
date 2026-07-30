@echo off
cd /d "%~dp0"
python scripts\mistake_ble_gui.py
if errorlevel 1 pause
