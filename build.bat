@echo off
setlocal

set SRC=TinyPaint.c
set OUT=TinyPaint.exe
set TEST_SRC=TinyPaintTests.c
set TEST_OUT=TinyPaintTests.exe

if /I "%1"=="test" goto run_tests

where gcc >nul 2>nul
if %errorlevel%==0 goto build_gcc

where cl >nul 2>nul
if %errorlevel%==0 goto build_msvc

echo No supported C compiler found.
echo Install MinGW-w64 GCC for the smallest easy build, or use the Visual Studio Build Tools.
exit /b 1

:build_gcc
echo Building with GCC...
gcc -Os -s -fno-ident -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -mwindows -nostdlib -Wl,--gc-sections -Wl,--subsystem,windows -Wl,-e,WinMainCRTStartup %SRC% -o %OUT% -lkernel32 -luser32 -lgdi32 -lcomdlg32
exit /b %errorlevel%

:build_msvc
echo Building with MSVC...
cl /nologo /Os /O1 /Oi /GS- /GR- /DNDEBUG %SRC% /link /SUBSYSTEM:WINDOWS /NODEFAULTLIB /ENTRY:WinMainCRTStartup kernel32.lib user32.lib gdi32.lib comdlg32.lib /OPT:REF /OPT:ICF /OUT:%OUT%
exit /b %errorlevel%

:run_tests
where gcc >nul 2>nul
if not %errorlevel%==0 (
	echo Unit tests currently require GCC in PATH.
	exit /b 1
)

echo Building unit tests with GCC...
gcc -O2 %TEST_SRC% -o %TEST_OUT% -lkernel32 -luser32 -lgdi32 -lcomdlg32
if not %errorlevel%==0 exit /b %errorlevel%

echo Running unit tests...
%TEST_OUT%
exit /b %errorlevel%