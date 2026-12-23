@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "CMAKE_EXE=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
set "VCPKG_ROOT=C:\dev\vcpkg"
"%CMAKE_EXE%" -S D:\git\PowerAttackStaminaHUD -B D:\git\PowerAttackStaminaHUD\build -G "Visual Studio 17 2022" -A x64 -DCMAKE_TOOLCHAIN_FILE=C:\dev\vcpkg\scripts\buildsystems\vcpkg.cmake -DVCPKG_MANIFEST_MODE=OFF -DVCPKG_TARGET_TRIPLET=x64-windows-static || exit /b 1
"%CMAKE_EXE%" --build D:\git\PowerAttackStaminaHUD\build --config Release --target ResourceMembrane -j 12 || exit /b 1
