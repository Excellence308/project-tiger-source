# SPDX-License-Identifier: GPL-2.0-or-later
# d1native for Windows x64, built with MinGW-w64 gcc (the same gcc and gas the Linux build uses).
#   .\build-win.ps1                       builds .\d1native.exe
#   .\build-win.ps1 -Names path\aerolib.inl   with readable function names in the logs
# Windows has the loader, kernel/system/audio/gpu-queue HLE, the game patches, the Vulkan renderer and
# the SDL3 window/input; network over Winsock (src/win_net.c).
# The Vulkan headers come from -VulkanInclude or $env:VULKAN_INCLUDE (a folder holding vulkan/vulkan.h).
param([string]$Mingw = '', [string]$Names = '', [string]$VulkanInclude = $env:VULKAN_INCLUDE)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
if ($Mingw) { $env:PATH = "$Mingw;$env:PATH" }   # else gcc is taken from PATH (MinGW-w64 x86_64)
$srcs = 'loader','detour','d1guard','settings','d1mouse','d1tele','d1rate','d1interp','hle_kernel','hle_system','hle_av','hle_gpu','fsr','ui','input','gpu_capture','vk','draw','render','gcn','gcn_tile','gcn_translate','spirv','win32','win_net','hle_net','shadnet' | ForEach-Object { "src/$_.c" }
$hleSrcs = $srcs | Where-Object { $_ -notmatch 'win32|win_net' }   # the files with HLE( ) functions
New-Item -ItemType Directory -Force build | Out-Null
$gen = @('-I', 'gen_hle.py', 'build') + $hleSrcs
if ($Names) { $gen += @('--names', $Names) }
python @gen
if ($LASTEXITCODE) { throw 'gen_hle.py failed' }
$cflags = '-O2','-g','-std=gnu11','-Wall','-Wextra','-Wno-unused-parameter','-Wno-format','-Wno-attributes','-Wno-missing-field-initializers',
          '-Wno-format-truncation','-mstackrealign','-fno-omit-frame-pointer','-D_FILE_OFFSET_BITS=64','-Ibuild','-Isrc','-Isrc/win32','-include','d1_win.h'
if ($VulkanInclude) { $cflags += "-I$VulkanInclude" }
& gcc -c -o build/stub.o src/stub.S
if ($LASTEXITCODE) { throw 'gcc failed on stub.S' }
& gcc @cflags -o d1native.exe @srcs build/hle_table.c build/nid_names.c build/stub.o -pthread -lm -lshell32 -lws2_32
if ($LASTEXITCODE) { throw 'gcc failed' }
Write-Host 'built d1native.exe'
