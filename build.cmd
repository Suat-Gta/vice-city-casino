@echo off
rem Builds the mod with the Visual Studio 2022 compiler (no CMake needed) and tests it without the game:
rem the odds, the whole mod in a stand-in world, and ViceHook's simulator. Copies nothing to the game.
rem The three parts don't depend on each other and run side by side; each writes build\part-<name>.txt.
setlocal
cd /d "%~dp0"
set "SDK=sdk\vicehook-0.27.0"
set "FLAGS=/nologo /std:c++17 /O2 /EHsc /MT /utf-8 /DNOMINMAX /DWIN32_LEAN_AND_MEAN"
set "INC=/I%SDK%\inc /Isdk\kerosene-addon-1.3"
if not "%~1"=="" goto part_%~1

set "VS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VS%" (echo Visual Studio 2022 C++ tools not found & exit /b 1)
set "PATH=%SystemRoot%\System32;%SystemRoot%;%SystemRoot%\System32\WindowsPowerShell\v1.0"
call "%VS%" >nul 2>nul || exit /b 1
for %%D in (build build\sim build\obj) do if not exist %%D mkdir %%D
for %%P in (odds world asi) do (
  del build\part-%%P.ok build\part-%%P.end >nul 2>nul
  start "" /b cmd /c "(call "%~f0" %%P > build\part-%%P.txt 2>&1 && echo ok > build\part-%%P.ok) & echo end > build\part-%%P.end"
)
:wait
for %%P in (odds world asi) do if not exist build\part-%%P.end (ping -n 2 127.0.0.1 >nul & goto wait)
set "BAD="
for %%P in (odds world asi) do (
  type build\part-%%P.txt
  if not exist build\part-%%P.ok (echo PART FAILED: %%P & set "BAD=1")
)
if defined BAD exit /b 1
echo Done: build\Casino.asi
exit /b 0

:part_odds
cl %FLAGS% /W4 /WX /Fobuild\obj\ src\rulestest.cpp /link /OUT:build\sim\rulestest.exe || exit /b 1
echo === The odds ===
build\sim\rulestest.exe || exit /b 1
exit /b 0

:part_world
cl %FLAGS% /W3 %INC% /Fobuild\obj\ src\gametest.cpp /link /OUT:build\sim\gametest.exe /IMPLIB:build\obj\gametest.lib user32.lib gdiplus.lib ole32.lib || exit /b 1
rem Three runs side by side: the test room, the casino, and the casino if the game turned out to count in degrees.
set "R1="
set "R2=casino"
set "R3=casino degrees"
del build\run-*.txt build\run-*.end build\run-*.ok >nul 2>nul
for %%N in (1 2 3) do start "" /b cmd /c "(call "%~f0" run %%N > build\run-%%N.txt 2>&1 && echo ok > build\run-%%N.ok) & echo end > build\run-%%N.end"
:waitruns
for %%N in (1 2 3) do if not exist build\run-%%N.end (ping -n 2 127.0.0.1 >nul & goto waitruns)
set "BAD="
for %%N in (1 2 3) do (
  echo === Stand-in world, run %%N: 1 test room, 2 casino, 3 casino in degrees ===
  type build\run-%%N.txt
  if not exist build\run-%%N.ok set "BAD=1"
)
if defined BAD exit /b 1
exit /b 0

:part_run
if "%~2"=="1" build\sim\gametest.exe
if "%~2"=="2" build\sim\gametest.exe casino
if "%~2"=="3" build\sim\gametest.exe casino degrees
exit /b %errorlevel%

:part_asi
cl %FLAGS% /W4 /WX /LD %INC% /Fobuild\obj\ src\plugin.cpp /link /OUT:build\Casino.asi /IMPLIB:build\obj\Casino.lib "%SDK%\lib\ViceHook.lib" user32.lib || exit /b 1
cl %FLAGS% /D_CRT_SECURE_NO_WARNINGS /LD /Fobuild\obj\ "%SDK%\sim\vhsim.cpp" /link /OUT:build\sim\ViceHook.dll /IMPLIB:build\obj\simhook.lib || exit /b 1
cl %FLAGS% /D_CRT_SECURE_NO_WARNINGS /Fobuild\obj\ "%SDK%\sim\run.cpp" /link /OUT:build\sim\vhsim.exe || exit /b 1
echo === ViceHook's simulator, with the finished .asi ===
build\sim\vhsim.exe build\Casino.asi --result PLAYER_PED_ID=7 --result GET_ENTITY_HEALTH=100 --select "Casino/Casino open" --ticks 5 --select "Casino/Build room here" --ticks 5 --key U --ticks 30 --quiet --expect "log: [Casino] loaded" --expect "toast: Casino: first pick a place" --expect "toast: Casino: the ground ahead" --expect-not "SET_" --expect-not "DELETE_" || exit /b 1
for %%E in (kerosene_addon_info kerosene_addon_init kerosene_addon_manifest) do (
  findstr /m /c:"%%E" build\Casino.asi >nul || (echo MISSING %%E: Kerosene would not see the mod & exit /b 1)
)
exit /b 0
