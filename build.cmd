@echo off
rem build.cmd [issue]   builds the Win32 version (32 bit) of all programs, or of one issue, e.g. "build 29a-2"
rem Needs Visual Studio or its Build Tools (C++ desktop workload).  Result: build\<issue>\*.exe
setlocal
cd /d "%~dp0"
set WANT=%~1
if /i "%VSCMD_ARG_TGT_ARCH%"=="x86" goto have_cl
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" echo Visual Studio Build Tools not found & exit /b 1
set "VS="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo C++ compiler not found & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul 2>nul || exit /b 1
:have_cl
set FAILED=0
set CF=/nologo /c /O2 /MT /W3 /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_WARNINGS /Icommon
set LF=/nologo /SUBSYSTEM:WINDOWS
set DOS=build\obj\win32\dos_win32.obj build\obj\win32\dos_pc.obj build\obj\win32\port_files.obj
set DOSLIB=user32.lib gdi32.lib winmm.lib

set OUT=build\obj\win32
if not exist %OUT% mkdir %OUT%
for %%f in (dos_win32 port_files console_win32 xaudio_win32 tinyptc_win32) do (
    cl %CF% /Fo%OUT%\%%f.obj win32\%%f.c || exit /b 1
)
cl %CF% /DXAUDIO_SDK_32 /Fo%OUT%\xaudio32_win32.obj win32\xaudio_win32.c || exit /b 1
for %%f in (dos_pc tp_rtl midas_port minifmod_port xm_player) do (
    cl %CF% /Fo%OUT%\%%f.obj common\%%f.c || exit /b 1
)
cl %CF% /Fo%OUT%\blowfish.obj common\blowfish.c || exit /b 1
cl %CF% /Fo%OUT%\xaplayer.obj common\xaplayer.c || exit /b 1
cl %CF% /DXAUDIO_SDK_32 /Fo%OUT%\xaplayer32.obj common\xaplayer.c || exit /b 1
set W=%OUT%

rem ---- issue 1
call :issue 29a-1 || goto i2
call :gui "29A#1"  "29a-1\loader.c" "%W%\port_files.obj user32.lib"
call :dos intro    "29a-1\intro.c" "%W%\midas_port.obj %W%\xm_player.obj"
call :dos viewer   "29a-1\viewer.c 29a-1\data\jackpot.c" "%W%\tp_rtl.obj"
call :dos saver    "29a-1\data\plasma.c" ""
:i2
call :issue 29a-2 || goto i3
call :gui "29A#2"  "29a-2\loader.c" "%W%\port_files.obj user32.lib"
call :dos intro    "29a-2\intro\*.c" "%W%\midas_port.obj %W%\xm_player.obj windowscodecs.lib ole32.lib uuid.lib"
call :dos viewer   "29a-2\viewer.c" "%W%\tp_rtl.obj"
call :dos saver    "29a-2\data\cosmos.c" ""
call :dos gate_game "29a-2\data\gate_game.c" ""
for %%p in (dementia ssr elvira sucksexee anti_eta redcode) do call :dos payload_%%p "29a-2\payloads\%%p.c" ""
:i3
call :issue 29a-3 || goto i4
call :gui "29A#3"  "29a-3\loader.c" "%W%\port_files.obj user32.lib"
call :dos intro    "29a-3\intro.c" ""
call :dos viewer   "29a-3\viewer.c 29a-3\cipher.c 29a-3\fileview.c 29a-3\menu.c 29a-3\mouse.c 29a-3\rtl.c 29a-3\ui.c 29a-3\video.c" ""
:i4
set RD=%W%\port_files.obj user32.lib gdi32.lib shell32.lib comctl32.lib winmm.lib advapi32.lib
call :issue 29a-4 || goto i5
call :res 29a-4\reader.rc
call :gui 29A-4    "29a-4\reader.c" "%W%\console_win32.obj %W%\xaudio32_win32.obj %OBJ%\reader.res %RD%"
call :dos intro1   "29a-4\intro1.c" ""
call :dos intro2   "29a-4\intro2.c" ""
:i5
call :issue 29a-5 || goto i6
call :res 29a-5\reader.rc
set XF=/DXAUDIO_SDK_32
call :gui 29A-5    "29a-5\reader.c" "%W%\xaplayer32.obj %W%\blowfish.obj %W%\xaudio32_win32.obj %OBJ%\reader.res %RD%"
set XF=
call :gui 29AIntro "29a-5\intro\*.c" "/ENTRY:mainCRTStartup %W%\tinyptc_win32.obj %W%\minifmod_port.obj %W%\xm_player.obj %DOSLIB%"
:i6
call :issue 29a-6 || goto i7
call :res 29a-6\reader.rc
call :gui 29A-6    "29a-6\reader.c" "%W%\xaplayer.obj %W%\blowfish.obj %W%\xaudio_win32.obj %OBJ%\reader.res %RD%"
call :dll secret   "29a-6\secret\secret.c" 29a-6\secret\secret.def
:i7
call :issue 29a-7 || goto i7f
call :res 29a-7\intro\intro.rc
call :gui intro    "29a-7\intro\*.c" "%W%\minifmod_port.obj %W%\xm_player.obj %OBJ%\intro.res d3d9.lib %DOSLIB%"
:i7f
call :issue 29a-7fe || goto i8
call :res 29a-7fe\reader.rc
call :gui 29A-7    "29a-7fe\reader.c" "%W%\xaplayer.obj %W%\blowfish.obj %W%\xaudio_win32.obj %OBJ%\reader.res %RD%"
call :dll secret   "29a-6\secret\secret.c" 29a-6\secret\secret.def
:i8
call :issue 29a-8 || goto done
call :res 29a-8\reader.rc
call :gui 29a-8    "29a-8\reader.c" "%W%\xaplayer.obj %W%\xaudio_win32.obj %OBJ%\reader.res %RD%"

:done
if %FAILED%==0 (echo Build complete.) else echo %FAILED% program^(s^) FAILED.
exit /b %FAILED%

:issue
if not "%WANT%"=="" if /i not "%WANT%"=="%1" exit /b 1
echo ==== %1
set OUT=build\%1
set OBJ=build\obj\%1
if not exist %OUT% mkdir %OUT%
if not exist %OBJ% mkdir %OBJ%
exit /b 0

:res
rc /nologo /fo "%OBJ%\%~n1.res" "%1" || set /a FAILED+=1
exit /b 0

rem :dos name sources objects    a DOS program on top of win32\dos_win32.c
:dos
set MF="/Dmain=dos_main"
call :compile %1 %2 "%DOS% %~3 %DOSLIB%" ""
exit /b 0

rem :gui name sources objects    a Windows program
:gui
set MF=%XF%
call :compile %1 %2 %3 ""
exit /b 0

:dll
set MF=
call :compile %1 %2 "user32.lib gdi32.lib /DLL /DEF:%3" .dll
exit /b 0

:compile
set "D=%OBJ%\%~1"
if exist "%D%" rd /s /q "%D%"
mkdir "%D%"
set EXT=%~4
if "%EXT%"=="" set EXT=.exe
cl %CF% %MF% "/Fo%D%\\" %~2 || goto bad
link %LF% "/OUT:%OUT%\%~1%EXT%" "/IMPLIB:%D%\x.lib" "%D%\*.obj" %~3 || goto bad
exit /b 0
:bad
echo **** %OUT%\%~1%EXT% failed
set /a FAILED+=1
exit /b 0
