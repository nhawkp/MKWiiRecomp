[CmdletBinding()]
param([Parameter(Mandatory)][string]$AppDirectory)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$app = (Resolve-Path -LiteralPath $AppDirectory).Path
$exe = Join-Path $app 'MKWiiRecomp.exe'
$profile = Join-Path $app 'OfflineData'
$save = Join-Path $profile 'UserData\NAND\title\00010004\524d4345\data\rksys.dat'
$native = Join-Path $profile 'Install\Base\MKWiiRecomp.exe'

function Read-Record([string]$message) {
    $value = (Read-Host $message).Trim()
    if ($value -notmatch '^(\d{1,2}):([0-5]\d)\.(\d{3})$') { throw 'A finishing time in m:ss.mmm format is required.' }
    return ('{0}:{1}.{2}' -f [int]$Matches[1],$Matches[2],$Matches[3])
}
function Read-SaveEvidence {
    $file = Get-Item -LiteralPath $save
    $stream = [IO.File]::OpenRead($file.FullName)
    try {
        $header = New-Object byte[] 8
        if ($stream.Read($header,0,8) -ne 8 -or [Text.Encoding]::ASCII.GetString($header) -cne 'RKSD0006') {
            throw 'The NTSC-U rksys.dat does not have the Mario Kart Wii save header.'
        }
    } finally { $stream.Dispose() }
    return [ordered]@{ Bytes = $file.Length; SHA256 = (Get-FileHash -LiteralPath $file.FullName).Hash }
}

if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw "Extract the Windows package first: $app" }
if (Test-Path -LiteralPath $profile) { throw 'This test needs a fresh extraction folder. Your existing profile was left alone.' }
if ((Read-Host 'Is this a fresh Windows installation with neither Dolphin nor Wheel Wizard installed? [yes/no]') -ne 'yes') {
    throw 'The clean-Windows condition has not been established.'
}
Write-Host 'Select your RMCE01 disc, create a license, and finish all three laps of a Luigi Circuit Time Trial.'
Write-Host 'Note the total time, allow the save to finish, and exit using the game window.'
$first = Start-Process -FilePath $exe -WorkingDirectory $app -Wait -PassThru
if ($first.ExitCode -ne 0) { throw "First launch exited with code $($first.ExitCode)." }
$time1 = Read-Record 'Finishing time from the first run (m:ss.mmm)'
$before = Read-SaveEvidence
if (Test-Path -LiteralPath (Join-Path $profile 'Build\Base\MKWiiRecomp.exe')) {
    $native = Join-Path $profile 'Build\Base\MKWiiRecomp.exe'
}
$build = Get-FileHash -LiteralPath $native
$builtAt = (Get-Item -LiteralPath $native).LastWriteTimeUtc
$logs = Join-Path $profile 'LauncherLogs'
$setups = @(Get-ChildItem -LiteralPath $logs -Filter 'setup-*.log').Count
Write-Host 'MKWiiRecomp will now launch with no arguments. Open the same license and Luigi Circuit record.'
Write-Host 'Note the displayed best time and exit the game.'
$second = Start-Process -FilePath $exe -WorkingDirectory $app -Wait -PassThru
if ($second.ExitCode -ne 0) { throw "Relaunch exited with code $($second.ExitCode)." }
$time2 = Read-Record 'Best time actually displayed after relaunch (m:ss.mmm)'
$after = Read-SaveEvidence
if ($time1 -cne $time2) { throw "The first-run record $time1 differs from the reloaded record $time2." }
if ((Get-FileHash -LiteralPath $native).Hash -ne $build.Hash -or
    (Get-Item -LiteralPath $native).LastWriteTimeUtc -ne $builtAt -or
    @(Get-ChildItem -LiteralPath $logs -Filter 'setup-*.log').Count -ne $setups) {
    throw 'The game build or setup log count changed during the second launch.'
}
$report = [ordered]@{ Result = 'Pass'; Method = 'Operator-observed in-game record plus disk checks';
    CleanWindowsAttested = $true; OS = [Environment]::OSVersion.VersionString; Region = 'RMCE01';
    Course = 'Luigi Circuit'; FirstTime = $time1; ReloadedTime = $time2;
    FirstSave = $before; ReloadedSave = $after; BaseExecutableSHA256 = $build.Hash;
    CompletedUtc = [DateTime]::UtcNow.ToString('o') }
$path = Join-Path $logs ('race-acceptance-' + [guid]::NewGuid().ToString('N') + '.json')
$report | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $path -Encoding UTF8
Write-Host "Passed. Evidence: $path"
