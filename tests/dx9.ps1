function New-Set([string]$Entity, [string]$Component, [string]$Property, $Value) {
	@{ do = 'set'; entity = $Entity; component = $Component; property = $Property; value = $Value }
}

# On and Off are the steps, or the settings, that turn a feature on and off. Left says that DX9 goes without it.
function Get-Features {
	$lamps = 0..5 | ForEach-Object { "Point $_"; "Spot $_" }
	$many = 0..119 | ForEach-Object {
		@{ do = 'create'; name = "Lamp $_"; component = 'Light'; position = @((($_ % 12) - 5.5), 0.6, ([Math]::Floor($_ / 12) * -0.8 + 1)); set = @{ Intensity = $(if ($_ -lt 96) { 0.4 } else { 0.3 }); Range = 3 } }
	}
	@(
		@{ Feature = 'Sun shadows'; Scene = 'spheres'; OffSettings = @{ Shadows = $false } }
		@{ Feature = 'Ambient occlusion'; Scene = 'shadows'; Before = @(New-Set 'Environment' 'Environment' 'AmbientIntensity' 1); OffSettings = @{ Occlusion = $false } }
		@{ Feature = 'Bloom'; Scene = 'spheres'; Before = @(New-Set 'Environment' 'Environment' 'SunIntensity' 12); OffSettings = @{ Bloom = $false } }
		@{ Feature = 'Fog'; Scene = 'shadows'; Before = @((New-Set 'Environment' 'Environment' 'Fog' $true), (New-Set 'Environment' 'Environment' 'FogStart' 2), (New-Set 'Environment' 'Environment' 'FogEnd' 12)); OffSettings = @{ Fog = $false } }
		@{ Feature = 'Water'; Scene = 'shadows'; Before = @((New-Set 'Environment' 'Environment' 'Water' $true), (New-Set 'Environment' 'Environment' 'WaterLevel' 0.4)); OffSettings = @{ Water = $false } }
		@{ Feature = 'Light of the sky'; Scene = 'spheres'; On = @((New-Set 'Environment' 'Environment' 'Sky' 'Gradient'), (New-Set 'Environment' 'Environment' 'SkyLight' 1)); Off = @(New-Set 'Environment' 'Environment' 'SkyLight' 0) }
		# DX9 smooths the finished picture's edges instead.
		@{ Feature = 'Smoothing over several frames (TAA)'; Left = $true; Scene = 'shadows'; OffSettings = @{ Smooth = 'FXAA' } }
		@{ Feature = 'Point and spot lamps'; Scene = 'lamps'; Off = @($lamps | ForEach-Object { New-Set $_ 'Light' 'Intensity' 0 }) }
		@{ Feature = 'Shadows of point and spot lamps'; Left = $true; Scene = 'lamps'; Off = @($lamps | ForEach-Object { New-Set $_ 'Light' 'CastShadow' $false }) }
		@{ Feature = 'Lamps on glass and other see-through surfaces'; Left = $true; Scene = 'glass'
			Before = @((New-Set 'Environment' 'Environment' 'SunIntensity' 0)) + @('Floor', 'Ball', 'Fence' | ForEach-Object { @{ do = 'place'; entity = $_; position = @(0, -500, 0) } })
			On = @(@{ do = 'create'; name = 'Lamp'; component = 'Light'; position = @(0, 1, 3); set = @{ Intensity = 10; Range = 20 } }); Off = @(New-Set 'Lamp' 'Light' 'Intensity' 0) }
		@{ Feature = 'Reflection probes'; Left = $true; Scene = 'spheres'; Before = @(New-Set 'Environment' 'Environment' 'SkyLight' 1)
			On = @(@{ do = 'create'; name = 'Probe'; component = 'ReflectionProbe'; position = @(0, 1.5, -1); set = @{ Extent = @(8, 4, 8) } }); Off = @(New-Set 'Probe' 'ReflectionProbe' 'Intensity' 0) }
		@{ Feature = 'More than 96 lamps at once'; Left = $true; Scene = 'shadows'; Before = @(New-Set 'Environment' 'Environment' 'SunIntensity' 0); On = $many; Off = @(96..119 | ForEach-Object { New-Set "Lamp $_" 'Light' 'Intensity' 0 }) }
	)
}

function Get-LeftOut {
	$features = @(Get-Features)
	foreach ($device in 'dx11', 'dx9') {
		$steps = @()
		for ($i = 0; $i -lt $features.Count; $i++) {
			$feature = $features[$i]
			$scene = $All | Where-Object Name -eq $feature.Scene
			$steps += $scene.Steps + @($feature.Before | Where-Object { $_ }) + @($feature.On | Where-Object { $_ })
			$steps += New-Shot "$Out/feature-$i-on-$device.png" $scene.Cameras[0]
			$steps += @($feature.Off | Where-Object { $_ })
			$steps += New-Shot "$Out/feature-$i-off-$device.png" $scene.Cameras[0] $(if ($feature.OffSettings) { $feature.OffSettings } else { @{} })
		}
		$bad = @(Get-Complaints (Invoke-Batch 'features' $device $steps))
		if ($bad) { throw "the features failed on ${device}: $($bad[0])" }
	}
	for ($i = 0; $i -lt $features.Count; $i++) {
		$change = 'dx11', 'dx9' | ForEach-Object { Get-Flip "$Out/feature-$i-off-$_.png" "$Out/feature-$i-on-$_.png" }
		$works = $change[0] -gt 0.001
		$there = $change[1] -gt $change[0] / 4
		[pscustomobject]@{
			Feature = $features[$i].Feature; DX11 = $change[0]; DX9 = $change[1]
			Verdict = $(if (-not $works) { 'changes nothing on DX11 either' } elseif ($there) { 'kept' } else { 'left out' })
			AsExpected = $works -and $there -ne [bool]$features[$i].Left
		}
		Join-Pictures "$Out/feature-$i-on-dx11.png", "$Out/feature-$i-on-dx9.png" "$Out/feature-$i.png"
		Remove-Item "$Out/feature-$i-o*.png"
	}
}
