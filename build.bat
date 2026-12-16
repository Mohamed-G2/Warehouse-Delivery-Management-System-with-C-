@echo off
setlocal

echo ============================================================
echo  Building Warehouse ^& Delivery Management System (C++17)
echo ============================================================

where g++ >nul 2>nul
if %errorlevel% neq 0 (
    if exist "%LOCALAPPDATA%\Programs\w64devkit-dist\w64devkit\bin\g++.exe" (
        set "PATH=%LOCALAPPDATA%\Programs\w64devkit-dist\w64devkit\bin;%PATH%"
    )
)

where g++ >nul 2>nul
if %errorlevel% neq 0 (
    echo [ERROR] g++ ^(MinGW-w64^) was not found in your PATH.
    echo Please install MinGW-w64 ^(e.g., w64devkit, WinLibs, or MSYS2^) and ensure g++.exe is in PATH.
    exit /b 1
)

g++ -std=c++17 -O2 -Wall -Wextra -Iinclude ^
    src/InventoryItem.cpp ^
    src/Order.cpp ^
    src/Vehicle.cpp ^
    src/Warehouse.cpp ^
    src/Event.cpp ^
    src/Simulator.cpp ^
    src/ConsoleUI.cpp ^
    src/WebServer.cpp ^
    src/main.cpp ^
    -o warehouse_sim.exe -lws2_32

if %errorlevel% neq 0 (
    echo.
    echo [BUILD FAILED] Please check the compiler errors above.
    exit /b 1
)

echo.
echo [BUILD SUCCESS] Created warehouse_sim.exe
echo Run:
echo   warehouse_sim.exe                      ^(Interactive Menu^)
echo   warehouse_sim.exe --web                ^(Web Dashboard at http://localhost:8080^)
echo   warehouse_sim.exe --interactive samples/sample_full_scenario.txt
echo   warehouse_sim.exe --silent samples/sample_full_scenario.txt output.txt
endlocal
