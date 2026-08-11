#Requires -RunAsAdministrator
<#
.SYNOPSIS
  Creates a local code-signing cert (if needed), signs UniteFx.dll, registers it for CLSID 0AC3.
#>
param(
    [string]$DllPath = "",
    [switch]$SkipRegister
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if (-not $DllPath) {
    $DllPath = Join-Path $root 'build\bin\Release\UniteFx.dll'
}

$certName = 'CN=UniteFx Dev Test'
$signtool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin" -Recurse -Filter signtool.exe |
    Where-Object { $_.FullName -match '\\x64\\signtool.exe$' } |
    Sort-Object FullName -Descending |
    Select-Object -First 1 -ExpandProperty FullName

if (-not $signtool) { throw "signtool.exe not found (Windows SDK)" }
if (-not (Test-Path $DllPath)) { throw "DLL not found: $DllPath" }

Write-Host "DLL: $DllPath"
Write-Host "signtool: $signtool"

# Find or create cert in LocalMachine\My
$cert = Get-ChildItem Cert:\LocalMachine\My | Where-Object { $_.Subject -eq $certName } | Select-Object -First 1
if (-not $cert) {
    Write-Host "Creating self-signed code signing certificate..."
    $cert = New-SelfSignedCertificate `
        -Subject $certName `
        -Type CodeSigningCert `
        -CertStoreLocation Cert:\LocalMachine\My `
        -KeyExportPolicy Exportable `
        -KeySpec Signature `
        -HashAlgorithm SHA256 `
        -NotAfter (Get-Date).AddYears(5)
}

# Trust for Authenticode (Root + TrustedPublisher)
$thumb = $cert.Thumbprint
foreach ($storeName in @('Root', 'TrustedPublisher')) {
    $store = New-Object System.Security.Cryptography.X509Certificates.X509Store($storeName, 'LocalMachine')
    $store.Open('ReadWrite')
    $exists = $store.Certificates | Where-Object { $_.Thumbprint -eq $thumb }
    if (-not $exists) {
        $store.Add($cert)
        Write-Host "Added cert to LocalMachine\$storeName"
    } else {
        Write-Host "Cert already in LocalMachine\$storeName"
    }
    $store.Close()
}

# Unlock DLL if mapped
try {
    $fs = [IO.File]::Open($DllPath, 'Open', 'ReadWrite', 'None')
    $fs.Close()
} catch {
    $bak = "$DllPath.locked_$(Get-Date -Format 'HHmmss')"
    Write-Host "DLL locked - renaming to $bak"
    Move-Item -LiteralPath $DllPath -Destination $bak -Force
    throw "Rebuild UniteFx.dll then re-run this script (file was locked by audiodg)."
}

Write-Host "Signing..."
& $signtool sign /fd SHA256 /sm /s My /n "UniteFx Dev Test" /tr http://timestamp.digicert.com /td SHA256 $DllPath
if ($LASTEXITCODE -ne 0) {
    Write-Host "Timestamp failed, signing without timestamp..."
    & $signtool sign /fd SHA256 /sm /s My /n "UniteFx Dev Test" $DllPath
    if ($LASTEXITCODE -ne 0) { throw "signtool failed" }
}

Get-AuthenticodeSignature $DllPath | Format-List Status, SignerCertificate

if (-not $SkipRegister) {
    Write-Host "regsvr32..."
    $p = Start-Process regsvr32 -ArgumentList "/s `"$DllPath`"" -Wait -PassThru
    if ($p.ExitCode -ne 0) { throw "regsvr32 failed: $($p.ExitCode)" }

    # Ensure 0AC3 points at our DLL (Soundpad capture CLSID)
    $clsid = 'HKLM:\SOFTWARE\Classes\CLSID\{27384E53-9860-0AC3-9519-C60EBCAA2C71}\InprocServer32'
    Set-ItemProperty -LiteralPath $clsid -Name '(default)' -Value $DllPath
    Write-Host "InprocServer32 0AC3 -> $DllPath"

    Write-Host "Restart audio stack..."
    Stop-Service Audiosrv -Force -EA SilentlyContinue
    Stop-Service AudioEndpointBuilder -Force -EA SilentlyContinue
    Start-Sleep 1
    Get-Process audiodg -EA SilentlyContinue | Stop-Process -Force -EA SilentlyContinue
    Start-Sleep 1
    Start-Service AudioEndpointBuilder -EA SilentlyContinue
    Start-Service Audiosrv -EA SilentlyContinue
}

Write-Host ""
Write-Host "Done. Keep SysFx ON, then:"
Write-Host "  $($root)\build\bin\Release\CaptureHold.exe 0"
Write-Host "  $($root)\build\bin\Release\InjectTest.exe 0 sine"
