[CmdletBinding()]
param([Parameter(Mandatory)][string]$Player, [Parameter(Mandatory)][string]$Scratch)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = Join-Path $Scratch ('profiles-' + [guid]::NewGuid().ToString('N'))
$github = Join-Path $root 'Apps\MKWiiRecomp'
$catalog = Join-Path $root 'Apps\MarioKartWii-MKWiiRecomp'
$portable = Join-Path $root 'Standalone'
$local = Join-Path $root 'LocalAppData'
$save = 'NAND\title\00010004\524d4345\data\rksys.dat'
$original = $env:LOCALAPPDATA

function Write-TestFile([string]$Path, [string]$Text) {
    $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Path))
    [IO.File]::WriteAllText($Path, $Text)
}
function Assert-File([string]$Path, [string]$Expected) {
    if ([IO.File]::ReadAllText($Path) -cne $Expected) { throw "Unexpected content in $Path" }
}
function Invoke-SetupAttempt([string]$App, [string]$Failure = 'selected disc image is missing') {
    # Stop at the missing disc check, after recovery and pre-update backup.
    $err = Join-Path $root 'install.err'
    $p = Start-Process -FilePath (Join-Path $App 'MKWiiRecomp.exe') -WorkingDirectory $App -WindowStyle Hidden -Wait -PassThru -ArgumentList '--install missing.wbfs' -RedirectStandardError $err
    if ($p.ExitCode -ne 1 -or !(Select-String -LiteralPath $err -SimpleMatch -Pattern $Failure -Quiet)) {
        throw "Unexpected setup result for $App ($($p.ExitCode)). $([IO.File]::ReadAllText($err))"
    }
}
try {
    $env:LOCALAPPDATA = [IO.Directory]::CreateDirectory($local).FullName
    foreach ($app in @($portable,$github,$catalog)) {
        $null = [IO.Directory]::CreateDirectory($app)
        Copy-Item -LiteralPath $Player -Destination $app
        if ($app -ne $portable) { Write-TestFile "$app\.quiver-version" 'v0.4.0' }
    }

    Invoke-SetupAttempt $portable
    Write-TestFile "$portable\OfflineData\UserData\Config.toml" 'standalone'
    Invoke-SetupAttempt $portable
    if (Test-Path -LiteralPath "$local\MKWiiRecomp") { throw 'Standalone created an external profile' }

    Invoke-SetupAttempt $github
    $data = "$github\OfflineData\UserData"
    $config = '[paths]' + [Environment]::NewLine + 'dvd_root = "../Install/GameAssets/DATA"'
    Write-TestFile "$data\Config.toml" $config
    Write-TestFile "$data\$save" 'RKSD0006-progress'
    Write-TestFile "$data\NAND\ghost\lap.rkg" 'ghost'
    Write-TestFile "$data\controller_ports.dat" 'players'
    Write-TestFile "$data\keyboard_bindings.dat" 'keyboard'
    Write-TestFile "$data\Test gamepad.controller" 'pad'
    Write-TestFile "$data\Cache\compiled" 'cache'
    Write-TestFile "$data\Logs\session.log" 'log'
    Write-TestFile "$github\OfflineData\Install\sentinel" 'private installation'
    Write-TestFile "$github\.quiver-version" 'v0.4.1'
    Invoke-SetupAttempt $github
    Assert-File "$data\$save" 'RKSD0006-progress'
    Assert-File "$data\Config.toml" $config
    $archives = @(Get-ChildItem -LiteralPath "$local\MKWiiRecomp\Quiver" -Filter Profile.zip -Recurse -File)
    if ($archives.Count -ne 1) { throw 'Expected one per-install recovery ZIP' }
    $archive = [IO.Compression.ZipFile]::OpenRead($archives[0].FullName)
    try {
        if ($archive.Entries.Count -ne 6 -or !$archive.GetEntry($save.Replace('\','/'))) { throw 'Incorrect backup contents' }
    } finally { $archive.Dispose() }

    # Moving from the GitHub install to the catalog must leave the source intact.
    $lock = [IO.File]::Open("$github\OfflineData\session.lock",'Open','Read','None')
    try { Invoke-SetupAttempt $catalog 'Close the original MKWiiRecomp' }
    finally { $lock.Dispose() }
    if (Test-Path -LiteralPath "$catalog\OfflineData\UserData") { throw 'Imported an in-use profile' }
    Invoke-SetupAttempt $catalog
    $target = "$catalog\OfflineData\UserData"
    Assert-File "$target\$save" 'RKSD0006-progress'
    Assert-File "$target\controller_ports.dat" 'players'
    Assert-File "$target\keyboard_bindings.dat" 'keyboard'
    Assert-File "$target\Test gamepad.controller" 'pad'
    Assert-File "$target\NAND\ghost\lap.rkg" 'ghost'
    if ((Test-Path -LiteralPath "$target\Cache") -or (Test-Path -LiteralPath "$catalog\OfflineData\Install")) {
        throw 'A cache or installation leaked into the new profile'
    }
    Write-TestFile "$target\$save" 'RKSD0006-newer'
    Invoke-SetupAttempt $catalog
    Assert-File "$target\$save" 'RKSD0006-newer'
    Assert-File "$data\$save" 'RKSD0006-progress'
    # A timestamp-only setup and a truncated live save must both leave the good copies intact.
    [IO.File]::SetLastWriteTimeUtc("$target\Config.toml", [DateTime]::UtcNow.AddDays(-1))
    Invoke-SetupAttempt $catalog
    Write-TestFile "$target\$save" 'damaged'
    Invoke-SetupAttempt $catalog
    Assert-File "$target\$save" 'damaged'
    $older = @(Get-ChildItem -LiteralPath "$local\MKWiiRecomp\Quiver" -Filter Previous.zip -Recurse -File)
    if ($older.Count -ne 1) { throw 'Previous backup count' }
    $prior = [IO.Compression.ZipFile]::OpenRead($older[0].FullName)
    try {
        $reader = [IO.StreamReader]::new($prior.GetEntry($save.Replace('\','/')).Open())
        try { if ($reader.ReadToEnd() -cne 'RKSD0006-progress') { throw 'Valid previous save replaced' } }
        finally { $reader.Dispose() }
    } finally { $prior.Dispose() }

    # Simulate removal of the app folder contents followed by a fresh extraction.
    [IO.Directory]::Move("$catalog\OfflineData", "$root\old-catalog")
    Invoke-SetupAttempt $catalog
    Assert-File "$target\$save" 'RKSD0006-newer'
    Assert-File "$target\Config.toml" $config
    # A UserData-only restore made by Quiver takes priority over our own backup.
    [IO.Directory]::Move("$catalog\OfflineData", "$root\recovered")
    Write-TestFile "$target\$save" 'RKSD0006-chosen'
    Invoke-SetupAttempt $catalog
    Assert-File "$target\$save" 'RKSD0006-chosen'
    if (Test-Path -LiteralPath "$target\Config.toml") { throw 'Profiles were merged' }
    [IO.Directory]::Move("$catalog\OfflineData", "$root\manual-restore")
    Write-TestFile "$target\unrelated" 'leave alone'
    Invoke-SetupAttempt $catalog 'not owned by this launcher'
    Assert-File "$target\unrelated" 'leave alone'
    Assert-File "$portable\OfflineData\UserData\Config.toml" 'standalone'
    Write-Output 'Verified in-place profile preservation, Quiver migration, reinstall, manual restores and standalone isolation.'
} finally {
    $env:LOCALAPPDATA = $original
    # The packaging stage owns the scratch directory and cleans it up.
}
