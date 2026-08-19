<#
.SYNOPSIS
    Extrae la clave publica RSA-2048 de Client/src/sdk/license/public_key.hpp y la
    exporta a tools/license/worker/public.pem (formato SubjectPublicKeyInfo PEM / PKCS#8).

    Validacion OFFLINE round-trip: firma un payload con keys/private.xml y verifica
    la firma con la clave publica generada (usando RSACryptoServiceProvider, .NET FW 4.0).

    Compatibilidad: PowerShell 5.1 / .NET Framework 4.0 (NO requiere .NET 5+/Core).
#>

param(
    [string]$OutPem = (Join-Path $PSScriptRoot "worker\public.pem"),
    [string]$OutLic  = (Join-Path $PSScriptRoot "worker\license_test.lic")
)

$ErrorActionPreference = 'Stop'

$hereDir = $PSScriptRoot
$workspaceRoot = (Get-Item $hereDir).Parent.Parent.FullName
$headerPath = Join-Path $workspaceRoot "Client\src\sdk\license\public_key.hpp"
if (-not (Test-Path $headerPath)) { throw "No se encontro public_key.hpp en $headerPath" }

$privateXmlPath = Join-Path $workspaceRoot "keys\private.xml"
$workerDir = Join-Path $hereDir "worker"
if (-not (Test-Path $workerDir)) { New-Item -ItemType Directory -Path $workerDir | Out-Null }

# --- Parsear kRsaModulus / kRsaExponent desde el header ---
$header = Get-Content -Raw $headerPath

$modMatch = [regex]::Match($header, 'kRsaModulus[\s\S]*?=\s*\{(.*?)\};', 'Singleline')
$expMatch = [regex]::Match($header, 'kRsaExponent[\s\S]*?=\s*\{(.*?)\}', 'Singleline')
if (-not $modMatch.Success -or -not $expMatch.Success) {
    throw "No se pudieron extraer kRsaModulus/kRsaExponent del header."
}

function Convert-Hex ([string]$block) {
    $vals = @()
    foreach ($tok in ($block -split ',')) {
        $t = $tok.Trim() -replace '\s',''
        if ($t -match '^0x[0-9A-Fa-f]{1,2}$') { $vals += [byte]([Convert]::ToInt32($t, 16)) }
        elseif ($t -ne '' -and $t -match '^[0-9A-Fa-f]{1,2}$') { $vals += [byte]([Convert]::ToInt32($t, 16)) }
    }
    return ,($vals)
}

$modulus  = Convert-Hex $modMatch.Groups[1].Value
$exponent = Convert-Hex $expMatch.Groups[1].Value
Write-Host ("[get_pubkey] modulus bytes : {0}" -f $modulus.Length)
Write-Host ("[get_pubkey] exponent bytes: {0}" -f $exponent.Length)
if ($modulus.Length -ne 256 -or $exponent.Length -ne 3) {
    throw "Modulus u exponent tienen longitud inesperada (esperado 256 / 3). Verifique public_key.hpp."
}

# --- Construir RSAParameters y exportar a PEM (SubjectPublicKeyInfo / X.509) ---
# .NET Framework 4.0: RSA.Create() devuelve RSACryptoServiceProvider. No hay ImportRSAPublicKey,
# por lo que usamos RSAParameters + ImportParameters. Exportamos PEM manualmente via
# ExportParameters(false) -> armamos el DER SubjectPublicKeyInfo con codificacion ASN.1.

function ConvertTo-PublicPem ([byte[]]$mod, [byte[]]$exp) {
    $params = New-Object System.Security.Cryptography.RSAParameters
    $params.Modulus  = $mod
    $params.Exponent = $exp

    $rsa = [System.Security.Cryptography.RSACryptoServiceProvider]::Create()
    try {
        $rsa.ImportParameters($params)
        $pub = $rsa.ExportParameters($false)

        # Appends a DER length (short or long form) to a List[byte].
        function Append-DerLen ([System.Collections.Generic.List[byte]]$list, [int]$len) {
            if ($len -lt 0x80) { $list.Add([byte]$len) }
            else {
                # long-form: 0x80 + numBytes, then big-endian bytes
                $bytes = New-Object System.Collections.Generic.List[byte]
                $tmp = $len
                while ($tmp -gt 0) { $bytes.Insert(0, [byte]($tmp -band 0xFF)); $tmp = $tmp -shr 8 }
                $list.Add([byte](0x80 + $bytes.Count))
                for ($i = 0; $i -lt $bytes.Count; $i++) { $list.Add($bytes[$i]) }
            }
        }
        # Appends an INTEGER TLV (opcional sign pad) to a list.
        function Append-Integer ([System.Collections.Generic.List[byte]]$list, [byte[]]$data) {
            $needsPad = ($data[0] -band 0x80) -ne 0
            $contentLen = $data.Length + ($(if ($needsPad) { 1 } else { 0 }))
            $list.Add([byte]0x02)
            Append-DerLen $list $contentLen
            if ($needsPad) { $list.Add([byte]0x00) }   # sign pad
            $list.AddRange($data)
        }
        # Appends a SEQUENCE TLV wrapping $content.
        function Append-Sequence ([System.Collections.Generic.List[byte]]$dest, [byte[]]$content) {
            $dest.Add([byte]0x30)
            Append-DerLen $dest $content.Length
            $dest.AddRange($content)
        }

        # --- RSAPublicKey = SEQUENCE { INTEGER(modulus), INTEGER(exponent) } ---
        $rpk = New-Object System.Collections.Generic.List[byte]
        Append-Integer $rpk $pub.Modulus
        Append-Integer $rpk $pub.Exponent
        $rpkBytes = $rpk.ToArray()
        $rpkSeqBytes = New-Object System.Collections.Generic.List[byte]
        Append-Sequence $rpkSeqBytes $rpkBytes
        $rpkSeq = $rpkSeqBytes.ToArray()

        # --- BIT STRING { 0 unused-bits, RSAPublicKey } ---
        $bs = New-Object System.Collections.Generic.List[byte]
        $bs.Add([byte]0x03)
        Append-DerLen $bs ($rpkSeq.Length + 1)   # +1 for unused-bits byte
        $bs.Add([byte]0x00)                       # 0 unused bits
        $bs.AddRange($rpkSeq)
        $bitString = $bs.ToArray()

        # --- AlgorithmIdentifier = SEQUENCE { OID rsaEncryption(1.2.840.113549.1.1.1), NULL } ---
        $oidAndNull = [byte[]](0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x01, 0x05, 0x00)
        $alg = New-Object System.Collections.Generic.List[byte]
        Append-Sequence $alg $oidAndNull
        $algorithmId = $alg.ToArray()

        # --- SubjectPublicKeyInfo = SEQUENCE { AlgorithmIdentifier, BIT STRING } ---
        $spkiBody = New-Object System.Collections.Generic.List[byte]
        $spkiBody.AddRange($algorithmId)
        $spkiBody.AddRange($bitString)
        $spki = New-Object System.Collections.Generic.List[byte]
        Append-Sequence $spki $spkiBody.ToArray()

        $der = $spki.ToArray()
        $b64 = [Convert]::ToBase64String($der)
        $lineas = @()
        for ($i = 0; $i -lt $b64.Length; $i += 64) {
            $lineas += $b64.Substring($i, [Math]::Min(64, $b64.Length - $i))
        }
        return ("-----BEGIN PUBLIC KEY-----`n" + ($lineas -join "`n") + "`n-----END PUBLIC KEY-----`n")
    } finally { $rsa.Dispose() }
}

$publicPemContent = ConvertTo-PublicPem -mod $modulus -exp $exponent
Set-Content -Path $OutPem -Value $publicPemContent -Encoding ascii
Write-Host ("[get_pubkey] PEM (SubjectPublicKeyInfo) escrito: {0}" -f $OutPem) -ForegroundColor Green
Write-Host ("[get_pubkey] Primeras lineas: {0}" -f ($publicPemContent -split "`n" | Select-Object -First 3 | Out-String).Trim())

# --- Validacion OFFLINE round-trip (usando private.xml) ---
if (Test-Path $privateXmlPath) {
    Write-Host "[get_pubkey] Validando round-trip offline con keys/private.xml ..."

    $rsaPriv = New-Object System.Security.Cryptography.RSACryptoServiceProvider
    $rsaPriv.FromXmlString((Get-Content -Raw $privateXmlPath))

    $rsaPub = New-Object System.Security.Cryptography.RSACryptoServiceProvider
    $rsaPub.ImportParameters($rsaPriv.ExportParameters($false))

    $testHwid = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
    # ToUnixTimeSeconds no existe en .NET 4.0 -> calcular manualmente
    $epoch = [Math]::Floor([DateTime]::UtcNow.Subtract([DateTime]'1970-01-01').TotalSeconds)
    $expiryEpoch = $epoch + (30 * 86400)
    $payload = "KRY1|$testHwid|$expiryEpoch"
    $payloadBytes = [System.Text.Encoding]::UTF8.GetBytes($payload)

    # SHA256 + PKCS1 (RSACryptoServiceProvider, .NET 4.0): SignData(byte[], object halg)
    $sha256 = [System.Security.Cryptography.SHA256]::Create()
    $signature = $null; $okPem = $false
    try {
        $signature = $rsaPriv.SignData($payloadBytes, $sha256)
        $ok = $rsaPub.VerifyData($payloadBytes, $sha256, $signature)

        # --- Validar que public.pem es parseable (DER) Y verifica la firma ---
        # El Worker (WebCrypto) parsea este DER; replicamos el parseo aqui.
        $pemContent = Get-Content -Raw $OutPem
        $b64Body = ($pemContent -replace "-----BEGIN (RSA )?PUBLIC KEY-----", "" -replace "-----END (RSA )?PUBLIC KEY-----", "" -replace "\s", "")
        $der = [Convert]::FromBase64String($b64Body)

        # Parseo DER minimo: SEQUENCE { SEQ{ OID, NULL }, BIT STRING{ 0x00, SEQ{INT,INT} } }
        # br = byte reader index
        $br = 0
        function Read-DerLen ([System.Byte[]]$d, [ref]$idx) {
            $first = $d[$idx.Value]; $idx.Value++
            if (($first -band 0x80) -eq 0) { return [int]$first }
            $n = $first -band 0x7F
            $ret = 0; for ($k = 0; $k -lt $n; $k++) { $ret = ($ret -shl 8) + $d[$idx.Value]; $idx.Value++ }
            return $ret
        }

        $derIdx = [ref]$br
        if ($der[$br] -ne 0x30) { throw "public.pem no empieza con SEQUENCE (0x30): $($der[0])" }
        $br++; $spkiLen = Read-DerLen $der $derIdx
        # Saltar AlgorithmIdentifier SEQUENCE: tag + len + contenido
        if ($der[$br] -ne 0x30) { throw "SPKI: falta AlgorithmIdentifier" }
        $br++; $algoSeqLen = Read-DerLen $der $derIdx; $br += $algoSeqLen
        # BIT STRING
        if ($der[$br] -ne 0x03) { throw "SPKI: falta BIT STRING (0x03)" }
        $br++; $bstrLen = Read-DerLen $der $derIdx
        $br++  # 0 unused bits
        if ($der[$br] -ne 0x30) { throw "BIT STRING: falta RSAPublicKey SEQUENCE (0x30)" }
        $br++; $rsaSeqLen = Read-DerLen $der $derIdx
        # INTEGER mod
        if ($der[$br] -ne 0x02) { throw "RSAPublicKey: falta INTEGER (modulus)" }
        $br++; $modLen = Read-DerLen $der $derIdx
        if ($der[$br] -eq 0x00) { $br++; $modLen-- }  # sign pad (MSB set) -> descartar
        $modFromPem = New-Object byte[] $modLen
        [Array]::Copy($der, $br, $modFromPem, 0, $modLen); $br += $modLen
        # INTEGER exp
        if ($der[$br] -ne 0x02) { throw "RSAPublicKey: falta INTEGER (exponent)" }
        $br++; $expLen = Read-DerLen $der $derIdx
        $expFromPem = New-Object byte[] $expLen
        [Array]::Copy($der, $br, $expFromPem, 0, $expLen); $br += $expLen

        $paramsPem = New-Object System.Security.Cryptography.RSAParameters
        $paramsPem.Modulus = $modFromPem; $paramsPem.Exponent = $expFromPem
        $rsaPem = New-Object System.Security.Cryptography.RSACryptoServiceProvider
        $rsaPem.ImportParameters($paramsPem)
        $okPem = $rsaPem.VerifyData($payloadBytes, $sha256, $signature)
        $rsaPem.Dispose()
    } finally {
        $sha256.Dispose()
    }

    $sigB64 = [Convert]::ToBase64String($signature)
    Set-Content -Path $OutLic -Value "$payload`n$sigB64" -Encoding ascii
    Write-Host ("[get_pubkey] license_test.lic escrito: {0}" -f $OutLic)

    $rsaPriv.Dispose(); $rsaPub.Dispose()

    if ($ok) {
        Write-Host "[get_pubkey] VALIDACION OFFLINE OK: la firma de license_test.lic verifica contra la clave publica (private.xml)." -ForegroundColor Green
    } else {
        Write-Error "[get_pubkey] VALIDACION OFFLINE FALLO: la firma no verifica."
    }
    if ($okPem) {
        Write-Host "[get_pubkey] VALIDACION PEM OK: public.pem es DER parseable y la firma verifica contra el (igual que WebCrypto)." -ForegroundColor Green
    } else {
        Write-Error "[get_pubkey] VALIDACION PEM FALLO: public.pem no parsea o no verifica."
    }
} else {
    Write-Warning "[get_pubkey] No se encontro keys/private.xml -> salteo validacion offline."
}
