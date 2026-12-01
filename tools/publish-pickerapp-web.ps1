[CmdletBinding()]
param(
    [string]$WebDist,
    [string]$HBuilderCli,
    [ValidatePattern('^[a-zA-Z0-9][a-zA-Z0-9.-]*$')]
    [string]$Server = '175.178.150.204',
    [ValidatePattern('^[a-zA-Z_][a-zA-Z0-9_-]*$')]
    [string]$UserName = 'ubuntu',
    [ValidateRange(1, 65535)]
    [int]$Port = 22,
    [string]$IdentityFile,
    [switch]$PackageOnly
)

$ErrorActionPreference = 'Stop'

function Invoke-ReleaseCommand {
    param([string]$Command, [string[]]$CommandArgs)
    & $Command @CommandArgs
    if ($LASTEXITCODE -ne 0) {
        throw "$Command failed (exit $LASTEXITCODE)."
    }
}

if (-not $WebDist) {
    $project = Join-Path (Split-Path -Parent $PSScriptRoot) 'apps/picker-app'
    $WebDist = Join-Path $project 'unpackage/dist/build/web'
    if (-not $HBuilderCli) {
        $editor = Get-Process -Name HBuilderX -ErrorAction SilentlyContinue | Select-Object -First 1
        if (-not $editor -or -not $editor.Path) {
            throw 'Start HBuilderX or provide its cli.exe using -HBuilderCli.'
        }
        $HBuilderCli = Join-Path (Split-Path -Parent $editor.Path) 'cli.exe'
    }
    $buildStarted = [DateTime]::UtcNow
    Invoke-ReleaseCommand $HBuilderCli @('publish', 'web', '--project', $project, '--webHosting', 'false')
    $builtIndex = Get-Item -LiteralPath (Join-Path $WebDist 'index.html')
    if ($builtIndex.LastWriteTimeUtc -lt $buildStarted.AddSeconds(-1)) {
        throw 'HBuilderX did not produce a fresh Web build.'
    }
}

$WebDist = (Resolve-Path -LiteralPath $WebDist).Path
$index = Get-Content -LiteralPath (Join-Path $WebDist 'index.html') -Encoding utf8 -Raw
$assets = @([regex]::Matches($index, '(?:src|href)="(?:\./|/)?(assets/[a-zA-Z0-9._/-]+\.(?:m?js|css))"') |
    ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
if (-not ($assets -match '\.m?js$') -or -not ($assets -match '\.css$')) {
    throw 'The Web index must reference JavaScript and CSS build assets.'
}
foreach ($asset in $assets) {
    $file = Get-Item -LiteralPath (Join-Path $WebDist $asset)
    if ($file.PSIsContainer -or $file.Length -eq 0) {
        throw "Invalid Web build asset: $asset"
    }
}

$releaseId = '{0}-{1}' -f (Get-Date -Format 'yyyyMMdd-HHmmss'), ([guid]::NewGuid().ToString('N').Substring(0, 8))
$tempDir = Join-Path ([System.IO.Path]::GetTempPath()) "pickerapp-web-$releaseId"
$bundleName = "pickerapp-web-$releaseId.tar.gz"
$bundle = Join-Path $tempDir $bundleName
$webArchive = Join-Path $tempDir 'picker-h5.tar.gz'
$scriptName = 'deploy-pickerapp-web.sh'
$remoteScript = Join-Path $tempDir $scriptName
New-Item -ItemType Directory -Path $tempDir | Out-Null
try {
    Invoke-ReleaseCommand tar.exe @('-czf', $webArchive, '-C', $WebDist, '.')
    $scriptSource = [System.IO.File]::ReadAllText((Join-Path $PSScriptRoot $scriptName))
    [System.IO.File]::WriteAllText($remoteScript, $scriptSource.Replace("`r`n", "`n"), [System.Text.UTF8Encoding]::new($false))
    Invoke-ReleaseCommand tar.exe @('-czf', $bundle, '-C', $tempDir, 'picker-h5.tar.gz', $scriptName)
} finally {
    Remove-Item -LiteralPath $webArchive, $remoteScript -ErrorAction SilentlyContinue
}
Write-Host "Verified Web package: $bundle"
if ($PackageOnly) {
    Write-Output $bundle
    return
}

$sshOptions = @('-F', 'NUL', '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes', '-o', 'ConnectTimeout=10')
if (-not $IdentityFile) {
    $defaultKey = Join-Path ([Environment]::GetFolderPath('UserProfile')) '.ssh/pickerapp-web-deploy'
    if (Test-Path -LiteralPath $defaultKey -PathType Leaf) {
        $IdentityFile = $defaultKey
    }
}
if ($IdentityFile) {
    $sshOptions += @('-o', 'IdentitiesOnly=yes', '-i', (Resolve-Path -LiteralPath $IdentityFile).Path)
}
$target = "${UserName}@${Server}"
$stage = "pickerapp-stage/$releaseId"
$checksum = (Get-FileHash -Algorithm SHA256 -LiteralPath $bundle).Hash.ToLowerInvariant()
Invoke-ReleaseCommand scp.exe ($sshOptions + @('-P', "$Port", $bundle, "${target}:$bundleName"))
$remoteCommand = "umask 077 && cd && printf '%s  %s\n' '$checksum' '$bundleName' | sha256sum -c - && " +
    "mkdir -p pickerapp-stage && mkdir $stage && tar -xzf $bundleName -C $stage && rm -- $bundleName && " +
    "flock -n -o picker-robot-server/.deploy.lock bash $stage/$scriptName $releaseId"
Invoke-ReleaseCommand ssh.exe ($sshOptions + @('-p', "$Port", $target, $remoteCommand))
