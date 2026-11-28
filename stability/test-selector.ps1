# Exercise the shipped Win32 menu on Windows with harmless stub executables.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $env:RUNNER_TEMP ('Native Collection Test ' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $out | Out-Null
$env:CLANG = (Get-Command clang.exe).Source
$env:LLD_LINK = (Get-Command lld-link.exe).Source
& python (Join-Path $root 'compilar.py') --game selector --out-dir $out
if ($LASTEXITCODE) { throw 'Building selector failed' }
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class MenuProbe {
    [DllImport("user32")] public static extern IntPtr GetDlgItem(IntPtr window, int id);
    [DllImport("user32")] public static extern bool IsWindowEnabled(IntPtr window);
    [DllImport("user32")] public static extern bool PostMessage(IntPtr window, uint message, IntPtr w, IntPtr l);
    [DllImport("user32")] public static extern IntPtr SendMessage(IntPtr window, uint message, IntPtr w, IntPtr l);
}
'@
function Open-Selector {
    $p = Start-Process -FilePath (Join-Path $out 'Coleccion.exe') -WorkingDirectory $env:RUNNER_TEMP -PassThru
    for ($i = 0; $i -lt 100; $i++) {
        $p.Refresh()
        if ($p.HasExited) { throw "Selector exited with $($p.ExitCode)" }
        if ($p.MainWindowHandle -ne 0) { return $p }
        Start-Sleep -Milliseconds 100
    }
    $p.Kill()
    throw 'Selector window did not open'
}
function Check-Buttons($window, $active) {
    for ($id = 0; $id -lt 4; $id++) {
        $button = [MenuProbe]::GetDlgItem($window, 100+$id)
        if ($button -eq [IntPtr]::Zero -or [MenuProbe]::IsWindowEnabled($button) -ne ($id -eq $active)) {
            throw "Unexpected availability for button $id"
        }
    }
}
$editions = Get-Content -LiteralPath (Join-Path $root 'compilador/ediciones.json') -Raw | ConvertFrom-Json
$testSource = 'using System; using System.IO; public class Probe { public static void Main() { File.WriteAllText("launched.txt", AppDomain.CurrentDomain.FriendlyName); } }'
$stub = Join-Path $out 'stub.exe'
Add-Type -TypeDefinition $testSource -OutputAssembly $stub -OutputType WindowsApplication
$p = Open-Selector
try { Check-Buttons $p.MainWindowHandle -1 } finally { if (!$p.HasExited) { $p.Kill(); $p.WaitForExit() }; $p.Dispose() }
$p = Open-Selector
$refreshFile = Join-Path $out $editions.sml2.exe
try {
    Check-Buttons $p.MainWindowHandle -1
    Copy-Item -LiteralPath $stub -Destination $refreshFile
    [void][MenuProbe]::SendMessage($p.MainWindowHandle, 6, [IntPtr]1, [IntPtr]::Zero)
    Check-Buttons $p.MainWindowHandle 2
    Remove-Item -LiteralPath $refreshFile
    [void][MenuProbe]::SendMessage($p.MainWindowHandle, 6, [IntPtr]1, [IntPtr]::Zero)
    Check-Buttons $p.MainWindowHandle -1
} finally {
    if (!$p.HasExited) { $p.Kill(); $p.WaitForExit() }; $p.Dispose()
    if (Test-Path -LiteralPath $refreshFile) { Remove-Item -LiteralPath $refreshFile }
}
$index = 0
foreach ($edition in $editions.PSObject.Properties) {
    $file = Join-Path $out $edition.Value.exe
    $marker = Join-Path $out 'launched.txt'
    Copy-Item -LiteralPath $stub -Destination $file
    $p = Open-Selector
    try {
        Check-Buttons $p.MainWindowHandle $index
        $button = [MenuProbe]::GetDlgItem($p.MainWindowHandle, 100+$index)
        if (![MenuProbe]::PostMessage($button, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)) { throw 'BM_CLICK failed' }
        if (!$p.WaitForExit(5000) -or $p.ExitCode -ne 0) { throw 'Selector did not exit cleanly after launch' }
        for ($i = 0; $i -lt 60 -and !(Test-Path -LiteralPath $marker); $i++) { Start-Sleep -Milliseconds 100 }
        if ((Get-Content -LiteralPath $marker -Raw) -ne $edition.Value.exe) { throw 'Wrong child or working directory' }
    } finally {
        if (!$p.HasExited) { $p.Kill(); $p.WaitForExit() }
        $p.Dispose()
    }
    # The child writes its marker before exiting; Windows locks its image
    # until process teardown. Retry only the expected transient file lock.
    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    while (Test-Path -LiteralPath $file) {
        try { Remove-Item -LiteralPath $file -ErrorAction Stop }
        catch [System.UnauthorizedAccessException] {
            if ([DateTime]::UtcNow -ge $deadline) { throw }
            Start-Sleep -Milliseconds 100
        }
        catch [System.IO.IOException] {
            if ([DateTime]::UtcNow -ge $deadline) { throw }
            Start-Sleep -Milliseconds 100
        }
    }
    Remove-Item -LiteralPath $marker
    $index++
}
Write-Host 'Verified the empty collection and each of the four launch targets.'
