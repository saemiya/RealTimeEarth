@echo off
chcp 65001 >nul 2>&1
setlocal

set "MSVC_BASE=D:\Software\VS2022BuildTools"
set "MSVC_VER=14.16.27023"

set "INCLUDE=%MSVC_BASE%\VC\Tools\MSVC\%MSVC_VER%\include"
set "INCLUDE=%INCLUDE%;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\ucrt"
set "INCLUDE=%INCLUDE%;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\um"
set "INCLUDE=%INCLUDE%;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\shared"
set "INCLUDE=%INCLUDE%;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\winrt"
set "INCLUDE=%INCLUDE%;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\cppwinrt"

set "LIB=%MSVC_BASE%\VC\Tools\MSVC\%MSVC_VER%\lib\x64"
set "LIB=%LIB%;C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0\ucrt\x64"
set "LIB=%LIB%;C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0\um\x64"

set "PATH=%MSVC_BASE%\VC\Tools\MSVC\%MSVC_VER%\bin\Hostx64\x64;%PATH%"
set "PATH=C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64;%PATH%"

echo ============================================================
echo  MSVC 2017 x64 Environment Ready
echo ============================================================
echo INCLUDE=%INCLUDE%
echo.
echo LIB=%LIB%
echo ============================================================
echo.
echo Launching Qt Creator...
start "" "D:\Software\Qt\Qt5.12.9\Tools\QtCreator\bin\qtcreator.exe"

endlocal
