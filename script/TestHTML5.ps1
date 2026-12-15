# ============================================================
#  Dink Smallwood HD - HTML5 automated smoke test
#
#  Serves the built web version (html5\RTDink.html, build it first with
#  html5\build_release.bat nopause) from a tiny local HTTP server, opens it
#  in headless Edge with ?parms=-autotest, and waits for the game to POST
#  its screenshots and autotest_results.txt back (the results file is the
#  "finished" signal).  Artifacts land in script\testruns\html5\.
#  Edge runs with its own throwaway profile, never the user's.
#
#  Usage: powershell -File TestHTML5.ps1 [-ShowBrowser] [-TimeoutSec 720]
#  Exits 0 on SUMMARY: PASS, 1 otherwise.  TestHTML5.bat wraps this.
# ============================================================
param(
    [switch]$ShowBrowser,      # run Edge headed, for debugging
    [int]$TimeoutSec = 720     # the game's own watchdog is 10 minutes
)

$ErrorActionPreference = 'Stop'
$pageDir = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\html5'))
$pageName = 'RTDink.html'
$outDir = Join-Path $PSScriptRoot 'testruns\html5'
$artifacts = @('autotest_mainmenu.png', 'autotest_newgame.png', 'autotest_results.txt')

if (-not (Test-Path (Join-Path $pageDir $pageName)))
{
    Write-Host "ERROR: $pageDir\$pageName not found. Build first: html5\build_release.bat nopause"
    exit 1
}

$edge = $null
foreach ($p in "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe")
{
    if (Test-Path $p) { $edge = $p; break }
}
if (-not $edge) { Write-Host 'ERROR: msedge.exe not found'; exit 1 }

New-Item -ItemType Directory -Force $outDir | Out-Null
foreach ($a in $artifacts)
{
    $old = Join-Path $outDir $a
    if (Test-Path -LiteralPath $old) { Remove-Item -LiteralPath $old }
}

$mime = @{ '.html' = 'text/html'; '.js' = 'text/javascript'; '.wasm' = 'application/wasm'; '.data' = 'application/octet-stream'
           '.png' = 'image/png'; '.txt' = 'text/plain'; '.json' = 'application/json'; '.css' = 'text/css'
           '.webmanifest' = 'application/manifest+json'; '.ico' = 'image/x-icon' }

$port = Get-Random -Minimum 40000 -Maximum 59999
$listener = New-Object System.Net.HttpListener
$listener.Prefixes.Add("http://127.0.0.1:$port/")
$listener.Start()

$profileDir = Join-Path ([IO.Path]::GetTempPath()) 'rtdink_autotest_edge'
$url = "http://127.0.0.1:$port/$pageName`?parms=" + [Uri]::EscapeDataString('-autotest')
$edgeArgs = @("--user-data-dir=$profileDir", '--no-first-run', '--disable-extensions', '--no-default-browser-check',
              '--autoplay-policy=no-user-gesture-required', '--window-size=1024,768', $url)
if (-not $ShowBrowser) { $edgeArgs = @('--headless=new') + $edgeArgs }

Write-Host "Running the web autotest in $(if ($ShowBrowser) {'Edge'} else {'headless Edge'}) (~2-3 minutes)..."
$browser = Start-Process -FilePath $edge -ArgumentList $edgeArgs -PassThru
$gotResults = $false
try
{
    $deadline = (Get-Date).AddSeconds($TimeoutSec)
    while ((Get-Date) -lt $deadline -and -not $gotResults)
    {
        $ctxTask = $listener.GetContextAsync()
        while (-not $ctxTask.Wait(500)) { if ((Get-Date) -ge $deadline) { break } }
        if ($ctxTask.Status -ne 'RanToCompletion') { break }
        $ctx = $ctxTask.Result
        $req = $ctx.Request; $resp = $ctx.Response
        try
        {
            if ($req.HttpMethod -eq 'POST' -and $req.Url.AbsolutePath -like '*/autotest_upload')
            {
                $name = $req.QueryString['name']
                if ($artifacts -notcontains $name) { $resp.StatusCode = 400; continue }
                $ms = New-Object System.IO.MemoryStream
                $req.InputStream.CopyTo($ms)
                [IO.File]::WriteAllBytes((Join-Path $outDir $name), $ms.ToArray())
                if ($name -eq 'autotest_results.txt') { $gotResults = $true }
                $resp.StatusCode = 200
            }
            else
            {
                # static files, restricted to the html5 dir
                $rel = [Uri]::UnescapeDataString($req.Url.AbsolutePath.TrimStart('/')).Replace('/', '\')
                $file = [IO.Path]::GetFullPath((Join-Path $pageDir $rel))
                if (-not $file.StartsWith($pageDir + '\')) { $resp.StatusCode = 403 }
                elseif (Test-Path -LiteralPath $file -PathType Leaf)
                {
                    $ext = [IO.Path]::GetExtension($file).ToLower()
                    $resp.ContentType = if ($mime.ContainsKey($ext)) { $mime[$ext] } else { 'application/octet-stream' }
                    $bytes = [IO.File]::ReadAllBytes($file)
                    $resp.ContentLength64 = $bytes.Length
                    $resp.OutputStream.Write($bytes, 0, $bytes.Length)
                }
                else { $resp.StatusCode = 404 }
            }
        }
        catch { }  # a browser that hangs up mid-response must not stop the server
        finally { try { $resp.Close() } catch { } }
    }
}
finally
{
    $listener.Stop(); $listener.Close()
    # kill the whole browser tree; its own profile dir keeps it away from the user's Edge
    & taskkill /PID $browser.Id /T /F 2>$null | Out-Null
}

$results = Join-Path $outDir 'autotest_results.txt'
if (-not $gotResults)
{
    Write-Host "ERROR: the page never uploaded autotest_results.txt within $TimeoutSec s (try -ShowBrowser to watch it; is the html5 build current?)"
    Write-Host 'HTML5 AUTOTEST: FAIL'
    exit 1
}

Write-Host ''
Write-Host '---- autotest_results.txt ----'
Get-Content $results | ForEach-Object { Write-Host $_ }
Write-Host '------------------------------'
Write-Host "Artifacts copied to $outDir"
Write-Host ''
if (Select-String -LiteralPath $results -SimpleMatch 'SUMMARY: PASS' -Quiet)
{
    Write-Host 'HTML5 AUTOTEST: PASS'
    exit 0
}
Write-Host 'HTML5 AUTOTEST: FAIL'
exit 1
