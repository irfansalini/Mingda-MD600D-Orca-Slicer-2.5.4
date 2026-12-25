# Opens the installed application in several ways, takes a picture of each and reports how it went.
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$settings = "$env:APPDATA\MINGDA-Slicer"
$model = (Resolve-Path "$env:DATA/block.stl").Path

# The runner has no graphics card, so Mesa draws the 3D view.
gh release download -R pal1000/mesa-dist-win -p '*-release-msvc.7z' -D mesa
7z x -y -omesa (Get-ChildItem mesa -Filter *.7z).FullName | Out-Null

function Test-Window([string] $name, [bool] $mesa, [bool] $configured, [string] $file) {
    "===== $name"
    Remove-Item "$env:APP\opengl32.dll", "$env:APP\libgallium_wgl.dll" -ErrorAction SilentlyContinue
    Remove-Item $settings -Recurse -Force -ErrorAction SilentlyContinue
    if ($mesa) { Copy-Item mesa/x64/opengl32.dll, mesa/x64/libgallium_wgl.dll $env:APP }
    if ($configured) {
        New-Item -ItemType Directory -Force $settings | Out-Null
        Copy-Item "$env:DATA/MINGDA-Slicer.conf" $settings
    }
    $start = Get-Date
    $options = @{ PassThru = $true; FilePath = "$env:APP\mingda-slicer.exe"; RedirectStandardOutput = "$name.out"; RedirectStandardError = "$name.err" }
    if ($file) { $options.ArgumentList = "`"$file`"" }
    $p = Start-Process @options
    $null = $p.Handle # keeps the exit code
    for ($i = 0; $i -lt 50 -and -not $p.HasExited; $i++) { Start-Sleep 1 }
    $p.Refresh()
    if ($p.HasExited) { "closed after $([int]($p.ExitTime - $start).TotalSeconds) s, exit code 0x{0:X8}" -f $p.ExitCode }
    else { "RUNNING, window: $($p.MainWindowTitle)" }
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $picture = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    [System.Drawing.Graphics]::FromImage($picture).CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    $picture.Save("$PWD\$name.png")
    # Also in the log, for tools which cannot download artifacts.
    "PNG-BEGIN $name"
    [Convert]::ToBase64String([IO.File]::ReadAllBytes("$PWD\$name.png")) -split '(.{4000})' | Where-Object { $_ }
    'PNG-END'
    Get-Content "$name.out", "$name.err" -ErrorAction SilentlyContinue | Select-Object -Last 15
    Get-ChildItem $settings -Recurse -Filter *.log* -File -ErrorAction SilentlyContinue | ForEach-Object { "--- $($_.Name)"; Get-Content $_.FullName -Tail 25 }
    Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Level = 2; StartTime = $start } -ErrorAction SilentlyContinue | Select-Object -First 3 | ForEach-Object { "--- event $($_.ProviderName)"; $_.Message }
    if (-not $p.HasExited) { $p.Kill(); $p.WaitForExit() }
}

Test-Window 'first-start' $true $false ''
Test-Window 'with-model' $true $true $model
Test-Window 'no-graphics' $false $true ''
