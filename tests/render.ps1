# pwsh tests/render.ps1 [-Check warp,reset] [-Scenes maps.json]
# A list of scenes: [{ "Name": "room", "Steps": [<steps of the Editor's --batch that open it>],
#                      "Cameras": [{ "position": [0, 1, 0], "target": [0, 1, -1], "fov": 60 }] }]
param(
	[string[]]$Check = @('cycles', 'furnace', 'warp', 'dx9', 'debug', 'reset'),
	[string]$Bin = "$PSScriptRoot/../build/bin/Release",
	[string]$Out = "$PSScriptRoot/../build/tests/render",
	[string]$Scenes,
	[string]$Plugins = "$Bin/Plugins",
	# Pictures Cycles made before; without them Blender is started to make them.
	[string]$Reference = "$Out/reference",
	[string]$Blender,
	[int]$Width = 640,
	[int]$Height = 360,
	[int]$TimeoutMinutes = 20,
	[int]$Threads = 4
)
$ErrorActionPreference = 'Stop'
# From outside PowerShell a list arrives as one text.
$Check = @($Check -split ',' | ForEach-Object Trim)
$unknown = $Check | Where-Object { $_ -notin 'cycles', 'furnace', 'warp', 'dx9', 'debug', 'reset' }
if ($unknown) { throw "there is no check $unknown" }
Add-Type -AssemblyName System.Drawing
(Get-Process -Id $PID).PriorityClass = 'BelowNormal'

# The most a mean FLIP may be, and how far the furnace may be from white.
$Limits = @{ cycles = 0.05; warp = 0.01; furnace = 0.02 }
# How much larger a picture is drawn and then averaged: Cycles smooths edges, which the raw picture does not.
$Fine = 4
# Glass is only looked at: its panes throw a coloured shadow in Cycles and none here.
$ToJudge = 'spheres', 'lamps', 'shadows', 'bumps', 'moving'

$Bin = (Resolve-Path $Bin).Path
$Plugins = (Resolve-Path $Plugins).Path
$Out = (New-Item -ItemType Directory -Force $Out).FullName
$Rows = [Collections.Generic.List[object]]::new()

function Add-Row([string]$Name, [bool]$Good, [string]$Value, [string]$Limit, [string]$Worst) {
	$Rows.Add([pscustomobject]@{ Check = $Name; Result = $(if ($Good) { 'pass' } else { 'FAIL' }); Value = $Value; Limit = $Limit; Worst = $Worst })
}

# Shown: the .pfm holds a picture as it is seen, and not light.
function Get-Flip([string]$A, [string]$B, [string]$Heat, [switch]$Shown) {
	$text = & "$Bin/IzEngine.Tests.exe" --flip @(@($A, $B, $Heat, $(if ($Shown) { '--ldr' })) | Where-Object { $_ })
	if ($LASTEXITCODE) { throw "flip failed on $A and $B" }
	[double]($text -split ' ')[0]
}

function Join-Pictures([string[]]$Files, [string]$Target) {
	$pictures = $Files | ForEach-Object { [Drawing.Image]::FromFile($_) }
	$sheet = [Drawing.Bitmap]::new([int]($pictures | Measure-Object Width -Sum).Sum, $pictures[0].Height)
	$pen = [Drawing.Graphics]::FromImage($sheet)
	$x = 0
	foreach ($picture in $pictures) { $pen.DrawImage($picture, $x, 0, $picture.Width, $picture.Height); $x += $picture.Width }
	$sheet.Save($Target)
	$pen.Dispose(); $sheet.Dispose(); $pictures | ForEach-Object Dispose
}

