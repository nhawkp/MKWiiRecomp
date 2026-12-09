[CmdletBinding()]
param(
    [Parameter(Mandatory)][string[]]$Entries,
    [switch]$Toolkit
)
$ErrorActionPreference = 'Stop'
# Check archive-relative names, including directory entries, before a package is published.
# The upstream installer is pinned by hash. Its inventory is also verified after overlaying fork sources.
$disc = '\.(iso|wbfs|wbf[0-9]+|rvz|gcm|gcz|wia|ciso|nkit|wad|dol|rel|szs|brres|brstm|rkg|tik|tmd)$'
$privateFile = '(^|/)(main\.dol|boot\.bin|bi2\.bin|fst\.bin|apploader\.img|rksys\.dat|keys\.bin|key\.bin|otp\.bin|seeprom\.bin|nand\.bin|common[-_]key(\.bin)?|title\.key|title\.tik|title\.tmd)$'
foreach ($entry in $Entries) {
    $path = $entry.Replace('\','/').TrimEnd('/')
    if ($path -match $disc -or $path -match $privateFile -or
        $path -match '(^|/)(OfflineData|GameAssets|UserData)(/|$)' -or
        $path -match '^(BuildWorkspace/)?(generated|Assets)(/|$)' -or
        $path -match '(^|/)(WiiCompiled|RetroRewind)\.exe$' -or
        $path -match '(^|/)(\.\.|[A-Za-z]:)(/|$)' -or $path.StartsWith('/')) {
        throw "Player or unexpected content in the distribution: $entry"
    }
    if ($Toolkit -and ($path -match '^BuildWorkspace/(Assets|generated|build|native-build)(/|$)' -or
                       $path -match '(^|/)MKWiiRecomp\.exe$')) {
        throw "Locally generated game content in the toolkit: $entry"
    }
    if (!$Toolkit -and $path -match '(^|/)MKWiiRecomp\.exe$' -and $path -ine 'MKWiiRecomp.exe') {
        throw "Unexpected native game in the player package: $entry"
    }
}
