$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()
$root = Split-Path -Parent $PSScriptRoot
$roms = Join-Path $root 'roms'
$logs = Join-Path $root 'registros'
$out = Join-Path $root 'salida'
New-Item -ItemType Directory -Force -Path $logs,$out | Out-Null
$script:process = $null
$script:logPath = $null
$script:errPath = $null
$script:operation = ''
$selector = Join-Path $out 'Coleccion.exe'
$editions = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'ediciones.json') -Raw | ConvertFrom-Json
$choices = @('both') + @($editions.PSObject.Properties.Name) + @('all','selector')
$form = New-Object Windows.Forms.Form
$form.Text = 'Super Mario Land Native Collection | Compilador portable'
$form.StartPosition = 'CenterScreen'
$form.ClientSize = New-Object Drawing.Size(740, 570)
$form.MinimumSize = New-Object Drawing.Size(756,609)
$form.AutoScaleMode = 'Dpi'
$form.Font = New-Object Drawing.Font('Segoe UI', 10)
$form.BackColor = [Drawing.Color]::FromArgb(245,247,250)
function Label($text,$x,$y,$w,$h) {
    $l = New-Object Windows.Forms.Label
    $l.Text = $text; $l.SetBounds($x,$y,$w,$h); $form.Controls.Add($l); return $l
}
function Button($text,$x,$y,$w,$h) {
    $b = New-Object Windows.Forms.Button
    $b.Text = $text; $b.SetBounds($x,$y,$w,$h); $b.UseVisualStyleBackColor = $true
    $form.Controls.Add($b); return $b
}
$heading = Label 'NATIVE 160  /  COMPILADOR' 18 12 700 36
$heading.Font = New-Object Drawing.Font('Segoe UI',19,[Drawing.FontStyle]::Bold)
$heading.ForeColor = [Drawing.Color]::FromArgb(25,48,70)
$sub = Label 'AOT hibrida  |  Win32 x86  |  160 x 144 internos | Escalado adaptable' 20 51 700 25
$sub.ForeColor = [Drawing.Color]::FromArgb(80,95,110)
$null = Label 'Juego a compilar' 20 91 300 22
$null = Label 'Procesos simultaneos' 400 91 200 22
$game = New-Object Windows.Forms.ComboBox
$game.DropDownStyle = 'DropDownList'; $game.SetBounds(20,116,358,30)
[void]$game.Items.Add('Land 1 (ambas ediciones)')
foreach ($edition in $editions.PSObject.Properties) { [void]$game.Items.Add($edition.Value.label) }
[void]$game.Items.AddRange(@('Coleccion completa (4 ediciones)','Solo selector (sin ROMs)'))
$game.SelectedIndex = 0; $form.Controls.Add($game)
$jobs = New-Object Windows.Forms.NumericUpDown
$jobs.SetBounds(400,116,72,30); $jobs.Minimum=1; $jobs.Maximum=4; $jobs.Value=2; $form.Controls.Add($jobs)
$null = Label '1 = menos RAM' 485 119 200 25
$build = Button 'Compilar' 20 163 190 40
$build.Font = New-Object Drawing.Font('Segoe UI',11,[Drawing.FontStyle]::Bold)
$setup = Button 'Preparar dependencias' 222 163 204 40
$open = Button 'Abrir salida' 438 163 135 40
$logBtn = Button 'Importar ZIP' 585 163 135 40
$depsLabel = Label '' 20 212 700 26
$depsLabel.ForeColor = [Drawing.Color]::FromArgb(80,95,110)
$progress = New-Object Windows.Forms.ProgressBar
$progress.SetBounds(20,244,700,12); $progress.Anchor = 'Top,Left,Right'; $form.Controls.Add($progress)
$status = Label 'Listo para compilar' 20 265 700 28
$status.Font = New-Object Drawing.Font('Segoe UI',10,[Drawing.FontStyle]::Bold)
$log = New-Object Windows.Forms.TextBox
$log.SetBounds(20,299,700,200); $log.Anchor = 'Top,Bottom,Left,Right'
$log.Multiline=$true; $log.ReadOnly=$true; $log.ScrollBars='Both'; $log.WordWrap=$false
$log.BackColor=[Drawing.Color]::FromArgb(24,34,46); $log.ForeColor=[Drawing.Color]::FromArgb(225,236,244)
$log.Font = New-Object Drawing.Font('Consolas',9); $form.Controls.Add($log)
$play = Button 'Abrir coleccion' 20 512 180 36
$romFolder = Button 'Carpeta ROMs' 212 512 150 36
$romFolder.Anchor = 'Bottom,Left'
$cancel = Button 'Cancelar tarea' 405 512 120 36
$copy = Button 'Copiar registro' 535 512 185 36
$play.Anchor = 'Bottom,Left'
$copy.Anchor = 'Bottom,Right'; $cancel.Anchor = 'Bottom,Left'
function Refresh-Ready {
    $tools = Join-Path $root '.herramientas'
    $ready = (Test-Path -LiteralPath (Join-Path $tools 'python-3.12.10\.completo')) -and (Test-Path -LiteralPath (Join-Path $tools 'python-3.12.10\python.exe')) -and (Test-Path -LiteralPath (Join-Path $tools 'llvm-mingw-20250528-ucrt-x86_64\.completo')) -and (Test-Path -LiteralPath (Join-Path $tools 'llvm-mingw-20250528-ucrt-x86_64\bin\clang-20.exe')) -and (Test-Path -LiteralPath (Join-Path $tools 'llvm-mingw-20250528-ucrt-x86_64\bin\ld.lld.exe'))
    if ($ready) { $depsLabel.Text = 'Dependencias locales disponibles. No necesitas Internet.' }
    else { $depsLabel.Text = 'Primera vez: descarga automatica de Python y LLVM (~156 MiB).' }
    $idle = $null -eq $script:process
    $cancel.Enabled = -not $idle
    $play.Enabled = $idle -and (Test-Path -LiteralPath $selector -PathType Leaf)
    foreach ($control in @($build,$setup,$game,$jobs,$logBtn)) { $control.Enabled = $idle }
}
function Read-Shared($path) {
    if (-not $path -or -not (Test-Path -LiteralPath $path)) { return '' }
    try {
        $fs = [IO.File]::Open($path,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::ReadWrite)
        try { $sr = New-Object IO.StreamReader($fs); try { return $sr.ReadToEnd() } finally { $sr.Dispose() } }
        finally { $fs.Dispose() }
    } catch { return '' }
}
function Update-Log {
    $new = Read-Shared $script:logPath
    $err = Read-Shared $script:errPath
    if ($err) { $new += "`r`n--- Diagnosticos ---`r`n" + $err }
    if ($log.Text -ne $new) { $log.Text = $new; $log.SelectionStart = $log.TextLength; $log.ScrollToCaret() }
}
function Import-Required([string]$name,[string]$title,[string]$filter) {
    $dest = Join-Path $roms $name
    if (Test-Path -LiteralPath $dest -PathType Leaf) { return $true }
    $dialog = New-Object Windows.Forms.OpenFileDialog
    $dialog.Title = $title; $dialog.Filter = $filter; $dialog.CheckFileExists = $true
    try {
        if ($dialog.ShowDialog($form) -ne [Windows.Forms.DialogResult]::OK) { return $false }
        Copy-Item -LiteralPath $dialog.FileName -Destination $dest
        return $true
    } finally { $dialog.Dispose() }
}
function Start-Worker([string]$action,[string]$source = '') {
    if ($null -ne $script:process) { return }
    try {
        $stamp = (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '-' + $PID
        $script:logPath = Join-Path $logs ($stamp + '.log')
        $script:errPath = Join-Path $logs ($stamp + '.err.log')
        $script:operation = $action
        $selected = $choices[$game.SelectedIndex]
        if ($action -eq 'build') {
            if ($selected -in @('both','mono','all')) {
                if (-not (Import-Required 'sml_rev1.gb' 'Selecciona Super Mario Land World Rev 1 (1.1)' 'Game Boy (*.gb)|*.gb|Todos (*.*)|*.*')) { return }
            }
            if ($selected -in @('both','dx','all') -and -not (Test-Path -LiteralPath (Join-Path $roms 'smldx.gbc'))) {
                if (-not (Import-Required 'sml_v1.0.gb' 'Selecciona Super Mario Land World v1.0 para DX' 'Game Boy (*.gb)|*.gb|Todos (*.*)|*.*')) { return }
                if (-not (Import-Required 'smldx.ips' 'Selecciona el IPS de Super Mario Land DX 2.0 (Toruzz)' 'IPS (*.ips)|*.ips|Todos (*.*)|*.*')) { return }
            }
            $needsLand2DX = $selected -in @('sml2dx','all') -and -not (Test-Path -LiteralPath (Join-Path $roms 'sml2dx.gbc') -PathType Leaf)
            if ($selected -in @('sml2','all') -or $needsLand2DX) {
                if (-not (Import-Required 'sml2.gb' 'Selecciona Super Mario Land 2 USA/Europe v1.0 (sin Rev)' 'Game Boy (*.gb)|*.gb|Todos (*.*)|*.*')) { return }
            }
            if ($needsLand2DX) {
                if (-not (Import-Required 'sml2dx.ips' 'Selecciona SML2DXv181.ips (USA/Europe)' 'IPS (*.ips)|*.ips|Todos (*.*)|*.*')) { return }
            }
        }
        $worker = Join-Path $PSScriptRoot 'worker.ps1'
        $ps = Join-Path $PSHOME 'powershell.exe'
        $arguments = '-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "{0}" -Action {1} -Game {2} -Jobs {3}' -f $worker,$action,$selected,$jobs.Value
        if ($action -eq 'import') { $arguments += ' -Source "' + $source + '"' }
        $script:process = Start-Process -FilePath $ps -ArgumentList $arguments -WorkingDirectory $root -WindowStyle Hidden -RedirectStandardOutput $script:logPath -RedirectStandardError $script:errPath -PassThru
        $log.Clear(); $status.Text='Trabajando...'; $progress.Style='Marquee'; $progress.MarqueeAnimationSpeed=25
        Refresh-Ready
    } catch { $status.Text = 'No se pudo iniciar'; $log.Text = $_.ToString(); $script:process = $null; Refresh-Ready }
}
$build.Add_Click({Start-Worker 'build'})
$setup.Add_Click({Start-Worker 'setup'})
$open.Add_Click({Start-Process explorer.exe -ArgumentList ('"'+$out+'"')})
$logBtn.Add_Click({
    $dialog = New-Object Windows.Forms.OpenFileDialog
    $dialog.Title='Importar archivos privados por hash'; $dialog.Filter='ZIP y ROMs (*.zip;*.gb;*.gbc;*.ips)|*.zip;*.gb;*.gbc;*.ips'
    try { if ($dialog.ShowDialog($form) -eq [Windows.Forms.DialogResult]::OK) { Start-Worker 'import' $dialog.FileName } }
    finally { $dialog.Dispose() }
})
$romFolder.Add_Click({Start-Process explorer.exe -ArgumentList ('"'+$roms+'"')})
$play.Add_Click({try { Start-Process -FilePath $selector -WorkingDirectory $out } catch { [void][Windows.Forms.MessageBox]::Show($_.ToString()) }})
$cancel.Add_Click({
    if ($null -ne $script:process -and -not $script:process.HasExited) {
        $answer = [Windows.Forms.MessageBox]::Show('Cancelar la tarea actual? Las herramientas incompletas se descargaran nuevamente.','Compilador','YesNo','Question')
        if ($answer -eq [Windows.Forms.DialogResult]::Yes -and -not $script:process.HasExited) {
            $script:operation = 'cancelled'
            & (Join-Path $env:SystemRoot 'System32\taskkill.exe') /PID $script:process.Id /T /F | Out-Null
        }
    }
})
$copy.Add_Click({if ($log.TextLength -gt 0) {[Windows.Forms.Clipboard]::SetText($log.Text)}})
$timer = New-Object Windows.Forms.Timer
$timer.Interval = 500
$timer.Add_Tick({
    if ($null -eq $script:process) { return }
    Update-Log
    if ($script:process.HasExited) {
        $script:process.WaitForExit(); Update-Log
        $code = $script:process.ExitCode; $script:process.Dispose(); $script:process = $null
        $progress.Style='Blocks'; $progress.Value=0
        if ($code -eq 0) { $progress.Value=100; $status.Text = if ($script:operation -eq 'setup') {'Dependencias preparadas correctamente'} elseif ($script:operation -eq 'import') {'Archivos compatibles importados'} else {'Compilacion terminada correctamente'} }
        elseif ($script:operation -eq 'cancelled') { $status.Text = 'Tarea cancelada. Puedes volver a intentar.' }
        else { $status.Text = "Error ($code). Consulta el registro y vuelve a intentar." }
        Refresh-Ready
    }
})
$form.Add_FormClosing({param($sender,$e) if ($null -ne $script:process -and -not $script:process.HasExited) { $e.Cancel=$true; [void][Windows.Forms.MessageBox]::Show('Hay una tarea en curso. Espera a que termine antes de cerrar.','Compilador') }})
Refresh-Ready
$log.Text = "Selecciona un juego y pulsa Compilar.`r`nEl primer uso descarga las herramientas dentro de este proyecto.`r`nSe pediran las ROMs privadas y el IPS si faltan. Puedes importarlos por hash con Importar ZIP. Los EXE se guardan en salida\; registros en registros\."
$timer.Start()
try { [void]$form.ShowDialog() } finally { $timer.Stop(); $timer.Dispose(); $form.Dispose() }
