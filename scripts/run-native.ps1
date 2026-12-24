param(
    [ValidateSet("configure", "build", "launch", "selftest")]
    [string]$Action = "configure",
    [ValidateSet("default", "release", "quick")]
    [string]$Preset = "quick"
)

$ErrorActionPreference = "Stop"
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot ".."))

if ($Preset -eq "quick") {
    $quickScript = Join-Path $PSScriptRoot "build-quick.ps1"
    if ($Action -eq "configure" -or $Action -eq "build") {
        & $quickScript -Action build
        exit $LASTEXITCODE
    }
    & $quickScript -Action $Action
    exit $LASTEXITCODE
}

function Find-VsDevCmd {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $p = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
        if ($p) {
            $bat = Join-Path $p.Trim() "Common7\Tools\VsDevCmd.bat"
            if (Test-Path $bat) { return $bat }
        }
    }
    foreach ($candidate in @(
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat",
        "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat"
    )) {
        if (Test-Path $candidate) { return $candidate }
    }
    throw "VsDevCmd.bat not found."
}

$vsDevCmd = Find-VsDevCmd
$vsRoot = Split-Path (Split-Path (Split-Path $vsDevCmd))
$cmakeHit = Get-ChildItem -Path (Join-Path $vsRoot "Common7\IDE\CommonExtensions\Microsoft\CMake") -Filter "cmake.exe" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
$cmakeExe = if ($cmakeHit) { $cmakeHit.FullName } else { "cmake.exe" }

$buildRoot = Join-Path $repoRoot "out\build\$Preset"
$exePath = Join-Path $buildRoot "mangastudio_native.exe"
$qtInstallRoot = Join-Path $buildRoot "vcpkg_installed\x64-windows"
if (-not (Test-Path $qtInstallRoot)) {
    $qtInstallRoot = Join-Path $repoRoot "out\build\default\vcpkg_installed\x64-windows"
}
$isDebug = ($Preset -eq "default")
$qtBin = if ($isDebug) { Join-Path $qtInstallRoot "debug\bin" } else { Join-Path $qtInstallRoot "bin" }
$qtPluginRoot = if ($isDebug) { Join-Path $qtInstallRoot "debug\Qt6\plugins" } else { Join-Path $qtInstallRoot "Qt6\plugins" }

Push-Location $repoRoot
try {
    switch ($Action) {
        "configure" {
            & cmd.exe /c ('"{0}" -arch=x64 && "{1}" --preset {2}' -f $vsDevCmd, $cmakeExe, $Preset)
            exit $LASTEXITCODE
        }
        "build" {
            & cmd.exe /c ('"{0}" -arch=x64 && "{1}" --build --preset {2}' -f $vsDevCmd, $cmakeExe, $Preset)
            exit $LASTEXITCODE
        }
        "selftest" {
            $env:PATH = "$qtBin;$($env:PATH)"
            $env:QT_PLUGIN_PATH = $qtPluginRoot
            $env:QT_QPA_PLATFORM_PLUGIN_PATH = (Join-Path $qtPluginRoot "platforms")
            & $exePath --selftest
            exit $LASTEXITCODE
        }
        "launch" {
            $psi = New-Object System.Diagnostics.ProcessStartInfo
            $psi.FileName = $exePath
            $psi.WorkingDirectory = $buildRoot
            $psi.UseShellExecute = $false
            $psi.EnvironmentVariables["PATH"] = "$qtBin;$($env:PATH)"
            $psi.EnvironmentVariables["QT_PLUGIN_PATH"] = $qtPluginRoot
            $psi.EnvironmentVariables["QT_QPA_PLATFORM_PLUGIN_PATH"] = (Join-Path $qtPluginRoot "platforms")
            [System.Diagnostics.Process]::Start($psi) | Out-Null
            exit 0
        }
    }
}
finally {
    Pop-Location
}
