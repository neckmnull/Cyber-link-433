<#
.SYNOPSIS
    Turnkey builder, verifier, and flasher for Cyber-Link 433 (ESP32-C6 + E22-400MBH-SC).
.DESCRIPTION
    Handles Windows Cyrillic workspace paths automatically by staging to an ASCII build tree
    (default: C:\esp\work\CyberLink_Build), compiles ESP32-C6 Node 1, ESP32-C6 Node 2,
    STM32F103 BLACK RADIO POD (E22-400MBH-SC), and the in-circuit ESP32-C6 UART bridge,
    copies flash-ready outputs to dist\firmware\, and flashes over USB-C COM ports.
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tools\build_and_flash_device.ps1 -Action test
    powershell -ExecutionPolicy Bypass -File tools\build_and_flash_device.ps1 -Action build-all
    powershell -ExecutionPolicy Bypass -File tools\build_and_flash_device.ps1 -Action flash-node1 -Variant demo_lab -Port COM3
    powershell -ExecutionPolicy Bypass -File tools\build_and_flash_device.ps1 -Action flash-node1 -Variant release -Port COM3
    powershell -ExecutionPolicy Bypass -File tools\build_and_flash_device.ps1 -Action flash-node2 -Variant demo_lab -Port COM4
    powershell -ExecutionPolicy Bypass -File tools\build_and_flash_device.ps1 -Action flash-stm32-via-c6 -Port COM3
#>
param(
    [ValidateSet("test", "build-all", "build-c6", "build-stm32", "build-bridge", "flash-node1", "flash-node2", "flash-stm32-via-c6")]
    [string]$Action = "build-all",
    [string]$Port = "",
    [ValidateSet("dev", "staging", "release")]
    [string]$Profile = "dev",
    [ValidateSet("demo_lab", "release")]
    [string]$Variant = "demo_lab",
    # Release builds only: encrypts the key storage. The first start burns one eFuse key block of the
    # chip, which cannot be undone.
    [switch]$EncryptStorage,
    [string]$StageDir = "C:\esp\work\CyberLink_Build",
    [string]$IdfEnv = "C:\esp\idf-env.ps1",
    [string]$ArmToolchainBin = "C:\stm32\toolchain\xpack-arm-none-eabi-gcc-15.2.1-1.1\bin",
    [string]$E22Kit = "C:/stm32/e22_kit/project"
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$DistRoot = Join-Path $RepoRoot "dist\firmware"

# -Profile belongs to building. Ignoring it here would silently flash the lab firmware.
if ($Action -like "flash-node*" -and $PSBoundParameters.ContainsKey("Profile")) {
    throw "Use -Variant demo_lab or -Variant release to choose what to flash, not -Profile"
}

function Invoke-Checked {
    param([string]$Label, [scriptblock]$Block)
    Write-Host "`n=== $Label ===" -ForegroundColor Cyan
    & $Block
    if ($LASTEXITCODE -ne 0) {
        throw "$Label failed with exit code $LASTEXITCODE"
    }
}

function Copy-TreeRobocopy {
    param([string]$Src, [string]$Dst)
    New-Item -ItemType Directory -Force -Path $Dst | Out-Null
    & robocopy $Src $Dst /MIR /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) {
        throw "robocopy failed ($LASTEXITCODE): $Src -> $Dst"
    }
    $global:LASTEXITCODE = 0
}

