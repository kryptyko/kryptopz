<#
.SYNOPSIS
    Herramienta GUI (Windows Forms) para generar licencias Kryptopz.

.DESCRIPTION
    Genera license.lic firmado (RSA-2048 SHA256 PKCS1) para un HWID dado,
    reutilizando keys/private.xml (generado por new-key.ps1). Permite:
      - Pegar el HWID del portapapeles (automatico si es 64 hex).
      - Elegir duracion 7 / 15 / 30 dias.
      - Copiar la licencia al portapapeles o guardarla como .lic.
    Textos bilingues (espanol / ingles).
    Usar el lanzador keygen_gui.bat (o: powershell -NoProfile -ExecutionPolicy Bypass -STA -File keygen_gui.ps1).

.EXAMPLE
    .\keygen_gui.bat
#>

$ErrorActionPreference = 'Stop'

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing

# --- Rutas ---
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$privateXmlPath = Join-Path $root 'keys\private.xml'

# --- Variables globales de la UI ---
$script:privateKeyExists = Test-Path $privateXmlPath
$script:generatedContent = $null   # 2 lineas: payload + firma

# --- Construccion del formulario ---
$form = New-Object System.Windows.Forms.Form
$form.Text = 'Kryptopz - Generador de Licencias / License Generator'
$form.Size = New-Object System.Drawing.Size(560, 470)
$form.FormBorderStyle = 'FixedSingle'
$form.MaximizeBox = $false
$form.StartPosition = 'CenterScreen'

$lblHwid = New-Object System.Windows.Forms.Label
$lblHwid.Text = 'HWID del comprador (64 hex) / Buyer HWID (64 hex):'
$lblHwid.Location = New-Object System.Drawing.Point(12, 15)
$lblHwid.AutoSize = $true

$txtHwid = New-Object System.Windows.Forms.TextBox
$txtHwid.Location = New-Object System.Drawing.Point(12, 35)
$txtHwid.Size = New-Object System.Drawing.Size(430, 20)
$txtHwid.Font = New-Object System.Drawing.Font('Consolas', 10)

$btnPaste = New-Object System.Windows.Forms.Button
$btnPaste.Text = 'Pegar / Paste'
$btnPaste.Location = New-Object System.Drawing.Point(448, 33)
$btnPaste.Size = New-Object System.Drawing.Size(90, 24)

$lblDays = New-Object System.Windows.Forms.Label
$lblDays.Text = 'Duracion / Duration:'
$lblDays.Location = New-Object System.Drawing.Point(12, 65)
$lblDays.AutoSize = $true

$cmbDays = New-Object System.Windows.Forms.ComboBox
$cmbDays.Location = New-Object System.Drawing.Point(102, 62)
$cmbDays.Size = New-Object System.Drawing.Size(100, 21)
$cmbDays.DropDownStyle = 'DropDownList'
[void]$cmbDays.Items.Add('7 dias / days')
[void]$cmbDays.Items.Add('15 dias / days')
[void]$cmbDays.Items.Add('30 dias / days')
$cmbDays.SelectedIndex = 2

$btnGenerate = New-Object System.Windows.Forms.Button
$btnGenerate.Text = 'Generar Licencia / Generate License'
$btnGenerate.Location = New-Object System.Drawing.Point(12, 95)
$btnGenerate.Size = New-Object System.Drawing.Size(190, 28)

$lblResult = New-Object System.Windows.Forms.Label
$lblResult.Text = ''
$lblResult.Location = New-Object System.Drawing.Point(12, 130)
$lblResult.AutoSize = $true

$txtOutput = New-Object System.Windows.Forms.TextBox
$txtOutput.Location = New-Object System.Drawing.Point(12, 155)
$txtOutput.Size = New-Object System.Drawing.Size(520, 180)
$txtOutput.Multiline = $true
$txtOutput.ReadOnly = $true
$txtOutput.ScrollBars = 'Vertical'
$txtOutput.Font = New-Object System.Drawing.Font('Consolas', 9)

$btnCopy = New-Object System.Windows.Forms.Button
$btnCopy.Text = 'Copiar al Portapapeles / Copy to Clipboard'
$btnCopy.Location = New-Object System.Drawing.Point(12, 345)
$btnCopy.Size = New-Object System.Drawing.Size(220, 28)
$btnCopy.Enabled = $false

$btnSave = New-Object System.Windows.Forms.Button
$btnSave.Text = 'Guardar .lic... / Save .lic...'
$btnSave.Location = New-Object System.Drawing.Point(240, 345)
$btnSave.Size = New-Object System.Drawing.Size(160, 28)
$btnSave.Enabled = $false

$lblFooter = New-Object System.Windows.Forms.Label
$lblFooter.Location = New-Object System.Drawing.Point(12, 385)
$lblFooter.AutoSize = $true
$lblFooter.MaximumSize = New-Object System.Drawing.Size(520, 0)
if ($script:privateKeyExists) {
    $lblFooter.Text = "Clave privada: OK ($privateXmlPath)"
    $lblFooter.ForeColor = [System.Drawing.Color]::Green
} else {
    $lblFooter.Text = "FALTA $privateXmlPath - ejecuta .\new-key.ps1 primero. / MISSING $privateXmlPath - run .\new-key.ps1 first."
    $lblFooter.ForeColor = [System.Drawing.Color]::Red
}

# --- Helpers de firma ---
function Test-HwidFormat([string]$hwid) {
    return $hwid -match '^[0-9A-Fa-f]{64}$'
}

