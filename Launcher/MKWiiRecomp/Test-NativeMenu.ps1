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
$sdl = Join-Path $deps 'SDL/include'
$toml = Join-Path $runtime 'third_party/toml11'
foreach ($header in @("$sdl/SDL3/SDL_events.h", "$toml/toml.hpp")) {
    if (!(Test-Path -LiteralPath $header -PathType Leaf)) { throw "Missing host header in the pinned toolkit: $header" }
}
$includes = @("$runtime/include", "$runtime/src", $workspace, "$workspace/aurora-main/include",
    $imgui, $sdl, $toml) | ForEach-Object { "-I$_" }
$envPath = $env:PATH
try {
    $env:PATH = "$toolchain/bin;$toolchain/x86_64-w64-mingw32/bin;$envPath"
    & $cxx -std=c++20 -DTARGET_PC -DSDL_MAIN_HANDLED @includes -fsyntax-only "$runtime/src/settings_overlay.cpp" "$runtime/src/controller_mapping_wizard.cpp"
    if ($LASTEXITCODE) { throw 'The native game overlay failed to compile against the packaged runtime.' }
    $program = Join-Path $OutputDirectory 'native-menu-test.exe'
    & $cxx -std=c++20 -O1 "-I$imgui" "-I$sdl" "-I$runtime/include" "$PSScriptRoot/Tests/NativeMenu.cpp" "$imgui/imgui.cpp" "$imgui/imgui_draw.cpp" "$imgui/imgui_tables.cpp" "$imgui/imgui_widgets.cpp" -o $program
    if ($LASTEXITCODE) { throw 'Could not compile the game-independent native menu test.' }
    & $program
    if ($LASTEXITCODE) { throw "Native menu test failed with exit code $LASTEXITCODE." }
    $fontDir = [Environment]::GetFolderPath('Fonts')
    $regular = Join-Path $fontDir 'segoeui.ttf'
    $bold = Join-Path $fontDir 'segoeuib.ttf'
    if ((Test-Path -LiteralPath $regular) -and (Test-Path -LiteralPath $bold)) {
        & $program $regular $bold
        if ($LASTEXITCODE) { throw "Windows font test failed with exit code $LASTEXITCODE." }
    }
    # Exercise the production PAD read path with two real SDL virtual gamepads.
    # A temporary portable marker isolates config writes, including the relaunch test.
    $profile = Join-Path $OutputDirectory ('trick-test-' + [guid]::NewGuid().ToString('N'))
    $userData = [IO.Directory]::CreateDirectory((Join-Path $profile 'UserData')).FullName
    [IO.File]::WriteAllText((Join-Path $profile 'portable.txt'), 'Trick button test')
    $config = Join-Path $userData 'Config.toml'
    [IO.File]::WriteAllText($config, "[controller]`ntrick_button_3 = `"unknown`"`nrumble = false`n")
    $sdlNative = Join-Path $deps 'native_prebuilt'
    $env:PATH = "$sdlNative/bin;$env:PATH"
    $trickTest = Join-Path $profile 'trick-button-test.exe'
    & $cxx -std=c++20 -O1 -DTARGET_PC -DSDL_MAIN_HANDLED @includes "$PSScriptRoot/Tests/TrickButton.cpp" "$runtime/src/motion_trick.cpp" "$runtime/src/motion_trick_detector.cpp" "$sdlNative/lib/libSDL3.dll.a" -lshell32 -lole32 -luuid -o $trickTest
    if ($LASTEXITCODE) { throw 'Could not compile the controller trick test.' }
    & $trickTest
    if ($LASTEXITCODE) { throw 'Controller trick input test failed.' }
    & $trickTest --reload
    if ($LASTEXITCODE -or (Get-Content -LiteralPath $config -Raw) -notmatch 'rumble\s*=\s*false') {
        throw 'Trick binding persistence or preservation of the existing profile failed.'
    }
    $windowsTest = Join-Path $profile 'windows-gamepad-test.exe'
    & $cxx -std=c++20 -O1 -DTARGET_PC -DSDL_MAIN_HANDLED @includes "$PSScriptRoot/Tests/WindowsGamepads.cpp" "$sdlNative/lib/libSDL3.dll.a" -lshell32 -lole32 -luuid -o $windowsTest
    if ($LASTEXITCODE) { throw 'Could not compile the Windows gamepad test.' }
    & $windowsTest
    if ($LASTEXITCODE) { throw 'Windows gamepad input test failed.' }
    & $windowsTest --reload
    if ($LASTEXITCODE -or (Get-Content -LiteralPath $config -Raw) -notmatch 'rumble\s*=\s*false') {
        throw 'Windows gamepad preference or existing profile was lost.'
    }
} finally { $env:PATH = $envPath }
