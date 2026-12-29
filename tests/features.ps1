# One scene with every component and code that uses everything a game can use, played in the Editor and then as an
# exported game of its own. features/Checks.cpp is that code.
param(
	[string]$Bin = "$PSScriptRoot/../build/bin/Release",
	[string]$Out = "$PSScriptRoot/../build/tests/features"
)
$ErrorActionPreference = 'Stop'
$Bin = (Resolve-Path $Bin).Path
$Out = (New-Item -ItemType Directory -Force $Out).FullName
foreach ($old in 'Code', 'Game', 'Project') { Remove-Item "$Out/$old" -Recurse -Force -ErrorAction Ignore }
New-Item -ItemType Directory -Force "$Out/Code" | Out-Null
Copy-Item "$PSScriptRoot/features/Checks.cpp" "$Out/Code"
$Wrong = [Collections.Generic.List[string]]::new()
$Expected = 'every component', 'a solver', 'a player', 'systems', 'a prefab', 'pictures between steps', 'gravity',
	'a velocity', 'a trace', 'sounds', 'a touch', 'a touch that ends', 'a place', 'what is destroyed', 'a way of moving',
	'drawing', 'what is near', 'another scene', 'what is saved', 'the shapes'

function Assert([string]$What, [bool]$Good, [string]$Detail) {
	Write-Host "$(if ($Good) { 'pass' } else { 'FAIL' })  $What$(if (-not $Good) { ": $Detail" })"
	if (-not $Good) { $Wrong.Add($What) }
}

