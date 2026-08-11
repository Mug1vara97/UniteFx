#Requires -RunAsAdministrator
<#
.SYNOPSIS
  Registers UniteFx.dll (COM + APO) and attaches it to a capture (mic) endpoint.
#>
param(
    [ValidateSet('install','uninstall','list')]
    [string]$Action = 'install',
    [string]$Device = 'default',
    [string]$DllPath = ''
)

$ErrorActionPreference = 'Stop'
# Script lives in UniteFx\ -- that folder is the project root
$root = $PSScriptRoot
if (-not $DllPath) {
    $DllPath = Join-Path $root 'build\bin\Release\UniteFx.dll'
}
$attach = Join-Path $root 'build\bin\Release\EndpointAttach.exe'
$inject = Join-Path $root 'build\bin\Release\InjectTest.exe'
$vcxproj = Join-Path $root 'UniteFx.vcxproj'

function Unlock-UniteFxDll {
    # audiodg/Discord may keep the mapped DLL open (LNK1104). Windows allows rename.
    $outDir = Join-Path $root 'build\bin\Release'
    $dll = Join-Path $outDir 'UniteFx.dll'
    if (-not (Test-Path -LiteralPath $dll)) { return }
    try {
        $fs = [IO.File]::Open($dll, 'Open', 'ReadWrite', 'None')
        $fs.Close()
        return
    } catch {
        $bak = Join-Path $outDir ("UniteFx.dll.locked_{0}" -f (Get-Date -Format 'yyyyMMdd_HHmmss'))
        Write-Host "UniteFx.dll is locked - renaming aside to:"
        Write-Host "  $bak"
        Move-Item -LiteralPath $dll -Destination $bak -Force
    }
}

function Build-Tools {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
    $msbuild = & $vswhere -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1

    $outDir = Join-Path $root 'build\bin\Release'
    New-Item -ItemType Directory -Force -Path $outDir | Out-Null
    Unlock-UniteFxDll

    Write-Host "Building UniteFx.dll..."
    if (-not (Test-Path $vcxproj)) { throw "Project not found: $vcxproj" }
    & $msbuild $vcxproj /p:Configuration=Release /p:Platform=x64 /m /v:minimal
    if ($LASTEXITCODE -ne 0) { throw "UniteFx build failed" }

    Write-Host "Building EndpointAttach.exe / InjectTest.exe / CaptureHold.exe..."
    $cmd = @"
call "$vcvars" >nul && cl /nologo /EHsc /O2 /DUNICODE /D_UNICODE /Fe:"$outDir\EndpointAttach.exe" "$root\tools\EndpointAttach.cpp" ole32.lib oleaut32.lib propsys.lib advapi32.lib && cl /nologo /EHsc /O2 /DUNICODE /D_UNICODE /Fe:"$outDir\InjectTest.exe" "$root\tools\InjectTest.cpp" && cl /nologo /EHsc /O2 /DUNICODE /D_UNICODE /Fe:"$outDir\CaptureHold.exe" "$root\tools\CaptureHold.cpp" ole32.lib oleaut32.lib
"@
    cmd /c $cmd
    if ($LASTEXITCODE -ne 0) { throw "tool build failed" }
}

if (-not (Test-Path $DllPath) -or -not (Test-Path $attach)) {
    Build-Tools
}

switch ($Action) {
    'list' {
        & $attach list
    }
    'uninstall' {
        Write-Host "Unregistering COM..."
        regsvr32 /s /u $DllPath
        & $attach uninstall $Device
    }
    'install' {
        if (-not (Test-Path $DllPath)) { throw "DLL not found: $DllPath" }

        $dllTime = (Get-Item $DllPath).LastWriteTime
        $srcTime = (Get-ChildItem (Join-Path $root 'src\*.cpp') | Measure-Object LastWriteTime -Maximum).Maximum
        if ($srcTime -and ($srcTime -gt $dllTime)) {
            Write-Host "Sources newer than DLL - rebuilding..."
            Build-Tools
        }

        Write-Host "Registering $DllPath ..."
        $p = Start-Process -FilePath regsvr32 -ArgumentList "/s `"$DllPath`"" -Wait -PassThru
        if ($p.ExitCode -ne 0) { throw "regsvr32 failed: $($p.ExitCode)" }

        $apoClsid = '{27384E53-9860-0AC3-9519-C60EBCAA2C71}'
        $apoKey = 'HKLM:\SOFTWARE\Classes\AudioEngine\AudioProcessingObjects\' + $apoClsid
        if (-not (Test-Path -LiteralPath $apoKey)) {
            throw ("APO 0AC3 not registered at {0} - DllRegisterServer failed" -f $apoKey)
        }
        $apoProps = Get-ItemProperty -LiteralPath $apoKey
        Write-Host ("APO registered: {0} (use CLSID 0AC3 for capture)" -f $apoProps.FriendlyName)

        & $attach install $Device
        Write-Host ""
        Write-Host "Next:"
        Write-Host "  1) Open Voice Recorder / Discord and select this mic (so audiodg loads the APO)"
        Write-Host "  2) Check log: $env:ProgramData\Leppsoft\UniteFx\UniteFx.log"
        Write-Host "  3) Inject: $inject 0 sine"
    }
}