function Invoke-Batch([string]$Name, [string]$Device, [object[]]$Steps) {
	$script = @{ api = $(if ($Device -eq 'dx9') { 'dx9' } else { 'dx11' }); software = $Device -eq 'warp'; debug = $true; plugins = @($Plugins); steps = $Steps }
	$file = "$Out/$Name-$Device.json"
	$report = "$Out/$Name-$Device.report.json"
	Remove-Item $report -ErrorAction Ignore
	$script | ConvertTo-Json -Depth 20 | Set-Content $file
	$run = Start-Process "$Bin/IzEngine.exe" -ArgumentList '--batch', "`"$file`"", "`"$report`"" -PassThru -NoNewWindow -WorkingDirectory $Out -RedirectStandardOutput "$Out/$Name-$Device.log" -RedirectStandardError "$Out/$Name-$Device.errors.log"
	if (-not $run.WaitForExit($TimeoutMinutes * 60000)) { $run.Kill(); throw "$Name on $Device took more than $TimeoutMinutes minutes" }
	if (-not (Test-Path $report)) { throw "$Name on $Device ended without a report, code $($run.ExitCode): see $Out/$Name-$Device.errors.log" }
	Get-Content $report -Raw | ConvertFrom-Json
}

function New-Shot([string]$File, $Camera, [hashtable]$Settings = @{}, [int]$Times = 1) {
	$step = @{ do = 'shot'; out = $File; width = $Width * $Times; height = $Height * $Times; settings = $Settings }
	if ($Camera) { $step.camera = $Camera }
	$step
}

function Get-Sample([string]$File) {
	$bytes = [IO.File]::ReadAllBytes($File)
	$json = [Text.Encoding]::UTF8.GetString($bytes, 20, [BitConverter]::ToInt32($bytes, 12)) | ConvertFrom-Json
	$view = $json.cameras[0].perspective
	$name = [IO.Path]::GetFileNameWithoutExtension($File)
	$white = $name -eq 'furnace'
	$steps = @(@{ do = 'import'; importer = 'gltf'; path = $File })
	$sky = @{ Sky = 'Color'; HorizonColor = @(0, 0, 0); SkyLight = 0; Clouds = $false }
	if ($white) { $sky.HorizonColor = @(1, 1, 1); $sky.SkyLight = 1; $sky.SunIntensity = 0 }
	foreach ($key in $sky.Keys) { $steps += @{ do = 'set'; entity = 'Environment'; component = 'Environment'; property = $key; value = $sky[$key] } }
	[pscustomobject]@{ Name = $name; Steps = $steps; Cameras = @(@{ fov = $view.yfov * 180 / [Math]::PI; near = $view.znear; far = $view.zfar }) }
}

$Samples = -not $Scenes
$All = if ($Samples) { Get-ChildItem "$PSScriptRoot/scenes/*.glb" | ForEach-Object { Get-Sample $_.FullName } } else { Get-Content $Scenes -Raw | ConvertFrom-Json }
if (-not $All) { throw 'there is no scene to look at' }
if (-not $Samples) { $Check = $Check | Where-Object { $_ -notin 'cycles', 'furnace' } }

# Even: without what each maker's texture units do in their own way: textures are unpacked before, and
# pictures drawn larger and averaged. Plain: with the edges smoothed as DX9 does it.
function Get-Look([string]$Device, [switch]$Reset, [switch]$Even, [switch]$Plain) {
	$steps = @()
	$kind = if ($Even) { "$Device-even" } elseif ($Plain) { "$Device-plain" } else { $Device }
	$settings = if ($Plain) { @{ Smooth = 'FXAA' } } else { @{} }
	foreach ($scene in $All) {
		$steps += $scene.Steps
		if ($Even) { $steps += @{ do = 'unpack' } }
		$n = 0
		foreach ($camera in $scene.Cameras) {
			$steps += New-Shot "$Out/$($scene.Name)-$n-$kind.png" $camera $settings $(if ($Even) { $Fine } else { 1 })
			if ($Reset) {
				$steps += @{ do = 'restore' }
				$steps += New-Shot "$Out/$($scene.Name)-$n-$Device-again.png" $camera
			}
			$n++
		}
	}
	$pictures = @($steps | Where-Object { $_.do -eq 'shot' } | ForEach-Object out)
	Remove-Item $pictures -ErrorAction Ignore
	$look = Invoke-Batch $(if ($Even) { 'even' } elseif ($Plain) { 'plain' } else { 'look' }) $Device $steps
	$lost = @($pictures | Where-Object { -not (Test-Path $_) })
	if ($lost) { throw "$Device did not draw $($lost[0]): $(@(Get-Complaints $look)[0])" }
	if ($Even) {
		foreach ($picture in $pictures) {
			# The .pfm is what is compared: averages rounded to 8 bits again would differ by that alone.
			$average = [IO.Path]::ChangeExtension($picture, 'pfm')
			& "$Bin/IzEngine.Tests.exe" --flip --shrink $Fine $picture $average
			& "$Bin/IzEngine.Tests.exe" --flip --png $average $picture
		}
	}
	$look
}