function Sync-StageTree {
    Write-Host "`n=== Staging ASCII build workspace -> $StageDir ===" -ForegroundColor Cyan
    New-Item -ItemType Directory -Force -Path $StageDir | Out-Null
    foreach ($f in @("CMakeLists.txt", "dependencies.lock", "sdkconfig.defaults", "sdkconfig.c6.defaults")) {
        $srcFile = Join-Path $RepoRoot $f
        if (Test-Path $srcFile) { Copy-Item -Force $srcFile (Join-Path $StageDir $f) }
    }
    Copy-TreeRobocopy (Join-Path $RepoRoot "config") (Join-Path $StageDir "config")
    Copy-TreeRobocopy (Join-Path $RepoRoot "firmware") (Join-Path $StageDir "firmware")
    Copy-TreeRobocopy (Join-Path $RepoRoot "tools\esp_uart_bridge") (Join-Path $StageDir "tools\esp_uart_bridge")

    # Reuse cached managed_components (u8g2) if present so builds work offline and fast.
    $stageManaged = Join-Path $StageDir "managed_components"
    if (-not (Test-Path $stageManaged)) {
        foreach ($cand in @((Join-Path $RepoRoot "managed_components"), "C:\esp\work\StealthMesh\managed_components")) {
            if (Test-Path $cand) {
                Copy-TreeRobocopy $cand $stageManaged
                break
            }
        }
    }
}

function Enter-EspIdfEnv {
    if (-not (Test-Path $IdfEnv)) {
        throw "ESP-IDF env script not found: $IdfEnv (see docs/BUILD_RU.md)"
    }
    $idfPyScripts = (Get-ChildItem "C:\esp\.espressif\python_env\idf5.4_py*_env\Scripts" -Directory -ErrorAction SilentlyContinue | Select-Object -First 1).FullName
    if ($idfPyScripts) {
        $env:PATH = "$idfPyScripts;$env:PATH"
    }
    . $IdfEnv
    $global:LASTEXITCODE = 0
}

function Copy-FlashArtifacts {
    param([string]$BuildDir, [string]$TargetName, [string]$AppBinName)
    $outDir = Join-Path $DistRoot $TargetName
    New-Item -ItemType Directory -Force -Path (Join-Path $outDir "bootloader") | Out-Null
    New-Item -ItemType Directory -Force -Path (Join-Path $outDir "partition_table") | Out-Null
    Copy-Item -Force (Join-Path $BuildDir "bootloader\bootloader.bin") (Join-Path $outDir "bootloader\bootloader.bin")
    Copy-Item -Force (Join-Path $BuildDir "partition_table\partition-table.bin") (Join-Path $outDir "partition_table\partition-table.bin")
    Copy-Item -Force (Join-Path $BuildDir $AppBinName) (Join-Path $outDir $AppBinName)
    Copy-Item -Force (Join-Path $BuildDir "flash_args") (Join-Path $outDir "flash_args")
    $size = (Get-Item (Join-Path $outDir $AppBinName)).Length
    Write-Host "Exported $TargetName -> $outDir ($AppBinName = $size bytes)" -ForegroundColor Green
}

function Run-HostTests {
    Push-Location $RepoRoot
    try {
        Invoke-Checked "Phase 0 manifest & security tests" { python -B -m unittest discover -s tests -v }
        Invoke-Checked "Build config compile guards" { python -B tools\test_build_config.py }
        Invoke-Checked "C++ crypto, tamper, pod HAL, battery & EC11 UI tests" { python -B tools\test_protocol.py }
        Invoke-Checked "Two complete radios on this computer" { python -B tools\test_two_radios.py }
        Invoke-Checked "Secret leak scan" { python -B tools\check_secrets.py }
    } finally {
        Pop-Location
    }
}

