#!/usr/bin/env pwsh
# Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
# Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial
<#
.SYNOPSIS
    Downloads pinned native dependencies for DirectStudio into ./third_party
    (excluded from Git to keep the source repository clean and lightweight):
      - nlohmann/json v3.12.0 (MIT)
      - FFmpeg 9.1 win64-lgpl-shared runtime (GNU LGPL v3.0, zero GPL/nonfree codecs)
#>
param(
    [string]$JsonVersion = "v3.12.0",
    [switch]$Force
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$ThirdParty = Join-Path $Root "third_party"
New-Item -ItemType Directory -Force -Path $ThirdParty | Out-Null

# 1. nlohmann/json single header (MIT)
$JsonDir = Join-Path $ThirdParty "nlohmann"
$JsonHeader = Join-Path $JsonDir "json.hpp"
if ($Force -or !(Test-Path $JsonHeader)) {
    Write-Host "[deps] Downloading nlohmann/json $JsonVersion..." -ForegroundColor Cyan
    New-Item -ItemType Directory -Force -Path $JsonDir | Out-Null
    $jurl = "https://github.com/nlohmann/json/releases/download/$JsonVersion/json.hpp"
    & curl.exe -fL --retry 3 --connect-timeout 20 -A "DirectStudio" -o $JsonHeader $jurl
    if ($LASTEXITCODE -ne 0) { throw "curl failed downloading nlohmann/json (exit $LASTEXITCODE)" }
    Write-Host "[deps] Saved $JsonHeader" -ForegroundColor Green
} else {
    Write-Host "[deps] nlohmann/json already present at $JsonHeader" -ForegroundColor DarkGray
}

# 2. FFmpeg 9.1 LGPL Shared Runtime (Windows x64, GNU LGPL v3.0)
$FfmpegDir = Join-Path $ThirdParty "ffmpeg"
$FfmpegCheck = Join-Path $FfmpegDir "bin\ffmpeg.exe"
if ($Force -or !(Test-Path $FfmpegCheck)) {
    Write-Host "[deps] Downloading FFmpeg 9.1 win64-lgpl-shared..." -ForegroundColor Cyan
    $ffZip = Join-Path $ThirdParty "ffmpeg-lgpl-shared.zip"
    $ffTmp = Join-Path $ThirdParty "_ffmpeg_extract"
    $ffUrl = "https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/latest/ffmpeg-n9.1-latest-win64-lgpl-shared-9.1.zip"
    & curl.exe -fL --retry 3 --connect-timeout 25 -A "DirectStudio" -o $ffZip $ffUrl
    if ($LASTEXITCODE -ne 0) { throw "curl failed downloading FFmpeg LGPL runtime (exit $LASTEXITCODE)" }
    if (Test-Path $ffTmp) { Remove-Item -Recurse -Force $ffTmp }
    if (Test-Path $FfmpegDir) { Remove-Item -Recurse -Force $FfmpegDir }
    Expand-Archive -Path $ffZip -DestinationPath $ffTmp -Force
    $inner = Get-ChildItem -Directory $ffTmp | Select-Object -First 1
    Move-Item -Path $inner.FullName -Destination $FfmpegDir
    Remove-Item -Recurse -Force $ffTmp
    Remove-Item -Force $ffZip
    Write-Host "[deps] Extracted FFmpeg 9.1 LGPL runtime to $FfmpegDir" -ForegroundColor Green
} else {
    Write-Host "[deps] FFmpeg 9.1 LGPL runtime already present at $FfmpegDir" -ForegroundColor DarkGray
}

Write-Host "[deps] DirectStudio native dependencies ready." -ForegroundColor Green
