param(
    [string]$Cli = "build/Release/PishrinkNative.Cli.exe"
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$work = Join-Path $env:RUNNER_TEMP "pishrink-native-integration"
if (Test-Path $work) { Remove-Item -Recurse -Force $work }
New-Item -ItemType Directory -Force $work | Out-Null

$setup = Join-Path $work "setup-x86_64.exe"
$cygroot = Join-Path $work "cygroot"
$backend = Join-Path $work "backend"
New-Item -ItemType Directory -Force $cygroot,$backend | Out-Null

Write-Host "Downloading Cygwin setup for the integration fixture..."
Invoke-WebRequest -Uri "https://cygwin.com/setup-x86_64.exe" -OutFile $setup
$setupArgs = @(
    "-q", "-B", "-n", "-N", "-d",
    "-R", $cygroot,
    "-s", "https://mirrors.kernel.org/sourceware/cygwin/",
    "-P", "e2fsprogs"
)
$setupProcess = Start-Process -FilePath $setup -ArgumentList $setupArgs -Wait -PassThru -NoNewWindow
if ($setupProcess.ExitCode -ne 0) { throw "Cygwin setup failed with exit code $($setupProcess.ExitCode)" }

$mke2fs = Get-ChildItem -Path $cygroot -Filter mke2fs.exe -Recurse | Select-Object -First 1 -ExpandProperty FullName
$e2fsck = Get-ChildItem -Path $cygroot -Filter e2fsck.exe -Recurse | Select-Object -First 1 -ExpandProperty FullName
$resize2fs = Get-ChildItem -Path $cygroot -Filter resize2fs.exe -Recurse | Select-Object -First 1 -ExpandProperty FullName
if (-not $mke2fs -or -not $e2fsck -or -not $resize2fs) { throw "e2fsprogs fixture tools were not installed" }

$cygBin = Join-Path $cygroot "bin"
$env:PATH = "$cygBin;$env:PATH"

Copy-Item $e2fsck (Join-Path $backend "e2fsck.exe")
Copy-Item $resize2fs (Join-Path $backend "resize2fs.exe")
Get-ChildItem (Join-Path $cygroot "bin") -Filter "cyg*.dll" | Copy-Item -Destination $backend

$rootfs = Join-Path $work "rootfs.ext4"
$rootBytes = 64MB
$stream = [System.IO.File]::Open($rootfs, [System.IO.FileMode]::Create, [System.IO.FileAccess]::ReadWrite)
$stream.SetLength($rootBytes)
$stream.Dispose()

& $mke2fs -F -t ext4 -b 4096 $rootfs 16384
if ($LASTEXITCODE -ne 0) { throw "mke2fs failed with exit code $LASTEXITCODE" }

$input = Join-Path $work "input.img"
$output = Join-Path $work "output-shrunk.img"
$sector = 512L
$bootStart = 2048L
$bootSectors = 8192L
$rootStart = 12288L
$rootSectors = $rootBytes / $sector
$imageSectors = $rootStart + $rootSectors + 4096L

$image = [System.IO.File]::Open($input, [System.IO.FileMode]::Create, [System.IO.FileAccess]::ReadWrite)
$image.SetLength($imageSectors * $sector)

$mbr = New-Object byte[] 512
$mbr[510] = 0x55
$mbr[511] = 0xAA
$mbr[446 + 4] = 0x0C
[BitConverter]::GetBytes([uint32]$bootStart).CopyTo($mbr, 446 + 8)
[BitConverter]::GetBytes([uint32]$bootSectors).CopyTo($mbr, 446 + 12)
$mbr[462 + 4] = 0x83
[BitConverter]::GetBytes([uint32]$rootStart).CopyTo($mbr, 462 + 8)
[BitConverter]::GetBytes([uint32]$rootSectors).CopyTo($mbr, 462 + 12)
$image.Position = 0
$image.Write($mbr, 0, $mbr.Length)

$sentinel = [Text.Encoding]::ASCII.GetBytes("PISHRINK_NATIVE_BOOT_SENTINEL")
$image.Position = $bootStart * $sector
$image.Write($sentinel, 0, $sentinel.Length)

$root = [System.IO.File]::OpenRead($rootfs)
$image.Position = $rootStart * $sector
$root.CopyTo($image)
$root.Dispose()
$image.Dispose()

$sourceHashBefore = (Get-FileHash $input -Algorithm SHA256).Hash
$originalSize = (Get-Item $input).Length

Write-Host "Inspecting synthetic Raspberry Pi style image..."
& $Cli inspect $input
if ($LASTEXITCODE -ne 0) { throw "inspect failed" }

Write-Host "Running real Windows shrink integration test..."
& $Cli shrink $input $output $backend
if ($LASTEXITCODE -ne 0) { throw "shrink failed" }

if (-not (Test-Path $output)) { throw "output image was not created" }
$newSize = (Get-Item $output).Length
if ($newSize -ge $originalSize) { throw "output image was not reduced" }

$sourceHashAfter = (Get-FileHash $input -Algorithm SHA256).Hash
if ($sourceHashAfter -ne $sourceHashBefore) { throw "source image was modified" }

$verify = [System.IO.File]::OpenRead($output)
$verify.Position = $bootStart * $sector
$actual = New-Object byte[] $sentinel.Length
[void]$verify.Read($actual, 0, $actual.Length)
$verify.Dispose()
if ([Text.Encoding]::ASCII.GetString($actual) -ne [Text.Encoding]::ASCII.GetString($sentinel)) { throw "boot partition data changed" }

Write-Host "Inspecting final image..."
& $Cli inspect $output
if ($LASTEXITCODE -ne 0) { throw "final inspect failed" }

Write-Host "Integration test passed. $originalSize -> $newSize bytes"
