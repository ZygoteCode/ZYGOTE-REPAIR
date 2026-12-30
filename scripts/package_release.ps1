<#
.SYNOPSIS
    Packages the Release build into the distributable archive under dist/.

.DESCRIPTION
    Produces, for version X.Y.Z:
      ZYGOTE-REPAIR-vX.Y.Z-windows-x64-VST3.zip   "ZYGOTE REPAIR.vst3" bundle + LICENSE + notices + INSTALL.txt
      SHA256SUMS.txt                                (LF line endings, as sha256sum -c expects)
    The version is read from the top-level CMakeLists.txt and checked against the VST3 moduleinfo.json.
#>
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

$cmake = Get-Content (Join-Path $root 'CMakeLists.txt') -Raw
if ($cmake -notmatch 'VERSION\s+(\d+\.\d+\.\d+)') { throw 'Cannot read the project version from CMakeLists.txt' }
$version = $matches[1]

$art = Join-Path $root 'build\release\Source\ZygoteRepair_artefacts\Release'
$vst3 = Join-Path $art 'VST3\ZYGOTE REPAIR.vst3'
if (-not (Test-Path $vst3)) { throw "Missing build artefact: $vst3 (run scripts\build.ps1 first)" }

$moduleInfo = Get-Content (Join-Path $vst3 'Contents\Resources\moduleinfo.json') -Raw
if ($moduleInfo -notmatch [regex]::Escape("""Version"": ""$version""")) { throw "moduleinfo.json does not report version $version" }

$dist = Join-Path $root 'dist'
if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
New-Item -ItemType Directory -Path $dist | Out-Null

$install = @"
ZYGOTE REPAIR $version - audio restoration: noise, reverb, wind, plosives, bleed, clipping, clicks, crackle, hum,
mouth clicks, breaths and sibilance, with a repair assistant
https://github.com/ZygoteCode/ZYGOTE-REPAIR

VST3 installation (Windows 10/11 x64)
1. Copy the whole "ZYGOTE REPAIR.vst3" folder to
   C:\Program Files\Common Files\VST3\
   (administrator rights are required for that folder).
2. Rescan plug-ins in your host. The plug-in appears as "ZYGOTE REPAIR" by "ZygoteCode",
   category Fx | Restoration. Layouts: stereo -> stereo, mono -> stereo, mono -> mono; side-chain for De-Bleed.

Notes
- Latency depends on the modules in use and is reported to the host: 0 with De-Hum alone, 5 ms for the spectral
  modules in Live; with one network at work 32 ms in Balanced, 11 ms more with every further one.
  In Studio De-Noise, De-Reverb and De-Wind have deeper networks that look 64 ms ahead: 85 ms with one of them, 64 ms more with every further one.
- Sessions saved with versions 0.1, 0.2 and 0.3 open with the sound they had, and the MODELS tab says so (SOUND OF 0.3).
  To hear the present networks open that page and set SOUND OF to Current.
- The neural networks run on the processor; no graphics card is needed.
- The binaries are not code-signed. No Visual C++ redistributable is required.
- Licence: GNU Affero General Public License v3.0 (LICENSE). The complete corresponding source code
  is available at https://github.com/ZygoteCode/ZYGOTE-REPAIR (tag v$version).
  Third-party components: THIRD_PARTY_NOTICES.md.
"@

$stage = Join-Path $dist 'stage'
New-Item -ItemType Directory -Path $stage | Out-Null
Copy-Item -Recurse -Path $vst3 -Destination $stage
Copy-Item (Join-Path $root 'LICENSE') $stage
Copy-Item (Join-Path $root 'THIRD_PARTY_NOTICES.md') $stage
Set-Content -Path (Join-Path $stage 'INSTALL.txt') -Value $install -Encoding ascii
$zip = Join-Path $dist "ZYGOTE-REPAIR-v$version-windows-x64-VST3.zip"
# bsdtar (tar.exe, built into Windows 10/11) writes standard '/' separators in the archive.
$names = @(Get-ChildItem $stage | ForEach-Object { $_.Name })
& "$env:SystemRoot\System32\tar.exe" -a -c -f $zip -C $stage @names
if ($LASTEXITCODE -ne 0) { throw "tar failed for $zip" }
Remove-Item -Recurse -Force $stage

$line = '{0}  {1}' -f (Get-FileHash -Algorithm SHA256 $zip).Hash.ToLower(), (Split-Path -Leaf $zip)
[System.IO.File]::WriteAllText((Join-Path $dist 'SHA256SUMS.txt'), "$line`n", (New-Object System.Text.UTF8Encoding $false))

Write-Host "Packaged ZYGOTE REPAIR ${version}:"
Get-ChildItem $dist | ForEach-Object { '{0,-52} {1,10:N0} bytes' -f $_.Name, $_.Length }
