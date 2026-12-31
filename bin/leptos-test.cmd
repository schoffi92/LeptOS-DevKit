@echo off
rem leptos-test.cmd - leptos-test for cmd and PowerShell (docs/testing.md)
setlocal
set "PY=python"
where /q py && set "PY=py -3"
%PY% "%~dp0leptos-test" %*
exit /b %ERRORLEVEL%
