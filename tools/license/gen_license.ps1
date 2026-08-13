<#
.SYNOPSIS
    Genera un archivo de licencia firmado para un HWID dado.

.DESCRIPTION
    Crea license.lic con el formato:
      KRY1|<HWID_HEX>|<unixEpochExpiry>
      <firma RSA-2048 SHA256 base64>
    Solo funciona si keys/private.xml existe (ejecutar new-key.ps1 primero).

.PARAMETER Hwid
    HWID de 64 chars hex del comprador (aparece en la consola de la DLL).

.PARAMETER Days
    Duracion en dias: 7, 15 o 30.

.PARAMETER OutPath
    Ruta de salida. Default: license.lic en el directorio actual.

.EXAMPLE
    .\gen_license.ps1 -Hwid 1a2b... -Days 30
    .\gen_license.ps1 -Hwid 1a2b... -Days 15 -OutPath C:\ventas\cliente1.lic
#>

param(
    [Parameter(Mandatory=$true)][string]$Hwid,
    [ValidateSet(7, 15, 30)][int]$Days = 30,
    [string]$OutPath = (Join-Path $PWD 'license.lic')
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$privateXmlPath = Join-Path $root 'keys\private.xml'

if (-not (Test-Path $privateXmlPath)) {
    throw "No se encontro keys\private.xml. Ejecuta .\new-key.ps1 primero."
}

# HWID debe ser hex (64 chars)
if ($Hwid -notmatch '^[0-9A-Fa-f]{64}$') {
    throw "HWID invalido: debe ser 64 caracteres hex (SHA-256)."
}

# Normalizar a minusculas: GetHWID() de la DLL produce hex minuscula y la
# comparacion en C++ es case-insensitive, pero firmar en minusculas evita
# cualquier desajuste visual al copiar/pegar.
$Hwid = $Hwid.ToLowerInvariant()

$rsa = [System.Security.Cryptography.RSA]::Create()
$rsa.FromXmlString([System.IO.File]::ReadAllText($privateXmlPath))

$expiryEpoch = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds() + ($Days * 86400)
$payload = "KRY1|$Hwid|$expiryEpoch"

$payloadBytes = [System.Text.Encoding]::UTF8.GetBytes($payload)
$signature = $rsa.SignData($payloadBytes, [System.Security.Cryptography.HashAlgorithmName]::SHA256, [System.Security.Cryptography.RSASignaturePadding]::Pkcs1)
$sigB64 = [Convert]::ToBase64String($signature)

$content = "$payload`n$sigB64"
[System.IO.File]::WriteAllText($OutPath, $content)

$expiryDate = [DateTimeOffset]::FromUnixTimeSeconds($expiryEpoch).ToLocalTime().ToString('yyyy-MM-dd HH:mm')

Write-Host "[+] Licencia generada: $OutPath"
Write-Host "    HWID     : $Hwid"
Write-Host "    Duracion : $Days dias"
Write-Host "    Expira   : $expiryDate (local)"
