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
    [switch]$IncludeServer,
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

function Build-PickerWeb {
    param([string]$Project, [string]$Output)

    if ($HBuilderCli) {
        Invoke-ReleaseCommand $HBuilderCli @('publish', 'web', '--project', $Project, '--webHosting', 'false')
        return
    }

    $builderDir = $env:PICKER_HBUILDERX_DIR
    if (-not $builderDir) {
        $editor = Get-Process -Name HBuilderX -ErrorAction SilentlyContinue | Select-Object -First 1
        $builderDir = if ($editor.Path) { Split-Path -Parent $editor.Path } else { 'E:\Software\HBuilderX' }
    }
    $plugins = Join-Path $builderDir 'plugins'
    $compiler = Join-Path $plugins 'uniapp-cli-vite'
    $node = Join-Path $plugins 'node/node.exe'
    $uni = Join-Path $compiler 'node_modules/@dcloudio/vite-plugin-uni/bin/uni.js'
    if (-not (Test-Path -LiteralPath $node -PathType Leaf) -or -not (Test-Path -LiteralPath $uni -PathType Leaf)) {
        throw 'The HBuilderX Vue 3 compiler was not found. Set PICKER_HBUILDERX_DIR or supply -HBuilderCli.'
    }

    $oldPlugins = $env:UNI_HBUILDERX_PLUGINS
    $oldInput = $env:UNI_INPUT_DIR
    $oldOutput = $env:UNI_OUTPUT_DIR
    Push-Location -LiteralPath $compiler
    try {
        $env:UNI_HBUILDERX_PLUGINS = $plugins
        $env:UNI_INPUT_DIR = $Project
        $env:UNI_OUTPUT_DIR = $Output
        Invoke-ReleaseCommand $node @($uni, 'build', '-p', 'h5')
    } finally {
        $env:UNI_HBUILDERX_PLUGINS = $oldPlugins
        $env:UNI_INPUT_DIR = $oldInput
        $env:UNI_OUTPUT_DIR = $oldOutput
        Pop-Location
    }
}

$repoRoot = Split-Path -Parent $PSScriptRoot
if (-not $PackageOnly) {
    $releasePaths = @('apps/picker-app')
    if ($IncludeServer) {
        $releasePaths += @('server/src', 'server/scripts', 'server/schema.sql', 'server/package.json',
            'server/package-lock.json', 'server/uploads/uxbox/images', 'picker_studio/picker_studio_web/web')
    }
    $pending = git -C $repoRoot status --porcelain --untracked-files=all -- $releasePaths
    if ($LASTEXITCODE -ne 0) {
        throw 'Could not check Git status before publishing.'
    }
    if ($pending) {
        throw "Commit the release source changes before publishing:`n$($pending -join "`n")"
    }
}

if (-not $WebDist) {
    $project = Join-Path $repoRoot 'apps/picker-app'
    $WebDist = Join-Path $project 'unpackage/dist/build/web'
    $buildStarted = [DateTime]::UtcNow
    Build-PickerWeb -Project $project -Output $WebDist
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

if (-not $PackageOnly -and -not $IdentityFile) {
    $defaultKey = Join-Path ([Environment]::GetFolderPath('UserProfile')) '.ssh/pickerapp-web-deploy'
    if (Test-Path -LiteralPath $defaultKey -PathType Leaf) {
        $IdentityFile = $defaultKey
    }
}
if ($IncludeServer) {
    $deploy = @{
        WebDist = $WebDist
        Server = $Server
        UserName = $UserName
        Port = $Port
        IdentityFile = $IdentityFile
        PackageOnly = $PackageOnly
        NonInteractive = $true
    }
    & (Join-Path $PSScriptRoot 'deploy-pickerapp.ps1') @deploy
    return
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
