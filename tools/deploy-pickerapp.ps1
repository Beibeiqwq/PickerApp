[CmdletBinding()]
param(
    [ValidatePattern('^[a-zA-Z0-9][a-zA-Z0-9.-]*$')]
    [string]$Server = '175.178.150.204',
    [ValidatePattern('^[a-zA-Z_][a-zA-Z0-9_-]*$')]
    [string]$UserName = 'ubuntu',
    [ValidateRange(1, 65535)]
    [int]$Port = 22,
    [string]$WebDist,
    [string]$IdentityFile,
    [switch]$NonInteractive,
    [switch]$PackageOnly
)

$ErrorActionPreference = 'Stop'

function Invoke-DeployCommand {
    param([string]$Command, [string[]]$CommandArgs)

    & $Command @CommandArgs
    if ($LASTEXITCODE -ne 0) {
        throw "$Command failed (exit $LASTEXITCODE). Check the output above."
    }
}

$repoRoot = Split-Path -Parent $PSScriptRoot
if (-not $WebDist) {
    $WebDist = Join-Path $repoRoot 'apps/picker-app/unpackage/dist/build/h5'
}
$WebDist = (Resolve-Path -LiteralPath $WebDist).Path
if (-not (Test-Path -LiteralPath (Join-Path $WebDist 'index.html') -PathType Leaf)) {
    throw 'index.html is missing. Publish Web in HBuilderX or pass -WebDist.'
}

$releaseId = '{0}-{1}' -f (Get-Date -Format 'yyyyMMdd-HHmmss'), ([guid]::NewGuid().ToString('N').Substring(0, 8))
$tempDir = Join-Path ([System.IO.Path]::GetTempPath()) "pickerapp-$releaseId"
$bundleName = "pickerapp-$releaseId.tar.gz"
$bundle = Join-Path $tempDir $bundleName
$serverArchive = Join-Path $tempDir 'picker-server.tar.gz'
$webArchive = Join-Path $tempDir 'picker-h5.tar.gz'
$studioArchive = Join-Path $tempDir 'picker-studio-web.tar.gz'
$remoteScript = Join-Path $tempDir 'deploy-pickerapp.sh'
New-Item -ItemType Directory -Path $tempDir | Out-Null

try {
    Invoke-DeployCommand tar.exe @('-czf', $serverArchive, '-C', (Join-Path $repoRoot 'server'),
        'package.json', 'package-lock.json', 'src', 'scripts', 'schema.sql', 'uploads/uxbox/images')
    Invoke-DeployCommand tar.exe @('-czf', $webArchive, '-C', $WebDist, '.')
    Invoke-DeployCommand tar.exe @('-czf', $studioArchive, '-C',
        (Join-Path $repoRoot 'picker_studio/picker_studio_web/web'),
        'index.html', 'studio_access.js', 'ros_logs.js', 'robot_monitor.js')

    $bashSource = [System.IO.File]::ReadAllText((Join-Path $PSScriptRoot 'deploy-pickerapp.sh'))
    [System.IO.File]::WriteAllText($remoteScript, $bashSource.Replace("`r`n", "`n"), [System.Text.UTF8Encoding]::new($false))
    Invoke-DeployCommand tar.exe @('-czf', $bundle, '-C', $tempDir,
        'deploy-pickerapp.sh', 'picker-server.tar.gz', 'picker-h5.tar.gz', 'picker-studio-web.tar.gz',
        '-C', $PSScriptRoot, 'picker-studio.nginx.conf')
} finally {
    Remove-Item -LiteralPath $serverArchive, $webArchive, $studioArchive, $remoteScript -ErrorAction SilentlyContinue
}

Write-Host "Release $releaseId packaged at $bundle"
if ($PackageOnly) {
    Write-Output $bundle
    return
}

# Ignore local SSH aliases so the public port 22 reaches the cloud server.
$sshOptions = @('-F', 'NUL', '-o', 'StrictHostKeyChecking=yes', '-o', 'ConnectTimeout=10')
if ($NonInteractive) {
    $sshOptions += @('-o', 'BatchMode=yes')
}
if ($IdentityFile) {
    $sshOptions += @('-o', 'IdentitiesOnly=yes', '-i', (Resolve-Path -LiteralPath $IdentityFile).Path)
}
$target = "${UserName}@${Server}"
$stage = "pickerapp-stage/$releaseId"
$checksum = (Get-FileHash -Algorithm SHA256 -LiteralPath $bundle).Hash.ToLowerInvariant()
Invoke-DeployCommand scp.exe ($sshOptions + @('-P', "$Port", $bundle, "${target}:$bundleName"))
$run = "umask 077 && cd && printf '%s  %s\n' '$checksum' '$bundleName' | sha256sum -c - && " +
    "mkdir -p pickerapp-stage && mkdir $stage && " +
    "tar -xzf $bundleName -C $stage && rm -- $bundleName && " +
    "flock -n -o picker-robot-server/.deploy.lock bash $stage/deploy-pickerapp.sh $releaseId"
$tty = if ($NonInteractive) { '-T' } else { '-t' }
Invoke-DeployCommand ssh.exe ($sshOptions + @('-p', "$Port", $tty, $target, $run))
