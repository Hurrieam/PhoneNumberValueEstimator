@echo off
setlocal
pushd "%~dp0..\PhoneNumberValueEstimator" || exit /b 1
set "OUT=..\x64\Release\tests"
if not exist "%OUT%" mkdir "%OUT%"
rc /fo "%OUT%\Data.res" Data.rc || goto fail
cl /nologo /std:c++20 /utf-8 /EHsc /DUNICODE /Fo%OUT%\ /Fe%OUT%\check.exe ..\tests\check.cpp Estimator.cpp Location.cpp Online.cpp Cache.cpp "%OUT%\Data.res" || goto fail
"%OUT%\check.exe" || goto fail
popd
exit /b 0
:fail
popd
exit /b 1
