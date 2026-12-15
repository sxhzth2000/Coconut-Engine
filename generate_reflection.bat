@echo off
rem ============================================================================
rem generate_reflection.bat
rem
rem 运行 meta_parser 重新生成 _generated/ 下的反射 + 序列化代码。
rem 当带 REFLECTION_TYPE / CLASS / META 注解的头文件变化后运行本脚本。
rem ============================================================================
setlocal
rem Bat is in repo root; resolve ROOT to this directory (without trailing slash).
set ROOT=%~dp0
if "%ROOT:~-1%"=="\" set ROOT=%ROOT:~0,-1%
set PARSER=%ROOT%\engine\src\meta_parser
set EXE=%ROOT%\bin\CoconutMetaParser.exe
set DLL=%PARSER%\3rd_party\LLVM\bin\x64\libclang.dll

if not exist "%EXE%" (
    echo [ERROR] %EXE% not found. Build CoconutMetaParser target first.
    exit /b 1
)

rem libclang.dll 需要在可执行文件路径
if exist "%DLL%" copy /Y "%DLL%" "%ROOT%\bin\" >nul 2>&1

set HEADERS=%ROOT%\engine\src\precompile\precompile.json
set OUTPUT=%ROOT%\engine\src\_generated\parser_header.h
set SRC_DIR=%ROOT%\engine\src
rem libclang 需要能找到 glm 头文件, 否则 glm::vec3 会被误判为 int
set GLM_INCLUDE=C:\Users\tanhao\.vcpkg-clion\vcpkg\installed\x64-windows\include

echo [Reflection] Generating from %HEADERS%
"%EXE%" "%HEADERS%" "%OUTPUT%" "%SRC_DIR%" "%GLM_INCLUDE%" "Coconut" 0
if errorlevel 1 (
    echo [ERROR] meta_parser failed
    exit /b 1
)

echo [Reflection] Done. Output: %ROOT%\engine\src\_generated
endlocal
