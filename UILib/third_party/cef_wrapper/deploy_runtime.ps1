<#
.SYNOPSIS
    把 CEF 运行时文件部署到宿主程序目录。

.DESCRIPTION
    CEF 109 要求 libcef.dll、chrome_elf.dll、d3dcompiler_47.dll、snapshot_blob.bin、
    v8_context_snapshot.bin、icudtl.dat、*.pak 以及 locales 目录与宿主程序位于同一目录
    （CefSettings.resources_dir_path / locales_dir_path 为空时的默认行为）。

    运行时来源：
      <cef_wrapper>\bin\<debug|release>\<Win32|x64>   DLL、bin、pak
      <cef_wrapper>\Resources                        resources.pak、icudtl.dat、locales

.PARAMETER TargetDir
    目标目录，通常是程序输出目录，例如 <repo>\Run\Release_x64。

.PARAMETER Configuration
    Debug 或 Release，对应 bin\debug 与 bin\release。

.PARAMETER Platform
    Win32 或 x64。

.EXAMPLE
    powershell -File deploy_runtime.ps1 -TargetDir ..\..\..\Run\Release_x64 -Configuration Release -Platform x64
#>
param(
    [Parameter(Mandatory = $true)][string]$TargetDir,
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [ValidateSet('Win32', 'x64')][string]$Platform = 'x64'
)

$ErrorActionPreference = 'Stop'

$wrapperRoot = $PSScriptRoot
$configDir = if ($Configuration -eq 'Debug') { 'debug' } else { 'release' }
$binDir = Join-Path $wrapperRoot "bin\$configDir\$Platform"
$resourcesDir = Join-Path $wrapperRoot 'Resources'

foreach ($dir in @($binDir, $resourcesDir)) {
    if (-not (Test-Path -LiteralPath $dir)) {
        throw "缺少内核目录：$dir"
    }
}

New-Item -ItemType Directory -Force -Path $TargetDir | Out-Null

$runtimeExtensions = @('.dll', '.bin', '.dat', '.pak', '.json')
$runtimeFiles = Get-ChildItem -LiteralPath $binDir -File |
    Where-Object { $runtimeExtensions -contains $_.Extension.ToLowerInvariant() }
if ($runtimeFiles.Count -eq 0) {
    throw "内核目录中没有可部署的运行时文件：$binDir"
}
$runtimeFiles | Copy-Item -Destination $TargetDir -Force

Get-ChildItem -LiteralPath $resourcesDir -File | Copy-Item -Destination $TargetDir -Force

$localesSource = Join-Path $resourcesDir 'locales'
if (Test-Path -LiteralPath $localesSource) {
    $localesTarget = Join-Path $TargetDir 'locales'
    New-Item -ItemType Directory -Force -Path $localesTarget | Out-Null
    Get-ChildItem -LiteralPath $localesSource -File | Copy-Item -Destination $localesTarget -Force
}

Write-Host ("CEF {0} 运行时已部署到 {1}" -f (Get-Content (Join-Path $wrapperRoot 'include\cef_version.h') | Select-String 'CEF_VERSION "' | ForEach-Object { $_.Line.Split('"')[1] }), (Resolve-Path $TargetDir))