function Compare-Look([string]$A, [string]$B, [string]$Kind) {
	foreach ($scene in $All) {
		for ($n = 0; $n -lt $scene.Cameras.Count; $n++) {
			$name = "$($scene.Name)-$n"
			$even = $Kind -like '*-even'
			$type = if ($even) { 'pfm' } else { 'png' }
			$value = Get-Flip "$Out/$name-$A.$type" "$Out/$name-$B.$type" "$Out/$name-$Kind-heat.png" -Shown:$even
			Join-Pictures "$Out/$name-$A.png", "$Out/$name-$B.png", "$Out/$name-$Kind-heat.png" "$Out/$name-beside-$Kind.png"
			[pscustomobject]@{ Name = $name; Value = $value }
		}
	}
}

function Get-Complaints($Report) {
	$Report.steps | Where-Object { -not $_.ok } | ForEach-Object { if ($_.error) { "$($_.do): $($_.error)" }; $_.messages }
}

$Looks = @{}
if ($Check | Where-Object { $_ -in 'warp', 'dx9', 'debug' }) { $Looks.dx11 = Get-Look 'dx11' }
if ('warp' -in $Check) {
	$Looks.warp = Get-Look 'warp'
	if (-not $Samples) { 'dx11', 'warp' | ForEach-Object { $Looks."$_-even" = Get-Look $_ -Even } }
}
if ($Check | Where-Object { $_ -in 'dx9', 'reset' }) { $Looks.dx9 = Get-Look 'dx9' -Reset }
if ('dx9' -in $Check) { $Looks.'dx11-plain' = Get-Look 'dx11' -Plain }

$Lit = @($All.Name | Where-Object { $_ -ne 'furnace' })
$Missing = @($(if ('cycles' -in $Check) {
			foreach ($name in $Lit) {
				$made = Get-Item "$Reference/$name.pfm" -ErrorAction Ignore
				$from = Get-Item "$PSScriptRoot/scenes/$name.glb", "$PSScriptRoot/scenes/scenes.py" | Sort-Object LastWriteTimeUtc | Select-Object -Last 1
				if (-not $made -or $made.LastWriteTimeUtc -lt $from.LastWriteTimeUtc) { $name }
			}
		}))
if ($Missing) {
	if (-not $Blender) { $Blender = Get-ChildItem "$env:ProgramFiles/Blender Foundation/*/blender.exe" -ErrorAction Ignore | Sort-Object FullName | Select-Object -Last 1 -ExpandProperty FullName }
	if ($Blender) { $Missing | ForEach-Object { Remove-Item "$Reference/$_.pfm" -ErrorAction Ignore }; & $Blender -b --factory-startup -P "$PSScriptRoot/scenes/scenes.py" -- "$Out/scenes" --reference $Reference --samples 256 --threads $Threads @Missing *> "$Out/blender.log" }
	else {
		Write-Host 'Blender makes the pictures to compare with, and it is not installed: -Blender <exe>'
		if ("$Check" -eq 'cycles') { exit 77 }
		$Check = $Check | Where-Object { $_ -ne 'cycles' }
		Add-Row 'Direct light and shadow against Cycles' $false 'no Blender' '' ''
	}
}

