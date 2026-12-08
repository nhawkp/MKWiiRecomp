[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$UpstreamSetup,
    [Parameter(Mandatory)][string]$PayloadZip,
    [Parameter(Mandatory)][string]$BuildScript,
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
[IO.Compression.ZipFile]::ExtractToDirectory($PayloadZip, $tree)
$localBuild = Join-Path $tree 'BuildWorkspace\LocalBuild.ps1'
Copy-Item -LiteralPath $BuildScript -Destination $localBuild -Force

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
    foreach ($name in @('BuildWorkspace/LocalBuild.ps1', 'payload-inventory.json', 'payload-manifest.json')) {
        $old = $archive.GetEntry($name)
        $timestamp = $old.LastWriteTime
        $old.Delete()
        $new = [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,
            (Join-Path $tree $name), $name, [IO.Compression.CompressionLevel]::Optimal)
        $new.LastWriteTime = $timestamp
    }
} finally { $archive.Dispose() }

$original = [IO.File]::OpenRead($UpstreamSetup)
$reader = [IO.BinaryReader]::new($original)
try {
    $original.Position = $original.Length - 24
    $magic = $reader.ReadBytes(8)
    $prefixSize = $reader.ReadInt64()
    $oldSize = $reader.ReadInt64()
    if ([Text.Encoding]::ASCII.GetString($magic) -ne 'MKWCPAY1' -or $prefixSize -le 0 -or
        $prefixSize + $oldSize -ne $original.Length - 24) { throw 'Invalid release payload footer.' }
    $original.Position = 0
    $out = [IO.File]::Open($OutputFile, [IO.FileMode]::CreateNew)
    try {
        $buffer = New-Object byte[] 1048576
        $remaining = $prefixSize
        while ($remaining -gt 0) {
            $n = $original.Read($buffer, 0, [int][Math]::Min([long]$buffer.Length, $remaining))
            if ($n -eq 0) { throw 'Unexpected end of the release launcher.' }
            $out.Write($buffer, 0, $n)
            $remaining -= $n
        }
        $payload = [IO.File]::OpenRead($PayloadZip)
        try {
            $payload.CopyTo($out)
            $out.Write($magic, 0, 8)
            $out.Write([BitConverter]::GetBytes([long]$prefixSize), 0, 8)
            $out.Write([BitConverter]::GetBytes([long]$payload.Length), 0, 8)
        } finally { $payload.Dispose() }
    } finally { $out.Dispose() }
} finally { $reader.Dispose() }
& $OutputFile --verify-payload
if ($LASTEXITCODE -ne 0) { throw "The assembled toolkit failed its release inventory check (exit $LASTEXITCODE)." }