function Build-Stm32Pod {
    if (-not (Test-Path $ArmToolchainBin)) {
        throw "ARM GCC toolchain not found at $ArmToolchainBin"
    }
    if (-not (Test-Path "$E22Kit/project.ioc")) {
        throw "EBYTE E22-400MBH-SC SDK not found at $E22Kit"
    }
    $ninjaDir = (Get-ChildItem "C:\esp\.espressif\tools\ninja" -Recurse -Filter "ninja.exe" -ErrorAction SilentlyContinue | Select-Object -First 1).DirectoryName
    $oldPath = $env:PATH
    $env:PATH = "$ArmToolchainBin;$ninjaDir;$env:PATH"
    try {
        $stmSrc = Join-Path $StageDir "firmware\stm32"
        $stmBld = Join-Path $StageDir "build\stm32"
        Invoke-Checked "Configure STM32F103 BLACK RADIO POD (E22-400MBH-SC)" {
            cmake -S $stmSrc -B $stmBld -G Ninja "-DE22_KIT=$E22Kit"
        }
        Invoke-Checked "Build STM32F103 BLACK RADIO POD" {
            cmake --build $stmBld
        }
        $outDir = Join-Path $DistRoot "stm32_pod"
        New-Item -ItemType Directory -Force -Path $outDir | Out-Null
        Copy-Item -Force (Join-Path $stmBld "e22_bridge.bin") (Join-Path $outDir "e22_bridge.bin")
        Copy-Item -Force (Join-Path $stmBld "e22_bridge.elf") (Join-Path $outDir "e22_bridge.elf")
        $size = (Get-Item (Join-Path $outDir "e22_bridge.bin")).Length
        Write-Host "Exported stm32_pod -> $outDir (e22_bridge.bin = $size bytes)" -ForegroundColor Green
    } finally {
        $env:PATH = $oldPath
    }
}

function Build-C6Node {
    param(
        [int]$NodeId,
        [string]$BuildProfile = $Profile,
        [string]$OutSubdir = ""
    )
    $tag = if ([string]::IsNullOrWhiteSpace($OutSubdir)) { "node$NodeId" } else { "${OutSubdir}_node$NodeId" }
    $bldRel = "build/$tag"
    $bldAbs = Join-Path $StageDir "build\$tag"
    New-Item -ItemType Directory -Force -Path $bldAbs | Out-Null
    $cfgSrc = Join-Path $StageDir "config\sdkconfig.c6_node$NodeId"
    Copy-Item -Force $cfgSrc (Join-Path $bldAbs "sdkconfig")
    # The copy keeps the old date, and then a change in sdkconfig.c6.defaults would not reach the build.
    (Get-Item (Join-Path $bldAbs "sdkconfig")).LastWriteTime = Get-Date
    if ($BuildProfile -eq "release") {
        # Release compile guard forbids TAMPER_LAB_MODE=y.
        (Get-Content (Join-Path $bldAbs "sdkconfig")) -replace 'CONFIG_STEALTHMESH_TAMPER_LAB_MODE=y', '# CONFIG_STEALTHMESH_TAMPER_LAB_MODE is not set' |
            Set-Content -Encoding ascii (Join-Path $bldAbs "sdkconfig")
        if ($EncryptStorage) {
            Get-Content (Join-Path $StageDir "config\sdkconfig.encrypted_storage") |
                Add-Content -Encoding ascii (Join-Path $bldAbs "sdkconfig")
        }
    }
    Push-Location $StageDir
    try {
        Invoke-Checked "Build ESP32-C6 RED CORE Node #$NodeId ($BuildProfile -> $tag)" {
            idf.py -B $bldRel -DIDF_TARGET=esp32c6 "-DSTEALTHMESH_PROFILE=$BuildProfile" build
        }
        $destRel = if ([string]::IsNullOrWhiteSpace($OutSubdir)) { "node$NodeId" } else { "$OutSubdir\node$NodeId" }
        Copy-FlashArtifacts $bldAbs $destRel "stealthmesh.bin"
    } finally {
        Pop-Location
    }
}

