<#
Puts release files on rtsoft.com without ever leaving a half-written or unchecked file live.
Called by UploadWindowsVersion.bat, UploadMacVersion.bat, UploadFlatpakVersion.bat,
UploadVersionsFile.bat and html5\UploadToWebsite.bat.

  1. copy everything to a staging folder outside the web root (~/dink_release_staging/<stamp>)
  2. compare SHA-256 there with the local files
  3. copy the live files to ~/dink_release_backups/<stamp>/<RemoteDir> and compare them
  4. rename the staged files over the live ones, in the order given (pages last)
  5. download every file from its public URL and compare again

Nothing live changes before step 4. Backups are never deleted by this script; the restore
commands are printed at the end. -DryRun (or UPLOAD_DRYRUN=1) checks the local side, prints what
would happen and contacts nothing. Works in Windows PowerShell 5.1.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$LocalDir,
    [Parameter(Mandatory)][string]$Files,          # comma separated, relative to LocalDir, uploaded in this order
    [Parameter(Mandatory)][string]$RemoteDir,      # relative to the account's home
    [string]$PublicUrl = '',                       # empty skips step 5
    [string]$RequireLive = '',                     # comma separated: these must already be live and match LocalDir
    [switch]$RequireSignature,                     # .exe files need a valid timestamped signature
    [string]$InstallTests = '',                    # comma separated, one per file: folders in testruns\ whose
                                                   # install_results.txt must be a full pass with exactly that file
    [string]$SshTarget = 'rtsoft@rtsoft.com',
    [switch]$DryRun
)

#started from PowerShell 7 (through a .bat) this gets that version's module path, and Get-FileHash isn't found
$env:PSModulePath = "$PSHOME\Modules;$env:PSModulePath"

$ErrorActionPreference = 'Stop'
if ($env:UPLOAD_DRYRUN) { $DryRun = $true }
$sshOptions = @('-o', 'BatchMode=yes', '-o', 'ConnectTimeout=15')

