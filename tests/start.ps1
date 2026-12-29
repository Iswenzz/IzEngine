param(
	[string]$Bin = "$PSScriptRoot/../build/bin/Release",
	[string]$Out = "$PSScriptRoot/../build/tests/start"
)
$ErrorActionPreference = 'Stop'
$Editor = (Resolve-Path "$Bin/IzEngine.exe").Path
$Out = (New-Item -ItemType Directory -Force $Out).FullName
$Wrong = [Collections.Generic.List[string]]::new()

function Invoke-Editor([string]$Name, [string[]]$Arguments) {
	$quoted = $Arguments | ForEach-Object { "`"$_`"" }
	$run = Start-Process $Editor -ArgumentList $quoted -PassThru -NoNewWindow -WorkingDirectory $Out -RedirectStandardOutput "$Out/$Name.log" -RedirectStandardError "$Out/$Name.errors.log"
	$null = $run.Handle
	if (-not $run.WaitForExit(120000)) { $run.Kill(); throw "$Name did not end" }
	[pscustomobject]@{ Code = $run.ExitCode; Said = "$(Get-Content "$Out/$Name.log" -Raw)"; Errors = "$(Get-Content "$Out/$Name.errors.log" -Raw)" }
}

function Assert([string]$What, [bool]$Good, [string]$Detail) {
	Write-Host "$(if ($Good) { 'pass' } else { 'FAIL' })  $What$(if (-not $Good) { ": $Detail" })"
	if (-not $Good) { $Wrong.Add($What) }
}

$run = Invoke-Editor 'no-script' '--batch', "$Out/not-there.json"
Assert 'a script that is not there' ($run.Code -eq 1 -and $run.Errors -match 'is not a script') "code $($run.Code), $($run.Errors)"
Set-Content "$Out/broken.json" '{"steps": ['
$run = Invoke-Editor 'broken-script' '--batch', "$Out/broken.json"
Assert 'a script cut short' ($run.Code -eq 1 -and $run.Errors -match 'is not a script') "code $($run.Code), $($run.Errors)"
$run = Invoke-Editor 'unknown-word' '--no-such-option'
Assert 'an option it does not know' ($run.Code -eq 1 -and "$($run.Said)$($run.Errors)" -match '--batch') "code $($run.Code), $($run.Said)"
$run = Invoke-Editor 'help' '--help'
Assert 'its help' ($run.Code -eq 0 -and $run.Said -match '--mcp') "code $($run.Code), $($run.Said)"

# Typed into a terminal: the Editor has no console of its own and prints into that one, here a hidden one.
Remove-Item "$Out/terminal.txt" -ErrorAction Ignore
Set-Content "$Out/terminal.ps1" @"
Start-Process '$Editor' -ArgumentList '--help' -NoNewWindow -Wait
`$screen = `$Host.UI.RawUI
`$cells = `$screen.GetBufferContents([System.Management.Automation.Host.Rectangle]::new(0, 0, `$screen.BufferSize.Width - 1, `$screen.CursorPosition.Y))
-join `$cells.ForEach({ `$_.Character }) | Set-Content '$Out/terminal.txt'
"@
$terminal = Start-Process pwsh -ArgumentList '-NoProfile', '-File', "`"$Out/terminal.ps1`"" -PassThru -WindowStyle Hidden
if (-not $terminal.WaitForExit(60000)) { $terminal.Kill($true) }
$said = "$(Get-Content "$Out/terminal.txt" -Raw -ErrorAction Ignore)"
Assert 'its help in a terminal' ($said -match '--mcp') "it printed '$said'"
$bytes = [IO.File]::ReadAllBytes($Editor)
$subsystem = [BitConverter]::ToUInt16($bytes, [BitConverter]::ToInt32($bytes, 0x3C) + 0x5C)
Assert 'no console window' ($subsystem -eq 2) "its subsystem is $subsystem"

$project = "$Out/project"
if (Test-Path $project) { Remove-Item $project -Recurse -Force }
New-Item -ItemType Directory -Force $project | Out-Null
$lost = '{"Interface": {"Scale": 1.5'
[IO.File]::WriteAllText("$project/Editor.json", $lost)
@{ software = $true; project = $project; window = @(640, 360); load = $false; steps = @(@{ do = 'create'; shape = 'Cube' }, @{ do = 'frames'; count = 3 }) } |
	ConvertTo-Json -Depth 5 | Set-Content "$Out/settings.json"
$run = Invoke-Editor 'settings' '--batch', "$Out/settings.json", "$Out/settings.report.json"
Assert 'settings nobody can read' ($run.Code -eq 0 -and "$($run.Said)$($run.Errors)" -match 'could not be read') "code $($run.Code), $($run.Said) $($run.Errors)"
$kept = "$project/Editor.json.broken"
Assert 'they are kept beside the new ones' ((Test-Path $kept) -and [IO.File]::ReadAllText($kept) -eq $lost) 'Editor.json.broken is missing or changed'

@{ software = $true; project = $project; load = $false; steps = @(@{ do = 'create'; shape = 'Cube'; name = 'One' }, @{ do = 'open'; path = "$Out/not-there.iz" }, @{ do = 'no-such-step' }) } |
	ConvertTo-Json -Depth 5 | Set-Content "$Out/steps.json"
$run = Invoke-Editor 'steps' '--batch', "$Out/steps.json", "$Out/steps.report.json"
$steps = (Get-Content "$Out/steps.report.json" -Raw | ConvertFrom-Json).steps
Assert 'a script with two bad steps' ($run.Code -eq 2 -and $steps[0].ok -and -not $steps[1].ok -and -not $steps[2].ok) "code $($run.Code), $($run.Said)"

if ($Wrong.Count) { exit 1 }
Write-Host 'the Editor starts, and says why when it cannot'
