@echo off
REM TONDEUR, Herve, copyleft (c) 2027
REM
REM Licensed under the Apache License, Version 2.0 (the "License");
REM you may not use this file except in compliance with the License.
REM You may obtain a copy of the License at
REM
REM     http://www.apache.org/licenses/LICENSE-2.0
REM
REM Unless required by applicable law or agreed to in writing, software
REM distributed under the License is distributed on an "AS IS" BASIS,
REM WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
REM See the License for the specific language governing permissions and
REM limitations under the License.
REM
REM Lance verifier-installation.ps1 avec ExecutionPolicy Bypass.
REM Usage : verifier-installation.bat [--install] [--yes] [--corpus] [--help]

setlocal
chcp 65001 >nul
where pwsh >nul 2>nul
if %errorlevel%==0 (
    pwsh -NoProfile -ExecutionPolicy Bypass -File "%~dp0verifier-installation.ps1" %*
) else (
    powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0verifier-installation.ps1" %*
)
exit /b %errorlevel%
