@echo off
call "D:\DevelopTools\Vistual Stdudio 2017\VC\Auxiliary\Build\vcvarsall.bat" x64
cd /d d:\Cesium\CesiumProject
D:\Qt\Qt5.12.9\5.12.9\msvc2017_64\bin\qmake.exe CesiumProject.pro
nmake