function Generate-License([string]$hwid, [int]$days) {
    $rsa = [System.Security.Cryptography.RSA]::Create()
    try {
        $rsa.FromXmlString([System.IO.File]::ReadAllText($privateXmlPath))

        $expiryEpoch = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds() + ($days * 86400)
        $payload = "KRY1|$hwid|$expiryEpoch"

        $payloadBytes = [System.Text.Encoding]::UTF8.GetBytes($payload)
        $signature = $rsa.SignData($payloadBytes, [System.Security.Cryptography.HashAlgorithmName]::SHA256, [System.Security.Cryptography.RSASignaturePadding]::Pkcs1)
        $sigB64 = [Convert]::ToBase64String($signature)

        $expiryDate = [DateTimeOffset]::FromUnixTimeSeconds($expiryEpoch).ToLocalTime().ToString('yyyy-MM-dd HH:mm')
        return @{ Content = "$payload`n$sigB64"; Expiry = $expiryDate }
    }
    finally {
        $rsa.Dispose()
    }
}

# --- Eventos ---
$btnPaste.Add_Click({
    try {
        $clip = [System.Windows.Forms.Clipboard]::GetText()
        if (Test-HwidFormat $clip) {
            $txtHwid.Text = $clip.ToLowerInvariant()
            $lblResult.Text = 'HWID pegado del portapapeles. / HWID pasted from clipboard.'
            $lblResult.ForeColor = [System.Drawing.Color]::Green
        } else {
            $lblResult.Text = 'El portapapeles no contiene un HWID valido (64 hex). / Clipboard does not contain a valid HWID (64 hex).'
            $lblResult.ForeColor = [System.Drawing.Color]::Red
        }
    } catch {
        $lblResult.Text = 'No se pudo leer el portapapeles. / Could not read clipboard.'
        $lblResult.ForeColor = [System.Drawing.Color]::Red
    }
})

$btnGenerate.Add_Click({
    if (-not $script:privateKeyExists) {
        $lblResult.Text = 'Falta keys/private.xml. Ejecuta new-key.ps1 primero. / Missing keys/private.xml. Run new-key.ps1 first.'
        $lblResult.ForeColor = [System.Drawing.Color]::Red
        return
    }
    $hwid = $txtHwid.Text.Trim()
    if (-not (Test-HwidFormat $hwid)) {
        $lblResult.Text = 'HWID invalido: debe ser 64 caracteres hex (SHA-256). / Invalid HWID: must be 64 hex chars (SHA-256).'
        $lblResult.ForeColor = [System.Drawing.Color]::Red
        return
    }
    $hwid = $hwid.ToLowerInvariant()
    $days = [int]$cmbDays.SelectedItem.ToString().Split(' ')[0]

    try {
        $lic = Generate-License $hwid $days
        $txtOutput.Text = $lic.Content
        $script:generatedContent = $lic.Content
        $btnCopy.Enabled = $true
        $btnSave.Enabled = $true
        $lblResult.Text = "Licencia generada. Expira / License generated. Expires: $($lic.Expiry) (local)"
        $lblResult.ForeColor = [System.Drawing.Color]::Green
    } catch {
        $lblResult.Text = "Error al firmar / Signing error: $($_.Exception.Message)"
        $lblResult.ForeColor = [System.Drawing.Color]::Red
    }
})

$btnCopy.Add_Click({
    if (-not $script:generatedContent) { return }
    [System.Windows.Forms.Clipboard]::SetText($script:generatedContent)
    $lblResult.Text = 'Licencia copiada al portapapeles (2 lineas). Enviala con Ctrl+V. / License copied (2 lines). Send with Ctrl+V.'
    $lblResult.ForeColor = [System.Drawing.Color]::Green
})

$btnSave.Add_Click({
    if (-not $script:generatedContent) { return }
    $hwid8 = $txtHwid.Text.Trim().ToLowerInvariant().Substring(0, 8)
    $dlg = New-Object System.Windows.Forms.SaveFileDialog
    $dlg.Filter = 'Licencia Kryptopz (*.lic)|*.lic|Todos / All (*.*)|*.*'
    $dlg.FileName = "license_$hwid8.lic"
    $dlg.Title = 'Guardar licencia / Save license'
    if ($dlg.ShowDialog() -eq 'OK') {
        try {
            [System.IO.File]::WriteAllText($dlg.FileName, $script:generatedContent)
            $lblResult.Text = "Licencia guardada en / License saved to $($dlg.FileName)"
            $lblResult.ForeColor = [System.Drawing.Color]::Green
        } catch {
            $lblResult.Text = "Error al guardar / Save error: $($_.Exception.Message)"
            $lblResult.ForeColor = [System.Drawing.Color]::Red
        }
    }
})

# --- Auto-pegar el HWID si ya esta en el portapapeles ---
try {
    $clip = [System.Windows.Forms.Clipboard]::GetText()
    if (Test-HwidFormat $clip) {
        $txtHwid.Text = $clip.ToLowerInvariant()
        $lblResult.Text = 'HWID detectado en el portapapeles. / HWID detected in clipboard.'
        $lblResult.ForeColor = [System.Drawing.Color]::Green
    }
} catch { }

# --- Montaje y ejecucion ---
$form.Controls.Add($lblHwid)
$form.Controls.Add($txtHwid)
$form.Controls.Add($btnPaste)
$form.Controls.Add($lblDays)
$form.Controls.Add($cmbDays)
$form.Controls.Add($btnGenerate)
$form.Controls.Add($lblResult)
$form.Controls.Add($txtOutput)
$form.Controls.Add($btnCopy)
$form.Controls.Add($btnSave)
$form.Controls.Add($lblFooter)
$form.AcceptButton = $btnGenerate

[void]$form.ShowDialog()
