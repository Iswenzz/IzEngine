param(
	[string]$Bin = "$PSScriptRoot/../build/bin/Release",
	[string]$Out = "$PSScriptRoot/../build/tests/plugins"
)
$ErrorActionPreference = 'Stop'
$Bin = (Resolve-Path $Bin).Path
$New = (New-Item -ItemType Directory -Force $Out).FullName
# The log goes where the program is started.
Set-Location $New
$steps = @(
	@{ do = 'plugins' }
	@{ do = 'import'; importer = 'gltf'; path = "$PSScriptRoot/scenes/glass.glb" }
	@{ do = 'shot'; out = "$New/after.png"; width = 320; height = 180 }
	@{ do = 'plugin'; name = 'Good'; action = 'reload'; times = 3 }
	@{ do = 'shot'; out = "$New/again.png"; width = 320; height = 180 }
)
$script = @{ software = $true; plugins = @("$Bin/TestPlugins", "$Bin/Plugins"); steps = $steps }
$script | ConvertTo-Json -Depth 10 | Set-Content "$New/broken.json"
Remove-Item "$New/report.json" -ErrorAction Ignore
# Piped, as PowerShell does not wait for a program without a console otherwise.
& "$Bin/IzEngine.exe" --batch "$New/broken.json" "$New/report.json" 2>&1 | Set-Content "$New/broken.log"
if (-not (Test-Path "$New/report.json")) { throw "the Editor ended without a report, code ${LASTEXITCODE}: see $New/broken.log" }
$report = Get-Content "$New/report.json" -Raw | ConvertFrom-Json

$expected = Get-ChildItem "$Bin/TestPlugins" -Directory | ForEach-Object Name
$plugins = $report.steps[0].plugins
$plugins | Sort-Object state, name | Format-Table name, state, error -AutoSize -Wrap | Out-String -Width 200 | Write-Host
$wrong = @()
foreach ($name in $expected) {
	$plugin = $plugins | Where-Object { $_.name -like "$name*" } | Select-Object -First 1
	if ($name -in 'Good', 'Dependent') {
		if ($plugin.state -ne 'loaded') { $wrong += "$name is $($plugin.state): $($plugin.error)" }
	}
	elseif ($plugin.state -ne 'failed' -or -not $plugin.error) { $wrong += "$name is $($plugin.state) without a reason" }
}
$wrong += $report.steps | Select-Object -Skip 1 | Where-Object { -not $_.ok } | ForEach-Object { "$($_.do): $($_.error) $($_.messages)" }
if ((Get-FileHash "$New/after.png").Hash -ne (Get-FileHash "$New/again.png").Hash) { $wrong += 'the picture changed' }
if ($wrong) { $wrong | Write-Host; exit 1 }
Write-Host "$($expected.Count - 2) broken plugins off, and the Editor went on"
