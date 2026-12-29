param(
	[string]$Bin = "$PSScriptRoot/../build/bin/Release",
	[string]$Out = "$PSScriptRoot/../build/tests/left",
	[switch]$WithoutAutosave
)
$ErrorActionPreference = 'Stop'
$Editor = (Resolve-Path "$Bin/IzEngine.exe").Path
$Project = "$((New-Item -ItemType Directory -Force $Out).FullName)/project"
if (Test-Path $Project) { Remove-Item $Project -Recurse -Force }
New-Item -ItemType Directory -Force $Project | Out-Null
if ($WithoutAutosave) { Set-Content "$Project/Editor.json" '{"Saving":{"AutosaveMinutes":0}}' }
$Wrong = 0

function Write-Script([string]$Name, [object[]]$Steps) {
	@{ project = $Project; window = @(1280, 720); steps = $Steps } | ConvertTo-Json -Depth 9 | Set-Content "$Project/$Name.json"
}

function Assert([string]$What, [bool]$Good) {
	Write-Host "$(if ($Good) { 'pass' } else { 'FAIL' })  $What"
	if (-not $Good) { $script:Wrong++ }
}

$left = @{ name = 'Not saved yet'; position = @(1, 2, 3) }
Write-Script 'first' @(@{ do = 'create'; shape = 'Cube'; name = $left.name; position = $left.position }, @{ do = 'frames'; count = 1000000 })
$first = Start-Process $Editor -ArgumentList '--batch', "`"$Project/first.json`"" -PassThru -NoNewWindow -WorkingDirectory $Project -RedirectStandardOutput "$Project/first.log" -RedirectStandardError "$Project/first.errors.log"
try {
	for ($i = 0; $i -lt 90 -and -not (Test-Path "$Project/Autosave/*.json"); $i++) {
		Start-Sleep 1
		if ($first.HasExited) { throw "the first Editor ended by itself with code $($first.ExitCode)" }
	}
}
finally { if (-not $first.HasExited) { $first.Kill(); $first.WaitForExit() } }
Assert 'a copy is left behind' (@(Get-ChildItem "$Project/Autosave/*.iz" -ErrorAction Ignore).Count -eq 1)

Write-Script 'second' @(@{ do = 'left'; offer = $true }, @{ do = 'picture'; out = "$Project/offered.png" }, @{ do = 'left'; recover = $true }, @{ do = 'select'; entities = @($left.name) })
$second = Start-Process $Editor -ArgumentList '--batch', "`"$Project/second.json`"", "`"$Project/second.report.json`"" -PassThru -NoNewWindow -WorkingDirectory $Project -RedirectStandardOutput "$Project/second.log" -RedirectStandardError "$Project/second.errors.log"
$null = $second.Handle
if (-not $second.WaitForExit(300000)) { $second.Kill(); throw 'the second Editor did not end' }
$steps = (Get-Content "$Project/second.report.json" -Raw | ConvertFrom-Json).steps
Assert 'the next Editor finds it and asks' ($steps[0].ok -and @($steps[0].left | Where-Object { $_ }).Count -eq 1 -and $steps[0].asking)
$box = $steps[2].bounds
$off = if ($box) { (0..2 | ForEach-Object { [Math]::Abs(($box[0][$_] + $box[1][$_]) / 2 - $left.position[$_]) } | Measure-Object -Maximum).Maximum } else { 'nothing there' }
Assert "the entity is back where it was (off by $off)" ($steps[2].ok -and $steps[3].ok -and $box -and $off -lt 0.001)
Assert 'it still counts as unsaved' ([bool]$steps[2].changed)
exit $Wrong