if ($Samples -and ($Check | Where-Object { $_ -in 'cycles', 'furnace' })) {
	$steps = @()
	foreach ($scene in $All) {
		$steps += $scene.Steps
		$steps += New-Shot "$Out/$($scene.Name)-fine.pfm" $scene.Cameras[0] @{ Raw = $true; Smooth = 'Off'; Occlusion = $false; Bloom = $false } $Fine
		if ($scene.Name -eq 'furnace') {
			$steps += @{ do = 'pick'; width = $Width; height = $Height; camera = $scene.Cameras[0]; area = @(0, 0, $Width, $Height) }
		}
	}
	$raw = Invoke-Batch 'raw' 'dx11' $steps
	$bad = @(Get-Complaints $raw)
	if ($bad) { throw "the raw pictures failed: $($bad[0])" }
	foreach ($scene in $All) {
		& "$Bin/IzEngine.Tests.exe" --flip --shrink $Fine "$Out/$($scene.Name)-fine.pfm" "$Out/$($scene.Name)-raw.pfm"
		Remove-Item "$Out/$($scene.Name)-fine.pfm"
	}
}

if ('cycles' -in $Check) {
	$values = foreach ($name in $Lit) {
		if (-not (Test-Path "$Reference/$name.pfm")) { continue }
		$value = Get-Flip "$Reference/$name.pfm" "$Out/$name-raw.pfm" "$Out/$name-cycles-heat.png"
		foreach ($side in @("$Reference/$name.pfm", "$Out/$name-cycles-a.png"), @("$Out/$name-raw.pfm", "$Out/$name-cycles-b.png")) { & "$Bin/IzEngine.Tests.exe" --flip --png @side }
		Join-Pictures "$Out/$name-cycles-a.png", "$Out/$name-cycles-b.png", "$Out/$name-cycles-heat.png" "$Out/$name-cycles.png"
		Remove-Item "$Out/$name-cycles-?.png"
		[pscustomobject]@{ Name = $name; Value = $value }
	}
	$values | Format-Table Name, @{ n = 'FLIP against Cycles'; e = { '{0:n4}' -f $_.Value } } | Out-String | Write-Host
	$judged = @($values | Where-Object Name -in $ToJudge | Sort-Object Value)
	if ($judged.Count -lt $ToJudge.Count) { Add-Row 'Direct light and shadow against Cycles' $false "$($judged.Count) of $($ToJudge.Count) pictures" '' "see $Out/blender.log" }
	else { Add-Row 'Direct light and shadow against Cycles' ($judged[-1].Value -le $Limits.cycles) ('{0:n4}' -f $judged[-1].Value) "FLIP $($Limits.cycles)" $judged[-1].Name }
}

if ('furnace' -in $Check) {
	$words = (& "$Bin/IzEngine.Tests.exe" --flip --stats "$Out/furnace-raw.pfm") -split ' '
	$low = [double]$words[4]
	$high = [double]$words[6]
	$balls = @(($raw.steps | Where-Object do -eq 'pick').ids).Count
	$off = [Math]::Max([Math]::Abs(1 - $low), [Math]::Abs(1 - $high))
	Add-Row 'White furnace' ($off -le $Limits.furnace -and $balls -eq 18) ('{0:n4} to {1:n4}' -f $low, $high) "1 +- $($Limits.furnace)" "$balls of 18 balls"
}

if ('warp' -in $Check) {
	$values = @(Compare-Look 'warp' 'dx11' 'warp' | Sort-Object Value)
	$bad = @('warp', 'dx11', 'warp-even', 'dx11-even' | Where-Object { $Looks.$_ } | ForEach-Object { Get-Complaints $Looks.$_ })
	if ($Looks.dx11.device -eq $Looks.warp.device) { $bad = @("both were drawn by $($Looks.warp.device)") + $bad }
	$note = ''
	if (-not $Samples) {
		$note = ", drawn without the texture units' own ways; {0:n4} with them, {1}" -f $values[-1].Value, $values[-1].Name
		$values = @(Compare-Look 'warp-even' 'dx11-even' 'warp-even' | Sort-Object Value)
	}
	$values | Format-Table Name, @{ n = 'FLIP against WARP'; e = { '{0:n4}' -f $_.Value } } | Out-String | Write-Host
	Add-Row 'DX11 against WARP' ($values[-1].Value -le $Limits.warp -and -not $bad) ('{0:n4}' -f $values[-1].Value) "FLIP $($Limits.warp)" $(if ($bad) { $bad[0] } else { "$($values[-1].Name) of $($values.Count), $($Looks.dx11.device) against $($Looks.warp.device)$note" })
}

