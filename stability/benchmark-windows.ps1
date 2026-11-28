# Measure a real locally built game during gameplay. No ROMs are uploaded.
[CmdletBinding()]
param(
    [ValidateSet('mono','dx','sml2','sml2dx')][string]$Game = 'sml2',
    [ValidateRange(5,3600)][int]$Seconds = 60,
    [string]$Output
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$editions=Get-Content -LiteralPath (Join-Path $root 'compilador/ediciones.json') -Raw | ConvertFrom-Json
$exe=Join-Path (Join-Path $root 'salida') $editions.$Game.exe
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Compila primero la edicion seleccionada.' }
if (-not $Output) { $Output=Join-Path (Join-Path $root 'registros') ("benchmark-{0}-{1}.csv" -f $Game,(Get-Date -Format 'yyyyMMdd-HHmmss')) }
$Output=[IO.Path]::GetFullPath($Output)
[void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Output))
if (Test-Path -LiteralPath $Output) { throw 'El archivo de salida ya existe.' }
if (-not ('SmlBenchmarkWindow' -as [type])) {
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class SmlBenchmarkWindow {
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
}
'@
}
$p=Start-Process -FilePath $exe -WorkingDirectory (Split-Path -Parent $exe) -PassThru
$rows=New-Object System.Collections.Generic.List[object]
try {
    for ($i=0; $i -lt 100; $i++) {
        $p.Refresh()
        if ($p.HasExited) { throw 'El juego se cerro durante el inicio.' }
        if ($p.MainWindowHandle -ne 0) { break }
        Start-Sleep -Milliseconds 100
    }
    if ($p.MainWindowHandle -eq 0) { throw 'No se encontro la ventana.' }
    [void][SmlBenchmarkWindow]::PostMessage($p.MainWindowHandle,0x111,[IntPtr]109,[IntPtr]::Zero)
    $timer=[Diagnostics.Stopwatch]::StartNew()
    $prevTime=$timer.Elapsed.TotalSeconds
    $prevCpu=$p.TotalProcessorTime.TotalSeconds
    Write-Host 'Juega normalmente durante la medicion. Mantener el juego enfocado mejora la comparabilidad.'
    while ($timer.Elapsed.TotalSeconds -lt $Seconds) {
        Start-Sleep -Milliseconds 1000
        $p.Refresh()
        if ($p.HasExited) { break }
        $t=$timer.Elapsed.TotalSeconds
        $cpu=$p.TotalProcessorTime.TotalSeconds
        $elapsed=$t-$prevTime
        if ($elapsed -le 0) { continue }
        $fps=$null; $draw=$null
        if ($p.MainWindowTitle -match 'FPS (\d+) \| Draw (\d+)') { $fps=[int]$Matches[1]; $draw=[int]$Matches[2] }
        $rows.Add([pscustomobject]@{
            game=$Game; elapsed_s=[math]::Round($t,3)
            cpu_one_core_pct=[math]::Round(100*($cpu-$prevCpu)/$elapsed,2)
            working_set_mib=[math]::Round($p.WorkingSet64/1MB,3)
            private_mib=[math]::Round($p.PrivateMemorySize64/1MB,3)
            peak_working_set_mib=[math]::Round($p.PeakWorkingSet64/1MB,3)
            fps=$fps; drawn_fps=$draw
        })
        $prevTime=$t; $prevCpu=$cpu
    }
} finally {
    if ($rows.Count) { $rows | Export-Csv -LiteralPath $Output -NoTypeInformation -Encoding UTF8; Write-Host "CSV: $Output" }
    $p.Dispose() # leave the game running; never force-close an active save
}
