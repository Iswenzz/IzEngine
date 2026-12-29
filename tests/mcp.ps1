param(
	[string]$Bin = "$PSScriptRoot/../build/bin/Release",
	[string]$Out = "$PSScriptRoot/../build/tests/mcp"
)
$ErrorActionPreference = 'Stop'
$Bin = (Resolve-Path $Bin).Path
$New = (New-Item -ItemType Directory -Force $Out).FullName
$Root = (New-Item -ItemType Directory -Force "$New/root").FullName
$Outside = (New-Item -ItemType Directory -Force "$New/outside").FullName
$Scenes = "$PSScriptRoot/scenes"
$Wrong = [System.Collections.Generic.List[string]]::new()
$Used = [System.Collections.Generic.HashSet[string]]::new()
$Number = 0
trap { $Wrong | Write-Host; break }

function Start-Editor([string[]]$arguments) {
	$info = [System.Diagnostics.ProcessStartInfo]::new("$Bin/IzEngine.exe")
	foreach ($argument in $arguments) { $info.ArgumentList.Add($argument) }
	$info.WorkingDirectory = $New
	$info.RedirectStandardInput = $info.RedirectStandardOutput = $info.RedirectStandardError = $true
	$info.StandardOutputEncoding = $info.StandardInputEncoding = [System.Text.UTF8Encoding]::new($false)
	$process = [System.Diagnostics.Process]::Start($info)
	$process | Add-Member Errors $process.StandardError.ReadToEndAsync()
	$process
}

function Read-Answer($editor) {
	$line = $editor.StandardOutput.ReadLineAsync()
	if (-not $line.Wait(120000)) { throw 'no answer within two minutes' }
	if ($null -eq $line.Result) { throw "the Editor ended with code $($editor.ExitCode): $($editor.Errors.Result)" }
	$line.Result | ConvertFrom-Json -Depth 50
}

function Send-Line($editor, [string]$line) {
	$editor.StandardInput.WriteLine($line)
	$editor.StandardInput.Flush()
}

function Send-Request($editor, [string]$method, $parameters = @{}) {
	$script:Number++
	Send-Line $editor (@{ jsonrpc = '2.0'; id = $Number; method = $method; params = $parameters } | ConvertTo-Json -Depth 50 -Compress)
	$answer = Read-Answer $editor
	if ($answer.id -ne $Number) { $Wrong.Add("$method got the answer to $($answer.id)") }
	$answer
}

function Invoke-Tool($editor, [string]$name, $arguments = @{}, [string]$refused = '') {
	[void]$Used.Add($name)
	$result = (Send-Request $editor 'tools/call' @{ name = $name; arguments = $arguments }).result
	$text = $result.content[0].text
	$shown = $arguments | ConvertTo-Json -Depth 20 -Compress
	if ($refused) {
		$right = $result.isError -and $text -match $refused
		Write-Host ("{0,-9} {1} {2}: {3}" -f ($right ? 'refused' : 'NOT SO'), $name, $shown, $text)
		if (-not $right) { $Wrong.Add("$name $shown was not refused for '$refused': $text") }
		return
	}
	if ($result.isError) { $Wrong.Add("$name ${shown}: $text"); return }
	if ($result.content.Count -gt 1) { return $result.content[1].data }
	$text | ConvertFrom-Json -Depth 50
}

function Assert($what, [bool]$holds) {
	if (-not $holds) { $Wrong.Add($what) }
}

function Stop-Editor($editor) {
	$editor.StandardInput.Close()
	if (-not $editor.WaitForExit(60000)) { $editor.Kill(); $Wrong.Add('the Editor did not end with its input') }
	elseif ($editor.ExitCode -ne 0) { $Wrong.Add("the Editor ended with code $($editor.ExitCode)") }
}

function Get-PngSize([string]$base64) {
	$bytes = [Convert]::FromBase64String($base64)
	if ([BitConverter]::ToString($bytes, 0, 8) -ne '89-50-4E-47-0D-0A-1A-0A') { return 'no PNG' }
	'{0}x{1}' -f ($bytes[18] * 256 + $bytes[19]), ($bytes[22] * 256 + $bytes[23])
}