# every remote name ends up in a shell command, so only plain relative names get through
function Assert-PlainPath([string]$path) {
    if ($path -notmatch '^[A-Za-z0-9_][A-Za-z0-9._-]*(/[A-Za-z0-9_][A-Za-z0-9._-]*)*$') { throw "Refusing the path '$path'." }
}
function Invoke-Remote([string]$command) {
    $reply = & ssh.exe -n @sshOptions $SshTarget $command
    if ($LASTEXITCODE -ne 0) { throw "Remote command failed (exit $LASTEXITCODE): $command" }
    return $reply
}
function Get-LocalHash([string]$path) { (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant() }

$swapping = $false
$stamp = (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + [Guid]::NewGuid().ToString('N').Substring(0, 6)
$staging = "dink_release_staging/$stamp"
$backup = "dink_release_backups/$stamp/$RemoteDir"
$restore = @()
try {
    Assert-PlainPath $RemoteDir
    $LocalDir = (Resolve-Path -LiteralPath $LocalDir).Path
    $items = @()
    foreach ($name in ($Files -split ',')) {
        $name = $name.Trim().Replace('\', '/')
        Assert-PlainPath $name
        $local = Join-Path $LocalDir $name
        if (-not (Test-Path -LiteralPath $local -PathType Leaf)) { throw "Missing file: $local" }
        if ((Get-Item -LiteralPath $local).Length -eq 0) { throw "Empty file: $local" }
        if ($RequireSignature -and $name -like '*.exe') {
            $signature = Get-AuthenticodeSignature -LiteralPath $local
            if ($signature.Status -ne 'Valid' -or -not $signature.TimeStamperCertificate) { throw "No valid timestamped signature on $local ($($signature.Status))." }
        }
        $items += [pscustomobject]@{ Name = $name; Local = $local; Hash = Get-LocalHash $local; Size = (Get-Item -LiteralPath $local).Length
            Staged = "$staging/f$($items.Count)"; Live = "$RemoteDir/$name"; Backup = "$backup/$name" }
    }
    if ($InstallTests) {
        $tests = @($InstallTests -split ',' | ForEach-Object { $_.Trim() })
        if ($tests.Count -ne $items.Count) { throw "$($items.Count) files but $($tests.Count) install tests." }
        for ($i = 0; $i -lt $items.Count; $i++) {
            $results = Join-Path $PSScriptRoot "testruns\$($tests[$i])\install_results.txt"
            $lines = @(if (Test-Path -LiteralPath $results) { Get-Content -LiteralPath $results })
            $problem = if (-not $lines) { 'has not been run' }
                elseif ($lines -notcontains "PACKAGE_SHA256: $($items[$i].Hash)") { 'was run with a different build of it' }
                elseif ($lines -match '^RESULT: .* SKIP') { 'skipped checks (a test build)' }
                elseif ($lines -match '^RESULT: \S+ FAIL' -or -not ($lines -match '^SUMMARY: PASS')) { 'did not pass' }
                else { '' }
            if ($problem) { throw "The install test of $($items[$i].Name) $problem ($results). Run the TestInstall script for it." }
        }
        Write-Host 'Install tests: passed with exactly these files.'
    }
    Write-Host "Target: ${SshTarget}:$RemoteDir"
    $items | ForEach-Object { Write-Host ('  {0}  {1:N0} bytes  sha256 {2}' -f $_.Name, $_.Size, $_.Hash) }

    $needed = @()
    foreach ($name in ($RequireLive -split ',' | Where-Object { $_ })) {
        Assert-PlainPath $name
        $local = Join-Path $LocalDir $name
        if (-not (Test-Path -LiteralPath $local -PathType Leaf)) { throw "Missing file: $local" }
        $needed += [pscustomobject]@{ Name = $name; Hash = Get-LocalHash $local }
    }

    if ($DryRun) {
        if ($needed) { Write-Host "Would first check that these are live: $($needed.Name -join ', ')" }
        Write-Host 'DRY RUN: nothing was sent.'
        exit 0
    }

    foreach ($file in $needed) {
        $reply = Invoke-Remote "sha256sum $RemoteDir/$($file.Name)"
        if (("$reply" -split '\s+')[0] -ne $file.Hash) { throw "$($file.Name) on the server is not the local build. Upload it first." }
    }

    Write-Host '[1/5] Copying to staging...'
    $needKB = [long](($items | Measure-Object Size -Sum).Sum / 1024) * 2 + 1048576
    Invoke-Remote "test `$(df -Pk . | tail -1 | awk '{print `$4}') -gt $needKB" | Out-Null
    Invoke-Remote "test -d $RemoteDir && mkdir -p $staging" | Out-Null
    foreach ($item in $items) {
        & scp.exe -q @sshOptions $item.Local "${SshTarget}:$($item.Staged)"
        if ($LASTEXITCODE -ne 0) { throw "Copy failed (exit $LASTEXITCODE): $($item.Name)" }
    }

    Write-Host '[2/5] Checking the copies...'
    foreach ($item in $items) {
        $reply = Invoke-Remote "sha256sum $($item.Staged)"
        if (("$reply" -split '\s+')[0] -ne $item.Hash) { throw "The staged copy of $($item.Name) doesn't match." }
    }

    Write-Host "[3/5] Backing up the live files to ~/$backup ..."
    foreach ($item in $items) {
        $dir = $item.Backup -replace '/[^/]+$', ''
        $reply = Invoke-Remote "if [ -e $($item.Live) ]; then mkdir -p $dir && cp -p $($item.Live) $($item.Backup) && cmp $($item.Live) $($item.Backup) && echo saved; else echo new; fi"
        if ("$reply" -eq 'saved') { $restore += "ssh $SshTarget cp -p $($item.Backup) $($item.Live)" }
        elseif ("$reply" -ne 'new') { throw "Backup of $($item.Name) gave an unexpected reply: $reply" }
    }

    Write-Host '[4/5] Swapping the new files in...'
    $swap = foreach ($item in $items) {
        $dir = $item.Live -replace '/[^/]+$', ''
        "mkdir -p $dir && chmod 644 $($item.Staged) && mv -f $($item.Staged) $($item.Live)"
    }
    $swapping = $true
    Invoke-Remote (($swap -join ' && ') + " && rmdir $staging") | Out-Null

    if ($PublicUrl) {
        Write-Host '[5/5] Downloading the public copies...'
        foreach ($item in $items) {
            $download = [IO.Path]::GetTempFileName()
            try {
                & curl.exe -sSf --max-time 900 -o $download "$PublicUrl/$($item.Name)?check=$stamp"
                if ($LASTEXITCODE -ne 0) { throw "Download failed (curl exit $LASTEXITCODE): $PublicUrl/$($item.Name)" }
                if ((Get-LocalHash $download) -ne $item.Hash) { throw "$PublicUrl/$($item.Name) is not the file that was uploaded." }
            }
            finally { [IO.File]::Delete($download) }
        }
    }
    else { Write-Host '[5/5] No public URL given, download check skipped.' }
    Write-Host 'UPLOAD OK.'
    if ($restore) { Write-Host 'To put the previous files back:'; $restore | ForEach-Object { Write-Host "  $_" } }
    exit 0
}
catch {
    Write-Host "ERROR: $($_.Exception.Message)"
    if ($swapping) {
        Write-Host 'The live files may have changed. To put the previous ones back:'
        $restore | ForEach-Object { Write-Host "  $_" }
    }
    else { Write-Host 'The live files were not touched.' }
    exit 1
}
