@echo off
rem Double click this file to see the models of assets/models
python "%~dp0view-models.py" %*
if errorlevel 1 pause
