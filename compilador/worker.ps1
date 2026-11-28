param(
    [ValidateSet('setup','build','import')][string]$Action = 'build',
    [ValidateSet('mono','dx','sml2','sml2dx','both','all','selector')][string]$Game = 'both',
    [ValidateRange(1,4)][int]$Jobs = 2,
    [string]$Source = ''
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$root = Split-Path -Parent $PSScriptRoot
$deps = Join-Path $root '.herramientas'
$out = Join-Path $root 'salida'
$manifest = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'dependencias.json') -Raw | ConvertFrom-Json
$lock = $null
$exitCode = 1

function Log([string]$message) {
    Write-Host ('[{0:HH:mm:ss}] {1}' -f (Get-Date), $message)
}
function Fetch-Package($package, [string]$name, [string[]]$required, [bool]$nested) {
    $dest = Join-Path $deps $package.folder
    $marker = Join-Path $dest '.completo'
    $ok = (Test-Path -LiteralPath $marker -PathType Leaf) -and ((Get-Content -LiteralPath $marker -Raw).Trim() -eq $package.hash)
    foreach ($file in $required) { $ok = $ok -and (Test-Path -LiteralPath (Join-Path $dest $file) -PathType Leaf) }
    if ($ok) { Log "$name ya disponible (sin descarga)."; return $dest }
    $zip = Join-Path $deps ($package.folder + '.zip.part')
    $stage = Join-Path $deps ($package.folder + '.extrayendo')
    try {
        if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
        $valid = $false
        for ($attempt = 1; $attempt -le 3; $attempt++) {
            try {
                Log "Descargando $name ($attempt/3): $($package.url)"
                Invoke-WebRequest -UseBasicParsing -Uri $package.url -OutFile $zip -TimeoutSec 1800
                $actual = (Get-FileHash -LiteralPath $zip -Algorithm $package.algorithm).Hash
                if ($actual -ne $package.hash) { throw "Hash $($package.algorithm) incorrecto: $actual" }
                $valid = $true
                break
            } catch {
                Log "Error de descarga: $($_.Exception.Message)"
                if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
                if ($attempt -lt 3) { Start-Sleep -Seconds 2 }
            }
        }
        if (-not $valid) { throw "No se pudo descargar y verificar $name." }
        Log "Verificado $($package.algorithm). Extrayendo $name..."
        # The downloaded ZIP is pinned and checked before extraction.
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        [System.IO.Compression.ZipFile]::ExtractToDirectory($zip, $stage)
        $payload = $stage
        if ($nested) { $payload = Join-Path $stage $package.folder }
        foreach ($file in $required) {
            if (-not (Test-Path -LiteralPath (Join-Path $payload $file) -PathType Leaf)) { throw "Falta $file en $name." }
        }
        if (Test-Path -LiteralPath $dest) { Remove-Item -LiteralPath $dest -Recurse -Force }
        Move-Item -LiteralPath $payload -Destination $dest
        Set-Content -LiteralPath (Join-Path $dest '.completo') -Value $package.hash -Encoding ASCII
        Log "$name listo."
        return $dest
    } finally {
        if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
        if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
    }
}
try {
    if (-not [Environment]::Is64BitOperatingSystem -or $env:PROCESSOR_ARCHITECTURE -notin @('AMD64','x86') -or ($env:PROCESSOR_ARCHITEW6432 -and $env:PROCESSOR_ARCHITEW6432 -ne 'AMD64')) {
        throw 'Este compilador portable requiere Windows x64 (Intel/AMD). El juego generado sigue siendo x86.'
    }
    New-Item -ItemType Directory -Force -Path $deps,$out | Out-Null
    try { $lock = [IO.File]::Open((Join-Path $deps 'compilacion.lock'), [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None) }
    catch { throw 'Hay otra compilacion o preparacion de herramientas en curso.' }
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    Log "Proyecto: $root"
    $pyDir = Fetch-Package $manifest.python 'Python portable' @('python.exe','python312.zip','python312.dll') $false
    $llvmDir = Fetch-Package $manifest.llvm 'LLVM-MinGW portable' @('bin\clang-20.exe','bin\ld.lld.exe') $true
    $python = Join-Path $pyDir 'python.exe'
    $bin = Join-Path $llvmDir 'bin'
    $clang = Join-Path $bin 'clang-20.exe'
    $linker = Join-Path $bin 'lld-link.exe'
    # LLVM-MinGW ships the multi-call LLD binary as ld.lld.exe; its name selects the COFF driver.
    $ld = Join-Path $bin 'ld.lld.exe'
    if (-not (Test-Path -LiteralPath $linker) -or (Get-Item -LiteralPath $linker).Length -ne (Get-Item -LiteralPath $ld).Length) {
        $aliasTemp = $linker + '.part'
        Copy-Item -LiteralPath $ld -Destination $aliasTemp -Force
        Move-Item -LiteralPath $aliasTemp -Destination $linker -Force
    }
    $env:CLANG = $clang
    $env:LLD_LINK = $linker
    $env:Path = "$bin;$pyDir;$env:Path"
    $env:PYTHONUTF8 = '1'
    $env:PYTHONUNBUFFERED = '1'
    Set-Location -LiteralPath $root
    Log 'Comprobando las herramientas...'
    & $python --version; if ($LASTEXITCODE -ne 0) { throw 'Python no funciona.' }
    & $clang --version; if ($LASTEXITCODE -ne 0) { throw 'Clang no funciona.' }
    & $linker --version; if ($LASTEXITCODE -ne 0) { throw 'LLD COFF no funciona.' }
    if ($Action -eq 'build') {
        Log "Compilando $Game, $Jobs procesos. No se modifican las optimizaciones del motor."
        & $python -X utf8 -u (Join-Path $root 'compilar.py') --game $Game --jobs $Jobs --out-dir $out
        if ($LASTEXITCODE -ne 0) { throw "Compilacion fallida (codigo $LASTEXITCODE). Consulta el registro de errores." }
        Log "Ejecutables generados en $out"
    } elseif ($Action -eq 'import') {
        if (-not $Source) { throw 'Falta el archivo a importar.' }
        & $python -X utf8 -u (Join-Path $root 'importar_roms.py') $Source
        if ($LASTEXITCODE -ne 0) { throw 'Importacion fallida. Consulta el registro.' }
        Log 'Importacion terminada. Selecciona una edicion y compila.'
    } else { Log 'Dependencias preparadas. Ya puedes compilar sin Internet.' }
    $exitCode = 0
} catch {
    [Console]::Error.WriteLine($_.ToString())
    Log 'Operacion fallida. Revisa el registro; puedes volver a intentar.'
} finally {
    if ($null -ne $lock) { $lock.Dispose() }
}
exit $exitCode
