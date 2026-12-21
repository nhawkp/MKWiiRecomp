[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Player,
    [Parameter(Mandatory)][string]$Setup,
    [Parameter(Mandatory)][string]$Scratch
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

# The package stage owns this test directory. Only synthetic input is used.
$app = Join-Path $Scratch ('Update test ' + [guid]::NewGuid().ToString('N'))
$null = [IO.Directory]::CreateDirectory("$app\Tools")
Copy-Item -LiteralPath $Player -Destination $app
$root = Join-Path $app 'OfflineData'
$install = Join-Path $root 'Install'
$data = Join-Path $install 'GameAssets\DATA'
$errFile = Join-Path $app 'update.err'
function Assert-UpdateFailure([string]$Expected) {
    $process = Start-Process -FilePath "$app\MKWiiRecomp.exe" -WorkingDirectory $app -WindowStyle Hidden -Wait -PassThru -ArgumentList '--update' -RedirectStandardError $errFile
    $errorText = [IO.File]::ReadAllText($errFile)
    if ($process.ExitCode -ne 1 -or !$errorText.Contains($Expected)) { throw "Expected '$Expected'. Got $errorText" }
}

Assert-UpdateFailure 'finish setup'
if (Test-Path -LiteralPath $root) { throw 'An unattended update created a new profile.' }

$null = [IO.Directory]::CreateDirectory("$data\sys")
$null = [IO.Directory]::CreateDirectory("$data\files\rel")
$null = [IO.Directory]::CreateDirectory("$root\UserData")
[IO.File]::WriteAllText("$root\.mkwii-recomp", "MKWiiRecomp / RMCE01 / 1" + [char]10)
[IO.File]::WriteAllText("$install\install-state.json", '{}')
[IO.File]::WriteAllText("$root\UserData\controller_ports.dat", 'keep')
[IO.File]::WriteAllText("$app\Tools\WiiCompiled-Setup.exe", 'incorrect package')
Assert-UpdateFailure 'build tools do not match'
Copy-Item -LiteralPath $Setup -Destination "$app\Tools\WiiCompiled-Setup.exe" -Force

# No external disc reader is present. Repair is offered only after the
# authenticated installer rejects the local files, before it publishes anything.
Assert-UpdateFailure 'Choose your disc to repair'
[IO.File]::WriteAllText("$data\sys\fst.bin", 'fixture')
[IO.File]::WriteAllText("$data\sys\boot.bin", 'RMCE01')
[IO.File]::WriteAllText("$data\sys\main.dol", 'wrong input')
[IO.File]::WriteAllText("$data\files\rel\StaticR.rel", 'wrong input')
Assert-UpdateFailure 'Choose your disc to repair'
if ((Test-Path -LiteralPath "$install\BuildWorkspace") -or (Test-Path -LiteralPath "$install\Base") -or
    [IO.File]::ReadAllText("$install\install-state.json") -cne '{}' -or
    [IO.File]::ReadAllText("$root\UserData\controller_ports.dat") -cne 'keep') {
    throw 'A failed update modified the installation or settings.'
}
Write-Output 'Verified missing installs, package mismatch, missing files and invalid game inputs.'
