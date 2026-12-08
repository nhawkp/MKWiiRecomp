[CmdletBinding()]
param([Parameter(Mandatory)][string]$PayloadRoot, [Parameter(Mandatory)][string]$OutputDirectory)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$workspace = Join-Path $PayloadRoot 'BuildWorkspace'
$runtime = Join-Path $workspace 'runtime'
$deps = Join-Path $workspace 'Dependencies'
$imgui = Join-Path $deps 'imgui'
$toolchain = Join-Path $PayloadRoot 'Toolkit/llvm-mingw'
$cxx = Join-Path $toolchain 'bin/x86_64-w64-mingw32-clang++.exe'
# Use only headers and toolchain files from the verified game-independent payload.
$sdl = Get-ChildItem -Path $deps -Recurse -File -Filter SDL_events.h |
    Where-Object { $_.Directory.Name -eq 'SDL3' } | Select-Object -First 1
$toml = Get-ChildItem -Path $deps -Recurse -File -Filter toml.hpp |
    Where-Object { $_.Directory.Name -eq 'include' } | Select-Object -First 1
if (!$sdl -or !$toml) { throw 'The pinned toolkit is missing the host SDL3 or TOML headers.' }
$includes = @("$runtime/include", "$runtime/src", $workspace, "$workspace/aurora-main/include",
    $imgui, $sdl.Directory.Parent.FullName, $toml.Directory.FullName) | ForEach-Object { "-I$_" }
$envPath = $env:PATH
try {
    $env:PATH = "$toolchain/bin;$toolchain/x86_64-w64-mingw32/bin;$envPath"
    & $cxx -std=c++20 -DTARGET_PC -DSDL_MAIN_HANDLED @includes -fsyntax-only "$runtime/src/settings_overlay.cpp"
    if ($LASTEXITCODE) { throw 'The native game overlay failed to compile against the packaged runtime.' }
    $program = Join-Path $OutputDirectory 'native-menu-test.exe'
    & $cxx -std=c++20 -O1 "-I$imgui" "-I$runtime/include" "$PSScriptRoot/Tests/NativeMenu.cpp" "$imgui/imgui.cpp" "$imgui/imgui_draw.cpp" "$imgui/imgui_tables.cpp" "$imgui/imgui_widgets.cpp" -o $program
    if ($LASTEXITCODE) { throw 'Could not compile the game-independent native menu test.' }
    & $program
    if ($LASTEXITCODE) { throw "Native menu test failed with exit code $LASTEXITCODE." }
} finally { $env:PATH = $envPath }
