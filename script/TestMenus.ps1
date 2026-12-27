# Opens every menu of the already built Windows version at several window shapes (see TestMenus.bat).
#
# Each shape runs in its own copy of the game (script\testruns\menus\run_<size>\), so the saves and
# settings in bin\ are never touched and the shapes can run at the same time.  source\MenuTest.h has the
# command line options it uses.  Exit code 0 = everything was on the screen, 1 = something wasn't.
param(
	[string[]]$Sizes = @('1024x768', '1365x768', '1670x768', '1024x1365'),   # 4:3, 16:9, iPhone, tall
	[string[]]$Menus = @('main', 'about', 'options', 'dmod', 'browse', 'load', 'readtext', 'url', 'install',
		'popup1', 'popup2', 'popup3', 'log', 'loading', 'game', 'pause',
		'options -touch', 'game -touch', 'game -touch -iconsleft', 'game -touch -zoomview', 'pause -touch', 'debug -nowarning')
)
$ErrorActionPreference = 'Stop'
# "powershell -File" hands over a list as one string
$Sizes = @($Sizes | ForEach-Object { $_ -split ',' })
$Menus = @($Menus | ForEach-Object { $_ -split ',' })

$bin = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\bin'))
$out = Join-Path $PSScriptRoot 'testruns\menus'
$exe = Join-Path $bin 'winRTDink_Release GL.exe'
if (-not (Test-Path -LiteralPath $exe)) { Write-Host "ERROR: $exe not found. Build it first, see AGENTS.md."; exit 1 }
New-Item -ItemType Directory -Force $out | Out-Null

$job = {
	param($size, $menus, $bin, $out, $exe)
	Add-Type -AssemblyName System.Drawing
	$dir = Join-Path $out "run_$size"
	New-Item -ItemType Directory -Force $dir | Out-Null
	foreach ($d in 'audio', 'interface', 'dink')
	{
		# no saves: the load menu should always look the same
		robocopy (Join-Path $bin $d) (Join-Path $dir $d) /E /NJH /NJS /NP /NFL /NDL /XF 'save*.dat' 'quicksave*' 'autosave*' 'continue_state*' | Out-Null
		if ($LASTEXITCODE -ge 8) { throw "copying $d failed" }
	}
	Copy-Item -LiteralPath $exe (Join-Path $dir 'dink_menutest.exe') -Force
	foreach ($f in 'fmod.dll', 'zlibwapi.dll', 'libcurl-x64.dll', 'curl-ca-bundle.crt', 'version_history.txt')
	{
		Copy-Item -LiteralPath (Join-Path $bin $f) $dir -Force
	}
	foreach ($n in 1..4)
	{
		$dmod = Join-Path $dir "dmods\menutest$n"
		New-Item -ItemType Directory -Force $dmod | Out-Null
		$title = ('A Quest', 'Mystery Island', 'The Quest With A Rather Long Name', 'Fourth Quest')[$n - 1]
		Set-Content -LiteralPath "$dmod\dmod.diz" "$title v1.$n`r`n`r`nby Tester`r`n`r`nA long epic quest with new monsters, spells and a lot of walking about in the woods, or so they say."
		[IO.File]::WriteAllBytes("$dmod\dink.dat", (New-Object byte[] 100))
	}

	foreach ($menu in $menus)
	{
		foreach ($f in 'save.dat', 'state.dat', 'menutest.txt', 'shot.bmp', 'dink\continue_state.dat')
		{
			if (Test-Path -LiteralPath "$dir\$f") { Remove-Item -LiteralPath "$dir\$f" -Force }
		}
		$ms = if ($menu -match '^pause') { 8500 } elseif ($menu -match '^(game|browse)') { 7000 } else { 3500 }
		$parms = "-window -skip -nofocus -winsize $size -showmenu $menu -checklayout $($ms - 500) -autoscreenshot shot.bmp $ms -autoquit"
		if ($menu -match '^(browse|install)') { $parms += ' -autoscreenshotfps 62' }   # they wait for the network
		$p = Start-Process -FilePath "$dir\dink_menutest.exe" -ArgumentList $parms -WorkingDirectory $dir -PassThru
		$result = 'no result'
		if (-not $p.WaitForExit(60000)) { $p.Kill(); $result = 'did not finish' }
		elseif (Test-Path -LiteralPath "$dir\menutest.txt") { $result = (Get-Content -Raw -LiteralPath "$dir\menutest.txt").Trim() }

		$picture = Join-Path $out (($menu -replace ' -', '_') + "_$size.png")
		if (Test-Path -LiteralPath "$dir\shot.bmp")
		{
			$im = [Drawing.Image]::FromFile("$dir\shot.bmp")
			if ("$($im.Width)x$($im.Height)" -ne $size) { $result = "the picture is $($im.Width)x$($im.Height)`n$result" }
			$im.Save($picture, [Drawing.Imaging.ImageFormat]::Png)
			$im.Dispose()
		}
		else { $result = "no picture`n$result" }
		[pscustomobject]@{ Size = $size; Menu = $menu; Pass = ($result -match '^SUMMARY: PASS'); Result = $result }
	}
}

Write-Host "Opening $($Menus.Count) menus at $($Sizes.Count) window shapes (small windows open behind the others)..."
$jobs = foreach ($s in $Sizes) { Start-Job -ScriptBlock $job -ArgumentList $s, $Menus, $bin, $out, $exe }
$results = @($jobs | Wait-Job | Receive-Job)
$jobs | Remove-Job
$failed = @($results | Where-Object { -not $_.Pass })
$failed | ForEach-Object { Write-Host "FAIL $($_.Menu) at $($_.Size):`n$($_.Result)`n" }
$expected = $Menus.Count * $Sizes.Count
$ok = ($failed.Count -eq 0 -and $results.Count -eq $expected)
$summary = "MENU TEST: $(if ($ok) { 'PASS' } else { 'FAIL' }) ($($results.Count - $failed.Count)/$expected)"
$results | ForEach-Object { "$(if ($_.Pass) { 'PASS' } else { 'FAIL' }) $($_.Menu) $($_.Size)" } | Set-Content (Join-Path $out 'menu_results.txt')
Add-Content (Join-Path $out 'menu_results.txt') $summary
Write-Host "Pictures: $out"
Write-Host $summary
exit $(if ($ok) { 0 } else { 1 })
