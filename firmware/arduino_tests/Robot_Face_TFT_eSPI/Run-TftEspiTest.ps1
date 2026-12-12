# Run-TftEspiTest.ps1 - TFT_eSPI face test for the robot's 3.5" ILI9488 screen, from PowerShell.
#
# What it does, in order:
#   1. finds the arduino-cli that ships inside Arduino IDE 2 (nothing new is installed);
#   2. backs up TFT_eSPI's User_Setup.h once, then replaces it with the robot's settings
#      (User_Setup_BMO.h: ILI9488, pins 47/2/1/11/12, USE_HSPI_PORT, 1 MHz);
#   3. downloads the test sketch into <sketchbook>\Robot_Face_TFT_eSPI;
#   4. builds and uploads it with the same board settings as the Arduino IDE
#      (ESP32S3 Dev Module, OPI PSRAM, 16MB, Erase All Flash = Disabled, so the robot's
#      Wi-Fi/token settings stay);
#   5. opens the serial monitor at 115200 (Ctrl+C to stop).
#
# Before running: close the Arduino IDE (it keeps COM7 busy), plug in the USB, then the battery.
# Usage:  & .\Run-TftEspiTest.ps1            (or add -Port COM5 for another port)

param(
  [string]$Port = 'COM7',
  [string]$Ref = 'b6d391fa55f8e2c3055dfce0ad41992b75c7edf2'  # repo commit holding the sketch + settings
)

$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
$base = "https://raw.githubusercontent.com/gdarkstop-tech/ecu-repot-/$Ref/firmware/arduino_tests/Robot_Face_TFT_eSPI"

function Say([string]$text) { Write-Host ""; Write-Host "== $text" -ForegroundColor Cyan }

# ---- 1. arduino-cli from Arduino IDE 2 ----
Say 'Finding arduino-cli (it comes with Arduino IDE 2)'
$cli = $null
$roots = @("$env:LOCALAPPDATA\Programs\Arduino IDE", "$env:ProgramFiles\Arduino IDE", "${env:ProgramFiles(x86)}\Arduino IDE")
foreach ($root in $roots) {
  if ($root -and (Test-Path $root)) {
    $found = Get-ChildItem -Path $root -Recurse -Filter 'arduino-cli.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($found) { $cli = $found.FullName; break }
  }
}
if (-not $cli) {
  $cmd = Get-Command arduino-cli -ErrorAction SilentlyContinue
  if ($cmd) { $cli = $cmd.Source }
}
if (-not $cli) { throw 'arduino-cli.exe not found. Is Arduino IDE 2 installed on this PC?' }
Write-Host "  $cli"

# Use the IDE's own settings file, so the CLI sees the same boards, libraries and sketchbook.
$cfgArgs = @()
$userDir = $null
$cfg = Join-Path $env:USERPROFILE '.arduinoIDE\arduino-cli.yaml'
if (Test-Path $cfg) {
  $cfgArgs = @('--config-file', $cfg)
  $line = Select-String -Path $cfg -Pattern '^\s*user:\s*(.+?)\s*$' | Select-Object -First 1
  if ($line) { $userDir = $line.Matches[0].Groups[1].Value.Trim('"', "'") }
}
if (-not $userDir) { $userDir = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Arduino' }
Write-Host "  sketchbook: $userDir"

# ---- 2. TFT_eSPI settings ----
Say 'Setting up TFT_eSPI for the robot (User_Setup.h)'
$lib = Join-Path $userDir 'libraries\TFT_eSPI'
$setup = Join-Path $lib 'User_Setup.h'
if (-not (Test-Path $setup)) {
  throw "TFT_eSPI not found in $lib. Install 'TFT_eSPI' by Bodmer from the Library Manager first."
}
$backup = Join-Path $lib 'User_Setup_original_backup.txt'
if (-not (Test-Path $backup)) {
  Copy-Item $setup $backup
  Write-Host "  original saved as $backup"
} else {
  Write-Host "  backup already exists: $backup"
}
Invoke-WebRequest -Uri "$base/User_Setup_BMO.h" -OutFile $setup -UseBasicParsing
Write-Host "  robot settings written to $setup"

$select = Get-Content (Join-Path $lib 'User_Setup_Select.h')
$others = $select | Where-Object { $_ -match '^\s*#include\s*<User_Setups/' }
if ($others) {
  Write-Warning "User_Setup_Select.h also loads another setup: $others  -> put // in front of that line, or the robot settings are ignored."
}
if (-not ($select | Where-Object { $_ -match '^\s*#include\s*<User_Setup\.h>' })) {
  Write-Warning 'User_Setup_Select.h does not load <User_Setup.h> -> the robot settings would be ignored.'
}

# ---- 3. sketch ----
Say 'Downloading the test sketch'
$sketch = Join-Path $userDir 'Robot_Face_TFT_eSPI'
New-Item -ItemType Directory -Force -Path $sketch | Out-Null
Invoke-WebRequest -Uri "$base/Robot_Face_TFT_eSPI.ino" -OutFile (Join-Path $sketch 'Robot_Face_TFT_eSPI.ino') -UseBasicParsing
Write-Host "  $sketch\Robot_Face_TFT_eSPI.ino"

# ---- 4. build + upload (same settings as the Arduino IDE screenshot) ----
Say "Building and uploading to $Port (takes 1-3 minutes)"
$fqbn = 'esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=default,UploadMode=default,CPUFreq=240,' +
        'FlashMode=qio,FlashSize=16M,PartitionScheme=default,PSRAM=opi,EraseFlash=none,' +
        'UploadSpeed=115200,DebugLevel=none,LoopCore=1,EventsCore=1'
& $cli @cfgArgs compile --fqbn $fqbn --upload --port $Port $sketch
if ($LASTEXITCODE -ne 0) { throw "Build or upload failed (exit code $LASTEXITCODE). Copy the text above to Claude." }

# ---- 5. serial monitor ----
Say 'Upload done. Now press the RST/EN button on the ESP32 and watch the screen.'
Write-Host '   Steps: 1 black, 2 squares + TOP, 3 red band, 4 simple face, 5 smooth face. Ctrl+C stops the monitor.'
& $cli @cfgArgs monitor --port $Port --config baudrate=115200
