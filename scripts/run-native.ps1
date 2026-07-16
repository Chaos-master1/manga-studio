param(
    [ValidateSet("configure", "build", "launch")]
    [string]$Action = "configure",
    [string]$Preset = "default",
    [string]$DriveLetter = "M"
)

$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot ".."))
$drive = "{0}:" -f $DriveLetter.TrimEnd(":").ToUpperInvariant()
$driveRoot = "$drive\\"

function Ensure-BuildDrive {
    param(
        [Parameter(Mandatory = $true)]
        [string]$Drive,
        [Parameter(Mandatory = $true)]
        [string]$TargetPath
    )

    $substOutput = @(cmd.exe /c subst)
    $mappedLine = $substOutput | Where-Object { $_ -match ("^{0}\\: => " -f [regex]::Escape($Drive)) } | Select-Object -First 1

    if ($mappedLine) {
        $mappedTarget = ($mappedLine -split '=>', 2)[1].Trim()
        if ($mappedTarget -ieq $TargetPath) {
            return
        }

        throw "$Drive is already mapped to $mappedTarget. Run 'subst $Drive /D' first."
    }

    cmd.exe /c "subst $Drive `"$TargetPath`""
    if ($LASTEXITCODE -ne 0) {
        throw "Failed to map $Drive to $TargetPath"
    }
}

Ensure-BuildDrive -Drive $drive -TargetPath $repoRoot

$vsDevCmd = "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat"
$cmakeExe = "C:\Program Files\CMake\bin\cmake.exe"
$buildRoot = Join-Path $driveRoot "out\\build\\$Preset"
$exePath = Join-Path $buildRoot "mangastudio_native.exe"
$qtInstallRoot = Join-Path $buildRoot "vcpkg_installed\\x64-windows"
$isDebug = ($Preset -ne "release")
$qtSubdir = if ($isDebug) { "debug" } else { "" }
$qtBin = if ($isDebug) { Join-Path $qtInstallRoot "debug\\bin" } else { Join-Path $qtInstallRoot "bin" }
$qtPluginRoot = if ($isDebug) { Join-Path $qtInstallRoot "debug\\Qt6\\plugins" } else { Join-Path $qtInstallRoot "Qt6\\plugins" }
$qtPlatformPluginPath = Join-Path $qtPluginRoot "platforms"

Push-Location $driveRoot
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
        "launch" {
            if (-not (Test-Path $exePath)) {
                throw "Executable not found at $exePath. Run configure and build first."
            }

            foreach ($requiredPath in @($qtBin, $qtPluginRoot, $qtPlatformPluginPath)) {
                if (-not (Test-Path $requiredPath)) {
                    throw "Required Qt runtime path not found: $requiredPath"
                }
            }

            $startInfo = New-Object System.Diagnostics.ProcessStartInfo
            $startInfo.FileName = $exePath
            $startInfo.WorkingDirectory = Split-Path $exePath
            $startInfo.UseShellExecute = $false
            $startInfo.EnvironmentVariables["PATH"] = "$qtBin;$($env:PATH)"
            $startInfo.EnvironmentVariables["QT_PLUGIN_PATH"] = $qtPluginRoot
            $startInfo.EnvironmentVariables["QT_QPA_PLATFORM_PLUGIN_PATH"] = $qtPlatformPluginPath

            [System.Diagnostics.Process]::Start($startInfo) | Out-Null
            exit 0
        }
    }
}
finally {
    Pop-Location
}