function Test-Near($values, $expected) {
	$far = 0..($expected.Count - 1) | Where-Object { [math]::Abs($values[$_] - $expected[$_]) -gt 1e-3 }
	$null -eq $far
}

Get-ChildItem $Root | ForEach-Object { if ($_.LinkType) { $_.Delete() } else { Remove-Item $_ -Recurse } }
$editor = Start-Editor '--mcp', '--software', '--project', "$New/project", '--plugins', "$Bin/Plugins", '--plugins', "$Bin/TestPlugins/Good", '--root', $Root
try {
$hello = (Send-Request $editor 'initialize' @{ protocolVersion = '2025-06-18'; capabilities = @{}; clientInfo = @{ name = 'test'; version = '1' } }).result
Assert 'it does not say what it is' ($hello.serverInfo.name -eq 'IzEngine' -and $hello.instructions)
Send-Line $editor '{"jsonrpc":"2.0","method":"notifications/initialized"}'
$tools = (Send-Request $editor 'tools/list').result.tools
Assert 'a tool has no description' (-not ($tools | Where-Object { -not $_.description -or $_.inputSchema.type -ne 'object' }))

Write-Host '--- making a scene'
$components = Invoke-Tool $editor list_components
Assert 'the light is missing' ($null -ne $components.Light.properties.Intensity)
$floor = Invoke-Tool $editor create_entity @{ name = 'Floor'; shape = 'Plane'; scale = 20, 1, 20 }
$paint = Invoke-Tool $editor create_material @{ values = @{ Color = 0.8, 0.1, 0.1, 1; Roughness = 0.4 } }
$ball = Invoke-Tool $editor create_entity @{ name = 'Ball'; shape = 'Sphere'; position = 0, 1, 0; scale = 2, 2, 2
	components = @{ Mesh = @{ Material = $paint.id } } }
Assert 'the ball has another material' ($ball.components.Mesh.Material -eq $paint.id)
$lamp = Invoke-Tool $editor create_entity @{ name = 'Lamp'; parent = $ball.id; position = 0, 2, 0; components = @{ Light = @{ Intensity = 5; Range = 20 } } }
Assert 'the lamp is not below the ball' ($lamp.parent -eq $ball.id)
$changed = Invoke-Tool $editor change_entity @{ id = $ball.id; position = 1, 1, 0; name = 'Red ball' }
Assert 'the ball did not move' ($changed.position[0] -eq 1 -and $changed.name -eq 'Red ball')
$copies = Invoke-Tool $editor duplicate_entities @{ ids = @($ball.id) }
Assert 'there is no copy' ($copies.ids.Count -eq 1)
$gone = Invoke-Tool $editor delete_entities @{ ids = $copies.ids }
Assert 'the copy and its lamp are not gone' ($gone.deleted -eq 2)
Assert 'undo did nothing' ((Invoke-Tool $editor undo @{ times = 1 }).steps -eq 1)
Assert 'undo did not bring the copy back' ((Invoke-Tool $editor list_entities).total -eq 6)
Assert 'redo did nothing' ((Invoke-Tool $editor redo).steps -eq 1)
Assert 'redo did not take the copy away again' ((Invoke-Tool $editor list_entities).total -eq 4)
[void](Invoke-Tool $editor undo @{ times = 2 })
Assert 'the copy is still there' ((Invoke-Tool $editor list_entities).total -eq 4 -and (Invoke-Tool $editor list_entities @{ component = 'Light' }).items.id -eq $lamp.id)
$whole = Invoke-Tool $editor get_entity @{ id = $lamp.id } | ConvertTo-Json -Depth 20
$turned = Invoke-Tool $editor change_entity @{ id = $lamp.id; angles = 10, 20, 30; visible = $false; parent = 0 }
Assert 'the lamp has other angles' (Test-Near $turned.local.angles (10, 20, 30))
Assert 'the lamp still shows' ($turned.visible -eq $false)
Assert 'the lamp moved when it left the ball' ($turned.parent -eq 0 -and (Test-Near $turned.position (1, 5, 0)))
$bare = Invoke-Tool $editor change_entity @{ id = $lamp.id; remove = @('Light') }
Assert 'the light is still there' ($null -eq $bare.components.Light)
Assert 'two steps were not undone' ((Invoke-Tool $editor undo @{ times = 2 }).steps -eq 2)
$again = Invoke-Tool $editor get_entity @{ id = $lamp.id } | ConvertTo-Json -Depth 20
Assert "the lamp is not as it was: $again" ($again -eq $whole)
Assert 'something is near nothing' ((Invoke-Tool $editor list_entities @{ near = 500, 0, 0; distance = 5 }).total -eq 0)
Assert 'the ball has other children' ((Invoke-Tool $editor list_entities @{ parent = $ball.id }).items.id -eq $lamp.id)
$page = Invoke-Tool $editor list_entities @{ from = 3 }
Assert 'the list does not go on from there' ($page.total -eq 4 -and $page.items.Count -eq 1)
Assert 'one light was not found' ((Invoke-Tool $editor list_entities @{ component = 'Light' }).total -eq 1)
Assert 'get_entity has another name' ((Invoke-Tool $editor get_entity @{ id = $ball.id }).name -eq 'Red ball')
Assert 'the ball is not below' ((Invoke-Tool $editor trace @{ from = 1, 10, 0; direction = 0, -1, 0 }).entity -eq $ball.id)
Assert 'the shapes are missing' ((Invoke-Tool $editor list_assets @{ kind = 'Mesh' }).total -ge 3)
Assert 'roughness is not kept' ([math]::Abs((Invoke-Tool $editor get_material @{ id = $paint.id; schema = $true }).values.Roughness - 0.4) -lt 1e-5)
[void](Invoke-Tool $editor select_entities @{ ids = @($ball.id) })
[void](Invoke-Tool $editor set_camera @{ ids = @($ball.id) })
$picture = Invoke-Tool $editor render_view @{ position = 5, 4, 6; target = 1, 1, 0; width = 320; height = 180 }
[System.IO.File]::WriteAllBytes("$New/made.png", [Convert]::FromBase64String($picture))
Assert 'the picture has another size' ((Get-PngSize $picture) -eq '320x180')
$normals = Invoke-Tool $editor render_view @{ position = 5, 4, 6; target = 1, 1, 0; width = 320; height = 180; mode = 'Normal'; selected = $true }
Assert 'the mode changed nothing' ($normals -ne $picture)
$twin = Invoke-Tool $editor create_material @{ like = $paint.id }
Assert 'the material is not like the other' ($twin.id -ne $paint.id -and [math]::Abs($twin.values.Roughness - 0.4) -lt 1e-5)
[void](Invoke-Tool $editor undo)
Invoke-Tool $editor get_material @{ id = $twin.id } 'no material'
[void](Invoke-Tool $editor redo)
Assert 'the material did not come back' ([math]::Abs((Invoke-Tool $editor get_material @{ id = $twin.id }).values.Roughness - 0.4) -lt 1e-5)
[void](Invoke-Tool $editor change_material @{ id = $paint.id; values = @{ Color = 0.1, 0.1, 0.9, 1 } })
$second = Invoke-Tool $editor render_view @{ position = 5, 4, 6; target = 1, 1, 0; width = 320; height = 180 }
Assert 'another colour gave the same picture' ($picture -ne $second)
[void](Invoke-Tool $editor undo)

Write-Host '--- another look'
$views = @{ position = 5, 4, 6; target = 1, 1, 0; width = 320; height = 180 }
$sky = (Invoke-Tool $editor list_entities @{ component = 'Environment' }).items.id
$looks = Invoke-Tool $editor list_looks @{ check = $true }
Assert 'the usual pipeline is missing' ($looks.pipelines.Default.passes.name -contains 'Tone')
Assert 'the example looks are missing' ($looks.pipelines.Toon.help -and $looks.shaders.Ink.from -eq 'Looks')
Assert 'a value does not say what it takes' ($looks.shaders.Ink.values.Width.range[1] -eq 6 -and $looks.shaders.Ink.values.Width.default -eq 1.25)
Assert "shaders are broken: $($looks.faults | ConvertTo-Json -Compress)" (-not $looks.faults.PSObject.Properties.Name)
[void](Invoke-Tool $editor change_entity @{ id = $sky; components = @{ Environment = @{ Pipeline = 'Toon'; Effects = @('Ink', @{ Name = 'Ink'; Values = @{ Width = 3 } }) } } })
Assert 'another pipeline gave the same picture' ((Invoke-Tool $editor render_view $views) -ne $picture)
Invoke-Tool $editor change_entity @{ id = $sky; components = @{ Environment = @{ Pipeline = 'Nothing' } } } 'only'
Invoke-Tool $editor change_entity @{ id = $sky; components = @{ Environment = @{ Effects = @(@{ Name = 'Ink'; Values = @{ Nothing = 3 } }) } } } 'no value Nothing'
Invoke-Tool $editor change_material @{ id = $paint.id; values = @{ Shader = 'Ink' } } 'only'
[void](Invoke-Tool $editor undo)
[void](New-Item -ItemType Directory -Force $looks.folder)
Set-Content "$($looks.folder)/Hot.hlsli" "// Glows.`nuniform float Much = 2.0; // 0..9`nMaterial Read(Varyings input) { Material m = Standard(input); m.Emission += Much; return m; }"
Assert 'a new shader was not taken up' ((Invoke-Tool $editor list_looks).shaders.Hot.help -eq 'Glows.')
[void](Invoke-Tool $editor change_material @{ id = $paint.id; values = @{ Shader = @{ Name = 'Hot'; Values = @{ Much = 4 } } } })
Assert 'its shader changed nothing' ((Invoke-Tool $editor render_view $views) -ne $picture)
Set-Content "$($looks.folder)/Hot.hlsli" 'Material Read(Varyings input) { return Nonsense(input); }'
Assert 'nobody says what is wrong with it' ((Invoke-Tool $editor list_looks @{ check = $true }).faults.'Hot.hlsli' -match 'Nonsense')
Assert 'a broken shader was not left out' ((Invoke-Tool $editor render_view $views) -eq $picture)
[void](Invoke-Tool $editor undo)
Remove-Item $looks.folder -Recurse
Assert 'a shader that is gone is still there' ($null -eq (Invoke-Tool $editor list_looks).shaders.Hot)

Assert 'the old colour did not come back' (Test-Near (Invoke-Tool $editor get_material @{ id = $paint.id }).values.Color (0.8, 0.1, 0.1, 1))
Assert 'the old picture did not come back' ((Invoke-Tool $editor render_view @{ position = 5, 4, 6; target = 1, 1, 0; width = 320; height = 180 }) -eq $picture)

Write-Host '--- playing'
Invoke-Tool $editor act @{} 'nothing is played'
$begun = Invoke-Tool $editor play @{ position = 6, 3, 6; target = 1, 2.35, 0 }
Assert 'the player is somewhere else' ([math]::Abs($begun.eyes[0] - 6) -lt 0.05 -and [math]::Abs($begun.eyes[2] - 6) -lt 0.05)
$landed = Invoke-Tool $editor act @{ seconds = 1.5 }
Assert 'the player did not land on the floor' ($landed.onGround -and [math]::Abs($landed.position[1]) -lt 0.05)
Assert 'the ball is not in front' ($landed.looksAt.entity -eq $ball.id)
$walked = Invoke-Tool $editor act @{ move = 0, 1; seconds = 0.5 }
Assert 'the player did not walk' ($walked.position[0] -lt $landed.position[0] - 1)
Assert 'the picture is not what the player sees' ((Invoke-Tool $editor render_view @{ width = 320; height = 180 }) -ne $picture)
Assert 'it does not say that it plays' ((Invoke-Tool $editor scene_info).playing)
Assert 'playing changed the scene' ((Invoke-Tool $editor stop_playing).entities -eq 4 -and -not (Invoke-Tool $editor scene_info).playing)

$saved = Invoke-Tool $editor save_scene @{ path = 'made.iz' }
Assert 'the scene is not there' (Test-Path "$Root/made.iz")
[IO.File]::WriteAllBytes("$Root/map.iz", [byte[]](0x28, 0xB5, 0x2F, 0xFD, 1, 2, 3))
Invoke-Tool $editor save_scene @{ path = 'map.iz' } 'another kind of file'
Assert 'a map was written over' ((Get-Item "$Root/map.iz").Length -eq 7)
Remove-Item "$Root/map.iz"
Assert 'it still counts as unsaved' (-not (Invoke-Tool $editor scene_info).unsaved)
[void](Invoke-Tool $editor export @{ exporter = 'sample.Good'; path = 'count.sample' })
Assert 'the plugin exported something else' ((Get-Content "$Root/count.sample") -eq '4')
Remove-Item "$Root/count.sample"
Assert 'the plugin counted wrong' ((Invoke-Tool $editor good_count @{ to = 5 }).counted -eq 5)
Invoke-Tool $editor good_count @{ to = 51 } 'at most'

Write-Host '--- code of a game'
Remove-Item "$Root/Code" -Recurse -ErrorAction Ignore
$built = Invoke-Tool $editor build_code
Assert "the example was not built: $($built.errors)" ($built.good -and $built.components -contains 'Spinner')
$pad = Invoke-Tool $editor create_entity @{ name = 'Pad'; shape = 'Cube'; position = 5, 0.1, 0; scale = 2, 0.2, 2
	components = @{ Spinner = @{ Speed = 30; Throw = 6 } } }
[void](Invoke-Tool $editor play @{ position = 5, 1.85, 0; target = 5, 1.85, -5 })
$thrown = Invoke-Tool $editor act @{ seconds = 0.3 }
Assert 'the pad did not throw the player' ($thrown.position[1] -gt 0.5 -and -not $thrown.onGround)
[void](Invoke-Tool $editor stop_playing)
$code = Get-Content "$Root/Code/Spinner.cpp" -Raw
$code.Replace('Throw = 8.0f;', "Throw = 8.0f;`n`tfloat Height = nothing;") | Set-Content "$Root/Code/Spinner.cpp"
Invoke-Tool $editor play @{} 'changed since it was built'
$broken = Invoke-Tool $editor build_code
Assert 'a mistake was not named' (-not $broken.good -and $broken.errors[0] -match '^Spinner.cpp\(\d+,\d+\).*nothing')
Assert 'the last good code is gone' ($null -ne (Invoke-Tool $editor list_components).Spinner)
$code.Replace('Throw = 8.0f;', "Throw = 8.0f;`n`tint Height = 3;") | Set-Content "$Root/Code/Spinner.cpp"
Assert 'the mended code was not built' ((Invoke-Tool $editor build_code).good)
$values = (Invoke-Tool $editor get_entity @{ id = $pad.id }).components.Spinner
Assert 'new code lost the old values' ($values.Speed -eq 30 -and $values.Throw -eq 6)

$prefab = Invoke-Tool $editor save_prefab @{ ids = @($pad.id); path = 'Pad.iz' }
Invoke-Tool $editor save_prefab @{ ids = @($pad.id); path = 'made.iz' } 'open scene'
$code.Replace('Owner->SetLocal(place);', @'
Owner->SetLocal(place);
		if (game.Time() > 0.5f && !Spawned)
			game.Spawn("Pad", { .Position = vec3(-5.0f, 0.1f, 0.0f) }).Get<Spinner>()->Spawned = true;
		Spawned |= game.Time() > 0.5f;
	}

	bool Spawned = false;

	void Frame(Play::Game&, float) override
	{
'@).Replace('Step(Play::Game&,', 'Step(Play::Game& game,') | Set-Content "$Root/Code/Spinner.cpp"
$built = Invoke-Tool $editor build_code
Assert "the spawning code was not built: $($built.errors)" $built.good
[void](Invoke-Tool $editor play @{ position = -5, 1.65, 6; target = -5, 0.15, 1 })
Assert 'the prefab is there too early' ((Invoke-Tool $editor act @{ seconds = 0.1 }).looksAt.name -ne 'Pad')
$spawned = Invoke-Tool $editor act @{ seconds = 1 }
Assert 'the prefab was not spawned' ($spawned.looksAt.name -eq 'Pad')
[void](Invoke-Tool $editor stop_playing)
Invoke-Tool $editor package_game @{ path = '../outside' } 'outside'
Invoke-Tool $editor package_game @{ path = 'Packaged'; options = @{ Title = 'a/b' } } 'good as the name'
$packaged = Invoke-Tool $editor package_game @{ path = 'Packaged'; options = @{ Title = 'Pads' } }
Assert 'there is no program' ((Test-Path $packaged.program) -and $packaged.program -like '*Pads.exe' -and (Test-Path "$Root/Packaged/Pads/Pads.izpack"))
Remove-Item "$Root/Packaged" -Recurse
[void](Invoke-Tool $editor delete_entities @{ ids = @($pad.id) })
[void](Invoke-Tool $editor save_scene)

Write-Host '--- importing'
$formats = Invoke-Tool $editor list_formats
Assert 'no plugin brought an importer' ($formats.importers.Count -ge 1)
$gltf = ($formats.importers | Where-Object plugin -eq 'GLTF').name
$imported = Invoke-Tool $editor open_file @{ path = "$Scenes/spheres.glb"; add = $true }
Assert 'nothing was added' ($imported.entities -gt 3)
$again = Invoke-Tool $editor import @{ importer = $gltf; path = "$Scenes/lamps.glb"; discard = $true }
Assert 'the lamps are missing' ($again.components.Light -ge 1)
$opened = Invoke-Tool $editor open_file @{ path = $saved.saved; discard = $true }
Assert 'the saved scene lost something' ($opened.entities -eq 4)

Write-Host '--- what is refused changes nothing'
$whole = Invoke-Tool $editor get_entity @{ id = $ball.id } | ConvertTo-Json -Depth 20
Invoke-Tool $editor change_entity @{ id = $ball.id; name = 'Half'; position = 9, 9, 9; parent = $floor.id; components = @{ Light = @{ Nothing = 1 } } } 'no property'
Assert 'half of a refused change stayed' ((Invoke-Tool $editor get_entity @{ id = $ball.id } | ConvertTo-Json -Depth 20) -eq $whole)
Assert 'redo brings a refused change back' ((Invoke-Tool $editor redo).steps -eq 0)
Invoke-Tool $editor change_entity @{ id = $ball.id; position = 1e300, 0, 0 } 'finite|number'
Invoke-Tool $editor change_entity @{ id = $ball.id; name = 'Moved'; position = 0, 1, 0 } | Out-Null
Invoke-Tool $editor new_scene @{} 'unsaved'
Invoke-Tool $editor open_file @{ path = $saved.saved } 'unsaved'
Assert 'one step was not undone' ((Invoke-Tool $editor undo).steps -eq 1)

Write-Host '--- ways out'
$Else = (New-Item -ItemType Directory -Force "$New/else").FullName
Copy-Item "$Root/made.iz" "$Else/read.iz" -Force
$hash = (Get-FileHash "$Else/read.iz").Hash
[void](Invoke-Tool $editor open_file @{ path = "$Else/read.iz"; discard = $true })
[void](Invoke-Tool $editor create_entity @{ name = 'New' })
Invoke-Tool $editor save_scene @{} 'outside'
Assert 'a scene that may only be read was written' ((Get-FileHash "$Else/read.iz").Hash -eq $hash)
[void](Invoke-Tool $editor open_file @{ path = $saved.saved; discard = $true })
if ($IsWindows) {
	# Unlike a symbolic link, a junction needs no rights.
	$link = New-Item -ItemType Junction "$Root/link" -Target $Outside
	Invoke-Tool $editor save_scene @{ path = 'link/a.iz' } 'outside'
	Invoke-Tool $editor export @{ exporter = 'sample.Good'; path = 'link/a.sample' } 'outside'
	$link.Delete()
}
Invoke-Tool $editor export @{ exporter = 'sample.Good'; path = '../outside/a.sample' } 'outside'
Invoke-Tool $editor export @{ exporter = 'sample.Good'; path = 'a.exe' } 'end in'
$ways = "$Outside/a.iz", '../outside/a.iz', 'x/../../outside/a.iz', '\\localhost\c$\a.iz', '//localhost/c$/a.iz',
	'\\.\pipe\a.iz', '\\?\C:\a.iz', 'a.iz:b.iz', 'a.exe', 'a.iz.bat', '', "a`u{0}.iz", "$env:APPDATA/a.iz"
foreach ($way in $ways) { Invoke-Tool $editor save_scene @{ path = $way } 'outside|this machine|colon|end in|not a path' }
Invoke-Tool $editor export @{ exporter = 'nothing'; path = 'a' } 'no such exporter'
Invoke-Tool $editor open_file @{ path = '\\localhost\c$\a.glb' } 'this machine'
Invoke-Tool $editor open_file @{ path = $Root } 'no file'
Invoke-Tool $editor open_file @{ path = "$Else/not_there.iz" } 'no file'
Set-Content "$Else/broken.iz" '{"Version": 1, "Entities": ['
Invoke-Tool $editor open_file @{ path = "$Else/broken.iz" } 'not a scene'
Invoke-Tool $editor import @{ importer = $gltf; path = 'a.glb'; options = @{ a = @{ b = @('//localhost/x') } } } 'this machine'
Invoke-Tool $editor import @{ importer = 'nothing' } 'no importer'
Invoke-Tool $editor create_entity @{ components = @{ Nothing = @{} } } 'no component'
Invoke-Tool $editor create_entity @{ components = @{ Mesh = @{ Mesh = 'nothing' } } } 'no asset'
Invoke-Tool $editor change_entity @{ id = $ball.id; components = @{ Light = @{ Nothing = 1 } } } 'no property'
Invoke-Tool $editor change_entity @{ id = 999999 } 'no entity'
Invoke-Tool $editor change_entity @{ id = 1; parent = 1 } 'cannot stand'
Invoke-Tool $editor change_material @{ id = 'nothing'; values = @{} } 'no material'
Invoke-Tool $editor change_material @{ id = $paint.id; values = @{ ColorMap = 5 } } 'does not take'
Invoke-Tool $editor render_view @{ width = 100000 } 'at most'
Invoke-Tool $editor trace @{ from = 0, 0, 0; direction = 0, 0, 0 } 'no length'
Invoke-Tool $editor run_program @{ path = 'cmd.exe' } 'no such tool'
$after = Invoke-Tool $editor scene_info
Assert 'something refused was left behind' ($after.entities -eq 4 -and -not $after.unsaved)
Assert 'a file was written outside' (-not (Get-ChildItem $Outside -Recurse) -and (Test-Path 'C:/a.iz', "$env:APPDATA/a.iz") -notcontains $true)
$files = (Get-ChildItem $Root -Recurse -File | Where-Object FullName -NotLike "$Root\Code\build\*").Name | Sort-Object
Assert "something else was written: $files" ("$files" -eq '.gitignore CMakeLists.txt made.iz Pad.iz Spinner.cpp')

Write-Host '--- broken requests'
foreach ($line in '{', '[]', '7', '{"id":1}', '{"id":1,"method":"nothing"}', '{"id":1,"method":"tools/call","params":[]}', ('[' * 200000), ('{"id":1,"method":"tools/call","params":' + '[' * 200000 + ']' * 200000 + '}'), ('"' + 'a' * 2000000 + '"'), ('"' + 'a' * 17MB + '"')) {
	Send-Line $editor $line
	$answer = Read-Answer $editor
	Assert "no error for $($line.Substring(0, [math]::Min(60, $line.Length)))" ($null -ne $answer.error)
	Assert "it answers nothing after $($line.Length) characters" ($null -ne (Send-Request $editor 'ping').result)
}
$ground = Invoke-Tool $editor new_scene @{ discard = $true; level = $true }
Assert 'the new scene has no level' ($ground.entities -gt 30 -and [math]::Abs($ground.bounds.max[1] - 4) -lt 1e-3)
[void](Invoke-Tool $editor new_scene @{ discard = $true })

Write-Host '--- requests that name their version'
function Send-Versioned([string]$method, $parameters = @{}, [string]$version = '2026-07-28') {
	$parameters._meta = @{ 'io.modelcontextprotocol/protocolVersion' = $version; 'io.modelcontextprotocol/clientCapabilities' = @{} }
	Send-Request $editor $method $parameters
}
$self = (Send-Versioned 'server/discover').result
Assert 'it does not say what it speaks' ($self.resultType -eq 'complete' -and '2026-07-28' -in $self.supportedVersions -and $self.instructions)
$list = (Send-Versioned 'tools/list').result
Assert 'it offers other tools' ($list.resultType -eq 'complete' -and "$($list.tools.name)" -eq "$($tools.name)")
$info = (Send-Versioned 'tools/call' @{ name = 'scene_info'; arguments = @{} }).result
Assert 'scene_info does not answer' ($info.resultType -eq 'complete' -and -not $info.isError -and ($info.content[0].text | ConvertFrom-Json).entities -ge 1)
$old = (Send-Versioned 'tools/list' @{} '1900-01-01').error
Assert 'a version nobody speaks is not refused' ($old.code -eq -32022 -and "$($old.data.supported)" -eq "$($self.supportedVersions)" -and $old.data.requested -eq '1900-01-01')

$brought = @($formats.importers.plugin) + @($formats.exporters.plugin) | Where-Object { $_ } | ForEach-Object { "$($_.ToLower())_" } | Select-Object -Unique
$left = $tools.name | Where-Object { $name = $_; -not $Used.Contains($name) -and -not ($brought | Where-Object { $name.StartsWith($_) }) }
Assert "never tried: $left" (-not $left)
Stop-Editor $editor
}
finally { if (-not $editor.HasExited) { $editor.Kill() } }

Write-Host '--- an open Editor'
@{ software = $true; project = "$New/project"; window = 1280, 720; plugins = @("$Bin/Plugins"); steps = @(
		@{ do = 'command'; name = 'Editor.MCP' }, @{ do = 'frames'; count = 100000 }) } | ConvertTo-Json -Depth 10 | Set-Content "$New/open.json"
$open = Start-Editor '--batch', "$New/open.json"
try {
	$bridge = $null
	for ($i = 0; $i -lt 120 -and -not $bridge; $i++) {
		Start-Sleep -Milliseconds 500
		$bridge = Start-Editor '--mcp', '--attach', "$($open.Id)"
		if ($bridge.WaitForExit(700)) { $bridge = $null }
	}
	if (-not $bridge) { throw 'nothing could attach' }
	[void](Invoke-Tool $bridge create_entity @{ name = 'From outside'; shape = 'Cube' })
	Assert 'the open Editor did not take it' ((Invoke-Tool $bridge list_entities @{ filter = 'From outside' }).total -eq 1)
	Assert 'no picture of the open Editor' ((Invoke-Tool $bridge render_view @{ width = 1920; height = 1080 }).Length -gt 1000)
	$other = Start-Editor '--mcp', '--attach', "$($open.Id)"
	Assert 'a second program got in' ($other.WaitForExit(20000) -and $other.ExitCode -eq 1)
	Stop-Editor $bridge
	Start-Sleep 1
	$next = Start-Editor '--mcp', '--attach', "$($open.Id)"
	Assert 'the next program found another scene' ((Invoke-Tool $next list_entities @{ filter = 'From outside' }).total -eq 1)
	Stop-Editor $next
	Assert 'the open Editor ended' (-not $open.HasExited)
}
finally { if (-not $open.HasExited) { $open.Kill() } }

if ($Wrong) { $Wrong | Write-Host; exit 1 }
Write-Host "$($tools.Count) tools answer, $($ways.Count) ways out are closed, and the Editor went on"