function Write-FirmwareManifest {
    $entries = @(
        @{ id = "demo_lab_node1"; target = "esp32c6"; profile = "dev"; tamper_lab_mode = $true; path = "demo_lab/node1/stealthmesh.bin"; flash = "powershell -ExecutionPolicy Bypass -File tools\build_and_flash_device.ps1 -Action flash-node1 -Variant demo_lab -Port COM3" },
        @{ id = "demo_lab_node2"; target = "esp32c6"; profile = "dev"; tamper_lab_mode = $true; path = "demo_lab/node2/stealthmesh.bin"; flash = "powershell -ExecutionPolicy Bypass -File tools\build_and_flash_device.ps1 -Action flash-node2 -Variant demo_lab -Port COM4" },
        @{ id = "release_node1"; target = "esp32c6"; profile = "release"; tamper_lab_mode = $false; path = "release/node1/stealthmesh.bin"; flash = "powershell -ExecutionPolicy Bypass -File tools\build_and_flash_device.ps1 -Action flash-node1 -Variant release -Port COM3" },
        @{ id = "release_node2"; target = "esp32c6"; profile = "release"; tamper_lab_mode = $false; path = "release/node2/stealthmesh.bin"; flash = "powershell -ExecutionPolicy Bypass -File tools\build_and_flash_device.ps1 -Action flash-node2 -Variant release -Port COM4" },
        @{ id = "stm32_pod"; target = "stm32f103c8"; profile = "release"; tamper_lab_mode = $false; path = "stm32_pod/e22_bridge.bin"; flash = "powershell -ExecutionPolicy Bypass -File tools\build_and_flash_device.ps1 -Action flash-stm32-via-c6 -Port COM3" },
        @{ id = "esp_uart_bridge"; target = "esp32c6"; profile = "utility"; tamper_lab_mode = $false; path = "esp_uart_bridge/esp_uart_bridge.bin"; flash = "Used automatically by flash-stm32-via-c6" }
    )
    $artifacts = @()
    foreach ($e in $entries) {
        $full = Join-Path $DistRoot ($e.path -replace '/', '\')
        if (Test-Path $full) {
            $item = Get-Item $full
            $hash = (Get-FileHash -Algorithm SHA256 -Path $full).Hash.ToLowerInvariant()
            $artifacts += [ordered]@{
                id = $e.id
                target = $e.target
                profile = $e.profile
                tamper_lab_mode = $e.tamper_lab_mode
                path = $e.path
                size_bytes = $item.Length
                sha256 = $hash
                flash_command = $e.flash
            }
        }
    }
    $manifest = [ordered]@{
        artifacts = $artifacts
    }
    $manifestPath = Join-Path $DistRoot "MANIFEST.json"
    $manifest | ConvertTo-Json -Depth 5 | Set-Content -Encoding utf8 $manifestPath
    Write-Host "Wrote firmware manifest -> $manifestPath ($($artifacts.Count) artifacts)" -ForegroundColor Green
}

function Build-C6BaselineAndC3Release {
    Push-Location $StageDir
    try {
        # An old configuration would hide changes in sdkconfig.c6.defaults.
        Remove-Item -Force -ErrorAction SilentlyContinue "build\c6_baseline\sdkconfig"
        Invoke-Checked "CI smoke check: ESP32-C6 fail-closed baseline" {
            idf.py -B build/c6_baseline -DIDF_TARGET=esp32c6 -DSTEALTHMESH_PROFILE=dev build
        }
    } finally {
        Pop-Location
    }
}

function Build-EspUartBridge {
    $bridgeSrc = Join-Path $StageDir "tools\esp_uart_bridge"
    $bridgeBld = Join-Path $StageDir "build\esp_uart_bridge"
    Push-Location $bridgeSrc
    try {
        Invoke-Checked "Build ESP32-C6 in-circuit STM32 UART1 bridge (IO18/IO19)" {
            idf.py -B $bridgeBld -DIDF_TARGET=esp32c6 build
        }
        Copy-FlashArtifacts $bridgeBld "esp_uart_bridge" "esp_uart_bridge.bin"
    } finally {
        Pop-Location
    }
}

function Flash-DistFolder {
    param([string]$TargetName)
    if ([string]::IsNullOrWhiteSpace($Port)) {
        throw "Specify -Port COMx (available ports: $([System.IO.Ports.SerialPort]::GetPortNames() -join ', '))"
    }
    $dir = Join-Path $DistRoot $TargetName
    if (-not (Test-Path (Join-Path $dir "flash_args"))) {
        throw "Prebuilt firmware missing in $dir. Run with -Action build-all first."
    }
    Enter-EspIdfEnv
    Push-Location $dir
    try {
        Invoke-Checked "Flash $TargetName to $Port" {
            python -m esptool --chip esp32c6 -p $Port -b 460800 --before default_reset --after hard_reset write_flash "@flash_args"
        }
    } finally {
        Pop-Location
    }
}

switch ($Action) {
    "test" {
        Run-HostTests
    }
    "build-stm32" {
        Sync-StageTree
        Build-Stm32Pod
    }
    "build-c6" {
        Sync-StageTree
        Enter-EspIdfEnv
        $sub = if ($Profile -eq "release") { "release" } else { "demo_lab" }
        Build-C6Node -NodeId 1 -BuildProfile $Profile -OutSubdir $sub
        Build-C6Node -NodeId 2 -BuildProfile $Profile -OutSubdir $sub
        Write-FirmwareManifest
    }
    "build-bridge" {
        Sync-StageTree
        Enter-EspIdfEnv
        Build-EspUartBridge
    }
    "build-all" {
        Run-HostTests
        Sync-StageTree
        Build-Stm32Pod
        Enter-EspIdfEnv
        Build-C6Node -NodeId 1 -BuildProfile "dev" -OutSubdir "demo_lab"
        Build-C6Node -NodeId 2 -BuildProfile "dev" -OutSubdir "demo_lab"
        Build-C6Node -NodeId 1 -BuildProfile "release" -OutSubdir "release"
        Build-C6Node -NodeId 2 -BuildProfile "release" -OutSubdir "release"
        # Keep top-level dist\firmware\node1 & node2 synced to demo_lab for backward compatibility.
        Copy-TreeRobocopy (Join-Path $DistRoot "demo_lab\node1") (Join-Path $DistRoot "node1")
        Copy-TreeRobocopy (Join-Path $DistRoot "demo_lab\node2") (Join-Path $DistRoot "node2")
        Build-EspUartBridge
        Build-C6BaselineAndC3Release
        Invoke-Checked "Dictionary for the microSD card" { python -B (Join-Path $RepoRoot "tools\make_word_book.py") }
        Write-FirmwareManifest
        Write-Host "`nALL FIRMWARE BINARIES BUILT AND EXPORTED TO: $DistRoot" -ForegroundColor Green
    }
    "flash-node1" {
        Flash-DistFolder "$Variant\node1"
        Write-Host "`nNode #1 ($Variant) flashed! Open monitor: python -m serial.tools.miniterm $Port 115200" -ForegroundColor Green
    }
    "flash-node2" {
        Flash-DistFolder "$Variant\node2"
        Write-Host "`nNode #2 ($Variant) flashed! Open monitor: python -m serial.tools.miniterm $Port 115200" -ForegroundColor Green
    }
    "flash-stm32-via-c6" {
        $stmBin = Join-Path $DistRoot "stm32_pod\e22_bridge.bin"
        if (-not (Test-Path $stmBin)) {
            throw "STM32 binary missing: $stmBin. Run with -Action build-all first."
        }
        Flash-DistFolder "esp_uart_bridge"
        Write-Host "`n[STEP 2] Flip MTS-202 ON, hold STM32 BOOT0=3.3V while powering E22-400MBH-SC, then press Enter..." -ForegroundColor Yellow
        Read-Host | Out-Null
        Push-Location $RepoRoot
        try {
            Invoke-Checked "Flash STM32F103 via ESP32-C6 UART1 bridge on $Port" {
                python tools\stm32_uart_flash.py $Port --backup "dist\firmware\stm32_pod\stock_backup_$(Get-Date -Format yyyyMMdd_HHmmss).bin" --write $stmBin
            }
        } finally {
            Pop-Location
        }
        Write-Host "`nSTM32 flashed! Remove BOOT0 jumper, power-cycle E22, then flash Node 1 or Node 2 back into ESP32-C6." -ForegroundColor Green
    }
}
