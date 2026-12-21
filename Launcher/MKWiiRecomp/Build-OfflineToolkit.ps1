[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$UpstreamSetup,
    [Parameter(Mandatory)][string]$PayloadZip,
    [Parameter(Mandatory)][string]$SourceRoot,
    [Parameter(Mandatory)][string]$ScratchDirectory,
    [Parameter(Mandatory)][string]$OutputFile
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

# Package from a fresh release payload. An installed BuildWorkspace also contains
# files from the player's disc and must never be used as a packaging input.
$tree = Join-Path $ScratchDirectory 'payload-tree'
if ([IO.Directory]::Exists($tree) -or [IO.File]::Exists($OutputFile)) { throw 'The toolkit staging paths must be new.' }
$archive = [IO.Compression.ZipFile]::OpenRead($PayloadZip)
try {
    & (Join-Path $PSScriptRoot 'Test-DistributionContents.ps1') -Entries @($archive.Entries.FullName) -Toolkit
} finally { $archive.Dispose() }
[IO.Compression.ZipFile]::ExtractToDirectory($PayloadZip, $tree)
# Only these tracked, distributable fork sources enter the pinned public toolkit.
$overrides = [ordered]@{
    'BuildWorkspace/LocalBuild.ps1' = 'Launcher/LocalBuild.ps1'
    'BuildWorkspace/runtime/src/product/base_product.cpp' = 'runtime/src/product/base_product.cpp'
    'BuildWorkspace/runtime/src/main.cpp' = 'runtime/src/main.cpp'
    'BuildWorkspace/runtime/include/windows_gamepads.h' = 'runtime/include/windows_gamepads.h'
    'BuildWorkspace/runtime/src/settings_overlay.cpp' = 'runtime/src/settings_overlay.cpp'
    'BuildWorkspace/runtime/src/motion_trick.cpp' = 'runtime/src/motion_trick.cpp'
    'BuildWorkspace/runtime/include/motion_trick.h' = 'runtime/include/motion_trick.h'
    'BuildWorkspace/runtime/src/dynamic_aspect.cpp' = 'runtime/src/dynamic_aspect.cpp'
    'BuildWorkspace/runtime/include/mkwii_menu.h' = 'runtime/include/mkwii_menu.h'
    'BuildWorkspace/runtime/include/mkwii_shortcuts.h' = 'runtime/include/mkwii_shortcuts.h'
    'BuildWorkspace/runtime/include/runtime_config.h' = 'runtime/include/runtime_config.h'
    'BuildWorkspace/runtime/src/controller_mapping_wizard.cpp' = 'runtime/src/controller_mapping_wizard.cpp'
    'BuildWorkspace/runtime/cmake/PublicProducts.cmake' = 'runtime/cmake/PublicProducts.cmake'
    'BuildWorkspace/runtime/resources/WiiCompiled.rc' = 'runtime/resources/WiiCompiled.rc'
    'BuildWorkspace/runtime/resources/MKWiiRecompVersion.h' = 'runtime/resources/MKWiiRecompVersion.h'
    'BuildWorkspace/runtime/resources/MKWiiRecomp.ico' = 'runtime/resources/MKWiiRecomp.ico'
}
foreach ($name in $overrides.Keys) {
    Copy-Item -LiteralPath (Join-Path $SourceRoot $overrides[$name]) -Destination (Join-Path $tree $name) -Force
}
$version = ([xml](Get-Content -LiteralPath (Join-Path $PSScriptRoot 'MKWiiRecomp.csproj') -Raw)).Project.PropertyGroup.Version
$header = Get-Content -LiteralPath (Join-Path $tree 'BuildWorkspace/runtime/resources/MKWiiRecompVersion.h')
if ($header -cnotcontains ('#define MKWIIRECOMP_VERSION ' + $version.Replace('.', ',') + ',0') -or
    $header -cnotcontains ('#define MKWIIRECOMP_VERSION_TEXT "' + $version + '\0"')) {
    throw "The launcher's version ($version) and the native game version must match."
}

# The release's own packager computes the new inventory, including per-region
# identities. Retain every disc and tool validation in the player's installer.
$identityJson = & $UpstreamSetup --emit-payload-identities --payload-root $tree
if ($LASTEXITCODE -ne 0) { throw "WiiCompiled could not fingerprint the revised toolkit (exit $LASTEXITCODE)." }
$identities = ($identityJson -join [Environment]::NewLine) | ConvertFrom-Json
$manifestPath = Join-Path $tree 'payload-manifest.json'
$manifest = [IO.File]::ReadAllText($manifestPath) | ConvertFrom-Json
foreach ($key in @('ToolkitFingerprint', 'TranslationFingerprint', 'NativeToolchainFingerprint',
    'ToolkitPackageFingerprint', 'RuntimeAssetsFingerprint', 'ToolchainPackageFingerprint',
    'TranslatorPackageFingerprint', 'TranslationFingerprintsByRelease')) {
    if ($null -eq $identities.$key) { throw "The release omitted $key." }
    $manifest.$key = $identities.$key
}
# Ask the release to check its prebuilt native libraries against this revised toolkit.
$manifest.NativePrebuiltGateProvenanceSha256 = ''
[IO.File]::WriteAllText($manifestPath, ($manifest | ConvertTo-Json -Depth 10), [Text.UTF8Encoding]::new($false))

$archive = [IO.Compression.ZipFile]::Open($PayloadZip, [IO.Compression.ZipArchiveMode]::Update)
try {
    foreach ($name in @($overrides.Keys) + @('payload-inventory.json', 'payload-manifest.json')) {
        $old = $archive.GetEntry($name)
        $timestamp = $archive.GetEntry('BuildWorkspace/NativeBuildFlags.ps1').LastWriteTime
        if ($null -ne $old) {
            $timestamp = $old.LastWriteTime
            $old.Delete()
        }
        $new = [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,
            (Join-Path $tree $name), $name, [IO.Compression.CompressionLevel]::Optimal)
        $new.LastWriteTime = $timestamp
    }
    & (Join-Path $PSScriptRoot 'Test-DistributionContents.ps1') -Entries @($archive.Entries.FullName) -Toolkit
} finally { $archive.Dispose() }

# Compile the installer front end from this checkout so updates can use the
# validated extraction. The payload (including its installed --check-products
# helper) still comes from the hash-pinned upstream package.
$hostDirectory = Join-Path $ScratchDirectory 'installer-host'
$hostProject = Join-Path $SourceRoot 'Launcher\WiiCompiled.Setup.Windows\WiiCompiled.Setup.Windows.csproj'
& dotnet publish $hostProject -c Release -r win-x64 --self-contained true -o $hostDirectory -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:EnableCompressionInSingleFile=true
if ($LASTEXITCODE -ne 0) { throw "Installer build failed (exit $LASTEXITCODE)." }
$installerHost = Join-Path $hostDirectory 'WiiCompiled.Setup.exe'
$original = [IO.File]::OpenRead($installerHost)
try {
    $magic = [Text.Encoding]::ASCII.GetBytes('MKWCPAY1')
    $prefixSize = $original.Length
    $out = [IO.File]::Open($OutputFile, [IO.FileMode]::CreateNew)
    try {
        $original.CopyTo($out)
        $payload = [IO.File]::OpenRead($PayloadZip)
        try {
            $payload.CopyTo($out)
            $out.Write($magic, 0, 8)
            $out.Write([BitConverter]::GetBytes([long]$prefixSize), 0, 8)
            $out.Write([BitConverter]::GetBytes([long]$payload.Length), 0, 8)
        } finally { $payload.Dispose() }
    } finally { $out.Dispose() }
} finally { $original.Dispose() }
& $OutputFile --verify-payload
if ($LASTEXITCODE -ne 0) { throw "The assembled toolkit failed its release inventory check (exit $LASTEXITCODE)." }
