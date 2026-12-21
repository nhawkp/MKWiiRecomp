[CmdletBinding()]
param(
    [string]$SetupFile,
    [switch]$TestNativeMenu,
    [string]$OutputDirectory = (Join-Path $PSScriptRoot 'dist')
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$upstreamTag = 'v0.9.6'
$expectedHash = '14CD12DDAF183695FD4DC529CE9D21875D960060544EC84CA6599EEB16661421'
$repo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$destination = [IO.Directory]::CreateDirectory($OutputDirectory).FullName
$stage = Join-Path $destination ('.package-' + [guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $stage -ErrorAction Stop
$bundle = Join-Path $stage 'package'
$tools = Join-Path $bundle 'Tools'
$null = [IO.Directory]::CreateDirectory((Join-Path $tools 'Disc'))
$zip = Join-Path $stage 'MKWiiRecomp-win-x64.zip'
$final = Join-Path $destination ([IO.Path]::GetFileName($zip))

function Copy-DiscToolAndLicenses([string]$installer, [string]$scratch, [string]$bundlePath) {
    # The official CLI ends with MKWCPAY1, two little-endian Int64s, and no trailing bytes.
    # Its embedded zip is unchanged. Only the disc metadata reader and notices are needed here.
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $payload = Join-Path $scratch 'upstream-payload.zip'
    $inputStream = [IO.File]::OpenRead($installer)
    $reader = New-Object IO.BinaryReader($inputStream)
    try {
        $inputStream.Position = $inputStream.Length - 24
        $magic = [Text.Encoding]::ASCII.GetString($reader.ReadBytes(8))
        $offset = $reader.ReadInt64()
        $count = $reader.ReadInt64()
        if ($magic -cne 'MKWCPAY1' -or $offset -lt 0 -or $count -le 0 -or ($offset + $count) -ne ($inputStream.Length - 24)) {
            throw 'The verified upstream installer has an unexpected payload layout.'
        }
        $inputStream.Position = $offset
        $output = [IO.File]::Create($payload)
        try {
            $buffer = New-Object byte[] 1048576
            while ($count -gt 0) {
                $read = $inputStream.Read($buffer, 0, [int][Math]::Min([long]$buffer.Length, $count))
                if ($read -eq 0) { throw 'Unexpected end of the upstream installer.' }
                $output.Write($buffer, 0, $read)
                $count -= $read
            }
        } finally { $output.Dispose() }
    } finally { $reader.Dispose() }

    $archive = [IO.Compression.ZipFile]::OpenRead($payload)
    try {
        $redist = 0
        foreach ($entry in $archive.Entries) {
            $entryName = $entry.FullName.Replace('\','/') -replace '^\./',''
            if ($entryName.EndsWith('/')) { continue }
            if ($entryName -ieq 'Toolkit/nodtool.exe') {
                $relative = 'Tools/Disc/nodtool.exe'
            } elseif ($entryName -match '^Toolkit/Redist/([^/]+\.dll)$') {
                $relative = 'Tools/Disc/' + $Matches[1]
                $redist++
            } elseif ($entryName -match '^licenses/(.+)$') {
                $relative = 'Licenses/Upstream/' + $Matches[1]
            } else { continue }
            $target = [IO.Path]::GetFullPath((Join-Path $bundlePath $relative))
            if (!$target.StartsWith($bundlePath + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Unexpected path in upstream package.' }
            $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
            [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $target)
        }
        if ($redist -eq 0 -or !(Test-Path -LiteralPath (Join-Path $bundlePath 'Tools\Disc\nodtool.exe'))) {
            throw 'The disc reader or its Windows runtimes are missing from the upstream release.'
        }
    } finally { $archive.Dispose() }
}

try {
    $backend = Join-Path $tools 'WiiCompiled-Setup.exe'
    $upstream = Join-Path $stage 'WiiCompiled-Upstream.exe'
    if ($SetupFile) {
        Copy-Item -LiteralPath $SetupFile -Destination $upstream
    } else {
        $url = "https://github.com/patchzyy/Wiicompiled/releases/download/$upstreamTag/WiiCompiled-Setup.exe"
        Invoke-WebRequest -Uri $url -OutFile $upstream -UseBasicParsing
    }
    if ((Get-FileHash -LiteralPath $upstream -Algorithm SHA256).Hash -ne $expectedHash) {
        throw 'The upstream setup failed its pinned SHA-256 check.'
    }
    Copy-DiscToolAndLicenses $upstream $stage $bundle
    & (Join-Path $PSScriptRoot 'Build-OfflineToolkit.ps1') -UpstreamSetup $upstream -OutputFile $backend -ScratchDirectory $stage -PayloadZip (Join-Path $stage 'upstream-payload.zip') -SourceRoot $repo
    if ($TestNativeMenu) {
        & $backend --self-test
        if ($LASTEXITCODE -ne 0) { throw "Installer tests failed (exit $LASTEXITCODE)." }
        & (Join-Path $PSScriptRoot 'Test-NativeMenu.ps1') -PayloadRoot (Join-Path $stage 'payload-tree') -OutputDirectory $stage
    }
    $backendHash = (Get-FileHash -LiteralPath $backend -Algorithm SHA256).Hash
    $published = Join-Path $stage 'publish'
    $project = Join-Path $PSScriptRoot 'MKWiiRecomp.csproj'
    & dotnet publish $project -c Release -r win-x64 --self-contained true -o $published "-p:SetupPackageSha256=$backendHash" -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:EnableCompressionInSingleFile=true
    if ($LASTEXITCODE -ne 0) { throw "dotnet publish failed with exit code $LASTEXITCODE." }
    if ($TestNativeMenu) {
        & (Join-Path $PSScriptRoot 'Tests\Test-QuiverProfile.ps1') -Player (Join-Path $published 'MKWiiRecomp.exe') -Scratch $stage
        & (Join-Path $PSScriptRoot 'Tests\Test-InstalledUpdate.ps1') -Player (Join-Path $published 'MKWiiRecomp.exe') -Setup $backend -Scratch $stage
    }
    Copy-Item -LiteralPath (Join-Path $published 'MKWiiRecomp.exe') -Destination $bundle
    $licenses = [IO.Directory]::CreateDirectory((Join-Path $bundle 'Licenses')).FullName
    Copy-Item -LiteralPath (Join-Path $repo 'LICENSE'),(Join-Path $repo 'THIRD-PARTY-NOTICES.md') -Destination $licenses
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'README.md') -Destination $bundle
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Test-OfflineRace.ps1') -Destination $tools
    [IO.Compression.ZipFile]::CreateFromDirectory($bundle, $zip, [IO.Compression.CompressionLevel]::Optimal, $false)
    $archive = [IO.Compression.ZipFile]::OpenRead($zip)
    try {
        & (Join-Path $PSScriptRoot 'Test-DistributionContents.ps1') -Entries @($archive.Entries.FullName)
    } finally { $archive.Dispose() }
    if ([IO.File]::Exists($final)) { [IO.File]::Replace($zip, $final, $null) }
    else { [IO.File]::Move($zip, $final) }
    Get-Item -LiteralPath $final
} finally {
    # Remove only the unique staging directory made by this invocation.
    $resolvedStage = [IO.Path]::GetFullPath($stage)
    if ([IO.Path]::GetDirectoryName($resolvedStage) -eq $destination.TrimEnd('\') -and
        [IO.Path]::GetFileName($resolvedStage) -match '^\.package-[a-f0-9]{32}$') {
        Remove-Item -LiteralPath $resolvedStage -Recurse -Force
    }
}
