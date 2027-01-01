# Opens every menu of the already built Windows version at several window shapes (see TestMenus.bat).
#
# Each shape runs in its own copy of the game (script\testruns\menus\run_<size>\), so the saves and
# settings in bin\ are never touched and the shapes can run at the same time.  source\MenuTest.h has the
# command line options it uses.  Exit code 0 = everything was on the screen, 1 = something wasn't.
param(
	# 4:3, 16:9, iPhone, tall, and phones with a camera cutout and round corners (see -notch in MenuTest.h)
	[string[]]$Sizes = @('1024x768', '1365x768', '1670x768', '1024x1365', '1670x768-island', '1662x768-wide', '1706x768-hole'),
	[string[]]$Menus = @('main', 'main -press About 3200', 'about', 'options', 'dmod', 'browse', 'load', 'readtext', 'url', 'install',
		'popup1', 'popup2', 'popup3', 'log', 'loading', 'loadinglong', 'loadinglongest', 'game', 'pause',
		'options -touch', 'game -touch', 'game -touch -iconsleft', 'game -touch -zoomview', 'game -touch -viewprompt', 'game -touch -chat', 'game -touch -chat -zoomview', 'pause -touch', 'debug -nowarning')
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

# When a button on the main menu is pressed, it slides out to the right while the next menu slides in from
# the left.  Finds the main menu's logo (from the picture of the resting menu) in the picture taken halfway.
# Returns the average color difference at the best place, it's a high number if something covers the menu.
$slideCheck = {
	param($restFile, $slideFile)
	Add-Type -AssemblyName System.Drawing
	$rest = New-Object Drawing.Bitmap $restFile
	$slide = New-Object Drawing.Bitmap $slideFile
	$w = $rest.Width; $h = $rest.Height; $best = 999.0
	for ($d = [int]($w * 0.55); $d -le $w * 0.67; $d++)
	{
		$sum = 0; $n = 0
		foreach ($yPart in 0.1, 0.14, 0.18, 0.22, 0.26, 0.3)
		{
			for ($x = $d + 10; $x -lt $w - 5; $x += 12)
			{
				$a = $slide.GetPixel($x, [int]($h * $yPart)); $b = $rest.GetPixel($x - $d, [int]($h * $yPart))
				$sum += [Math]::Abs($a.R - $b.R) + [Math]::Abs($a.G - $b.G) + [Math]::Abs($a.B - $b.B); $n++
			}
		}
		if ($sum / $n -lt $best) { $best = $sum / $n }
	}
	$rest.Dispose(); $slide.Dispose()
	$best
}

$job = {
	param($size, $menus, $bin, $out, $exe, $slideCheck)
	Add-Type -AssemblyName System.Drawing
	$pixels, $notch = $size -split '-'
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
		$ms = if ($menu -match '^pause') { 8500 } elseif ($menu -match '^(game|browse)') { 7500 } else { 3500 }
		$parms = "-window -skip -nofocus -winsize $pixels -showmenu $menu -checklayout $($ms - 500) -autoscreenshot shot.bmp $ms -autoquit"
		if ($notch) { $parms += " -notch $notch" }
		if ($menu -match '^(browse|install)') { $parms += ' -autoscreenshotfps 62' }   # they wait for the network
		$p = Start-Process -FilePath "$dir\dink_menutest.exe" -ArgumentList $parms -WorkingDirectory $dir -PassThru
		$result = 'no result'
		if (-not $p.WaitForExit(60000)) { $p.Kill(); $result = 'did not finish' }
		elseif (Test-Path -LiteralPath "$dir\menutest.txt") { $result = (Get-Content -Raw -LiteralPath "$dir\menutest.txt").Trim() }

		$picture = Join-Path $out (($menu -replace ' -', '_') + "_$size.png")
		if (Test-Path -LiteralPath "$dir\shot.bmp")
		{
			$im = [Drawing.Image]::FromFile("$dir\shot.bmp")
			if ("$($im.Width)x$($im.Height)" -ne $pixels) { $result = "the picture is $($im.Width)x$($im.Height)`n$result" }
			$im.Save($picture, [Drawing.Imaging.ImageFormat]::Png)
			$im.Dispose()
		}
		else { $result = "no picture`n$result" }
		if ($menu -match '^main -press' -and -not $notch -and $result -match '^SUMMARY: PASS')
		{
			$rest = Join-Path $out "main_$size.png"
			if ($menus -notcontains 'main') { $result = "add main to -Menus, the slide is compared with it`n$result" }
			else
			{
				$difference = & ([scriptblock]::Create($slideCheck)) $rest $picture
				if ($difference -gt 12) { $result = "the main menu isn't visible while it slides out (difference $difference)`n$result" }
			}
		}
		[pscustomobject]@{ Size = $size; Menu = $menu; Pass = ($result -match '^SUMMARY: PASS'); Result = $result }
	}
}

Write-Host "Opening $($Menus.Count) menus at $($Sizes.Count) window shapes (small windows open behind the others)..."
$jobs = foreach ($s in $Sizes) { Start-Job -ScriptBlock $job -ArgumentList $s, $Menus, $bin, $out, $exe, "$slideCheck" }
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