function Invoke-Program([string]$Program, [string]$Name, [string[]]$Arguments) {
	$quoted = $Arguments | ForEach-Object { "`"$_`"" }
	$run = Start-Process $Program -ArgumentList $quoted -PassThru -NoNewWindow -WorkingDirectory $Out -RedirectStandardOutput "$Out/$Name.log" -RedirectStandardError "$Out/$Name.errors.log"
	$null = $run.Handle
	if (-not $run.WaitForExit(180000)) { $run.Kill(); throw "$Name did not end" }
	[pscustomobject]@{ Code = $run.ExitCode; Errors = "$(Get-Content "$Out/$Name.errors.log" -Raw)" }
}

function Invoke-Batch([string]$Name, [object[]]$Steps) {
	@{ project = "$Out/Project"; plugins = @("$Bin/Plugins"); steps = $Steps } | ConvertTo-Json -Depth 9 | Set-Content "$Out/$Name.json"
	$run = Invoke-Program "$Bin/IzEngine.exe" $Name '--batch', "$Out/$Name.json", "$Out/$Name.report.json"
	$told = (Get-Content "$Out/$Name.report.json" -Raw | ConvertFrom-Json).steps
	$bad = $told | Where-Object { -not $_.ok } | ForEach-Object { "$($_.do): $($_.error)" }
	Assert $Name ($run.Code -eq 0) "code $($run.Code), $bad $($run.Errors)"
	$told
}

function Test-Report([string]$Where, [string[]]$Wanted) {
	$lines = @(Get-Content "$Out/Report.txt" -ErrorAction Ignore)
	Remove-Item "$Out/Report.txt" -ErrorAction Ignore
	foreach ($what in $Wanted) {
		$line = $lines | Where-Object { $_ -match "^(good|BAD) $what " } | Select-Object -First 1
		Assert "$Where, $what" ([bool]($line -match '^good')) $(if ($line) { $line } else { 'it was never tried' })
	}
}

# A tenth of a second of a tone, and a sky with a sun.
$rate = 8000
$stream = [IO.BinaryWriter]::new([IO.File]::Create("$Out/tone.wav"))
$stream.Write([Text.Encoding]::ASCII.GetBytes('RIFF')); $stream.Write([int](36 + $rate / 5)); $stream.Write([Text.Encoding]::ASCII.GetBytes('WAVEfmt '))
foreach ($number in 16, 0x00010001, $rate, ($rate * 2), 0x00100002) { $stream.Write([int]$number) }
$stream.Write([Text.Encoding]::ASCII.GetBytes('data')); $stream.Write([int]($rate / 5))
foreach ($i in 0..($rate / 10 - 1)) { $stream.Write([int16](9000 * [Math]::Sin($i * 0.35))) }
$stream.Close()
$stream = [IO.BinaryWriter]::new([IO.File]::Create("$Out/noon.hdr"))
$stream.Write([Text.Encoding]::ASCII.GetBytes("#?RADIANCE`nFORMAT=32-bit_rle_rgbe`n`n-Y 128 +X 256`n"))
foreach ($y in 0..127) { foreach ($x in 0..255) {
	$sun = [Math]::Abs($x - 170) -le 1 -and [Math]::Abs($y - 36) -le 1
	$stream.Write([byte[]]$(if ($sun) { 200, 190, 170, 142 } elseif ($y -lt 64) { (90 + $y), (120 + $y), 220, 128 } else { 120, 110, 100, 126 })) } }
$stream.Close()

$at = @{ checks = 8, 0.1, 12; walker = 14, 0.1, 14 }
$made = Invoke-Batch 'make' @(
	@{ do = 'new' }
	@{ do = 'create'; shape = 'Sphere'; component = 'Body'; name = 'Ball' }
	@{ do = 'save'; path = "$Out/Ball.iz" }
	@{ do = 'new'; level = $true }
	@{ do = 'save'; path = "$Out/Features.iz" }
	@{ do = 'code' }
	@{ do = 'new'; level = $true }
	@{ do = 'save'; path = "$Out/Next.iz" }
	@{ do = 'code' }
	@{ do = 'create'; shape = 'Cube'; component = 'Arrival'; name = 'Arrival'; position = 0, 1, -4; set = @{ Report = "$Out/Report.txt" } }
	@{ do = 'save'; path = "$Out/Next.iz" }
	@{ do = 'open'; path = "$Out/Features.iz" }
	@{ do = 'open'; path = "$Out/noon.hdr"; add = $true }
	@{ do = 'open'; path = "$Out/tone.wav"; add = $true }
	@{ do = 'create'; shape = 'Cube'; component = 'Checks'; name = 'Checks'; position = $at.checks; scale = 3, 0.2, 3; set = @{ Report = "$Out/Report.txt" } }
	@{ do = 'create'; component = 'Character'; name = 'Walker'; position = $at.walker; set = @{ Player = $false; Movement = 'March'; Speed = 1 } }
	@{ do = 'create'; component = 'Terrain'; name = 'Terrain'; position = 0, -30, 0 }
	@{ do = 'create'; component = 'Light'; name = 'Lamp'; position = 8, 3, 10; set = @{ Intensity = 6; Color = 1, 0.5, 0.2 } }
	@{ do = 'create'; component = 'ReflectionProbe'; name = 'Probe'; position = 8, 2, 12 }
	@{ do = 'create'; component = 'Decal'; name = 'Decal'; position = 5, 0, 12 }
	@{ do = 'create'; component = 'Effect'; name = 'Effect'; position = 5, 1, 12 }
	@{ do = 'create'; component = 'Sound'; name = 'Bell'; position = 8, 1, 12; set = @{ Sound = 'tone/sound/tone'; Kind = 3 } }
	@{ do = 'create'; component = 'Collision'; name = 'Wall'; position = 0, -30, 0 }
	@{ do = 'create'; component = 'Data'; name = 'Data'; set = @{ Class = 'note'; Values = @{ text = 'hello' } } }
	@{ do = 'save'; path = "$Out/Features.iz" }
)
Assert 'the code builds' ($made[5].good) "$($made[5].errors)"

$view = @{ position = 8, 3, 19; target = 8, 1, 12 }
[void](Invoke-Batch 'play' @(
	@{ do = 'open'; path = "$Out/Features.iz" }
	@{ do = 'code' }
	@{ do = 'play'; camera = $view }
	@{ do = 'act'; seconds = 0.2; actions = @('Fire', 'Wave') }
	@{ do = 'act'; seconds = 2 }
	@{ do = 'shot'; out = "$Out/editor.png"; width = 960; height = 540; camera = $view }
	@{ do = 'act'; seconds = 1 }
	@{ do = 'shot'; out = "$Out/next.png"; width = 960; height = 540 }
	@{ do = 'stop' }
	@{ do = 'export'; exporter = 'game'; path = "$Out/Game"; options = @{ Title = 'Features'; Fullscreen = $false } }
))
Test-Report 'in the Editor' ($Expected + 'actions that are held' + 'an action that begins')

$game = "$Out/Game/Features"
$run = Invoke-Program "$game/Features.exe" 'game' '--picture', "$Out/game.png", '--seconds', '4'
Assert 'the exported game' ($run.Code -eq 0 -and (Test-Path "$Out/game.png")) "code $($run.Code), $($run.Errors)"
Test-Report 'exported' $Expected

if ($Wrong.Count) { exit 1 }
Write-Host 'every feature works, in the Editor and in a game of its own'