if ('debug' -in $Check) {
	$bad = @(Get-Complaints $Looks.dx11)
	$count = @($Looks.dx11.steps | Where-Object do -eq 'shot').Count
	if (-not $Looks.dx11.validated) { $bad += "Windows' Graphics Tools, which bring the debug layer, are not installed" }
	Add-Row 'Debug layer' (-not $bad) "$($bad.Count) messages" '0' $(if ($bad) { $bad[0] } else { "$count pictures" })
}

if ('reset' -in $Check) {
	$bad = @(Get-Complaints $Looks.dx9)
	$changed = @(foreach ($scene in $All) { for ($n = 0; $n -lt $scene.Cameras.Count; $n++) {
		$name = "$($scene.Name)-$n"
		if ((Get-FileHash "$Out/$name-dx9.png").Hash -ne (Get-FileHash "$Out/$name-dx9-again.png").Hash) { "$name, FLIP $(Get-Flip "$Out/$name-dx9.png" "$Out/$name-dx9-again.png")" } } })
	$resets = @($Looks.dx9.steps | Where-Object do -eq 'restore').Count
	$bad += $changed
	Add-Row 'DX9 after a reset' (-not $bad) "$($changed.Count) of $resets changed" '0' $(if ($bad) { $bad[0] } else { '' })
}

if ('dx9' -in $Check) {
	$values = @(Compare-Look 'dx11' 'dx9' 'dx9' | Sort-Object Value)
	$plain = @(Compare-Look 'dx11-plain' 'dx9' 'dx9-plain')
	$values | ForEach-Object { $name = $_.Name; $_ | Add-Member Plain ($plain | Where-Object Name -eq $name).Value }
	. "$PSScriptRoot/dx9.ps1"
	$list = if ($Samples) { Get-LeftOut } else { @() }
	$lines = @('# DX9 beside DX11', '', 'Every picture shows DX11, DX9 and where they differ.', '', '| Picture | FLIP | With the same smoothing on DX11 |', '| --- | --- | --- |')
	$lines += $values | ForEach-Object { "| [$($_.Name)]($($_.Name)-beside-dx9.png) | {0:n4} | {1:n4} |" -f $_.Value, $_.Plain }
	if ($list) {
		$lines += '', '## What DX9 leaves out', '', 'Each was turned on and off on both. What it changes on DX11 and not on DX9 is left out.', '', '| Feature | Changes DX11 by | Changes DX9 by | |', '| --- | --- | --- | --- |'
		$lines += $list | ForEach-Object { "| $($_.Feature) | {0:n4} | {1:n4} | $($_.Verdict) |" -f $_.DX11, $_.DX9 }
		$lines += '', 'Without smoothing over several frames DX9 smooths the edges of the finished picture (FXAA), so leaves and fine textures look harder.'
		$lines += '', 'Only seen on maps: far away, surfaces a few centimetres apart can show through each other, since depth has 24 bits there and 32 on DX11.'
	}
	$lines | Set-Content "$Out/dx9.md"
	$values | ConvertTo-Json -AsArray | Set-Content "$Out/dx9.json"
	$bad = @(Get-Complaints $Looks.dx11) + @(Get-Complaints $Looks.dx9) + @(Get-Complaints $Looks.'dx11-plain')
	$wrong = @($list | Where-Object { -not $_.AsExpected })
	Add-Row 'DX9 beside DX11' (-not $wrong -and -not $bad) ('{0:n4}' -f $values[-1].Value) '' $(if ($bad) { $bad[0] } elseif ($wrong) { "$($wrong[0].Feature): $($wrong[0].Verdict)" } else { "listed in $Out/dx9.md" })
}

$Rows | Format-Table -AutoSize -Wrap | Out-String -Width 200 | Write-Host
$Rows | ConvertTo-Json -AsArray | Set-Content "$Out/render.json"
exit @($Rows | Where-Object Result -ne 'pass').Count
