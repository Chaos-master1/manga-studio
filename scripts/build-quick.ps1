param(
    [ValidateSet("build", "selftest", "launch", "demo", "audit", "clean")]
    [string]$Action = "build",
    [string]$VrmPath = "",
    [string]$OutDir = ""
)

$ErrorActionPreference = "Stop"
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot ".."))
$buildDir = Join-Path $repoRoot "out\build\quick"
$exePath = Join-Path $buildDir "mangastudio_native.exe"
$vcpkgRoot = Join-Path $repoRoot "out\build\default\vcpkg_installed\x64-windows"
$qtBin = Join-Path $vcpkgRoot "bin"
$qtPlugins = Join-Path $vcpkgRoot "Qt6\plugins"
$qtPlatformPlugins = Join-Path $qtPlugins "platforms"

function Find-VsInstallPath {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $p = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
        if ($p -and (Test-Path $p)) {
            return $p.Trim()
        }
    }
    foreach ($candidate in @(
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools",
        "C:\Program Files\Microsoft Visual Studio\2022\Community",
        "C:\Program Files\Microsoft Visual Studio\2022\Professional",
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise"
    )) {
        if (Test-Path (Join-Path $candidate "Common7\Tools\VsDevCmd.bat")) {
            return $candidate
        }
    }
    throw "Visual Studio 2022 C++ toolchain not found via vswhere.exe or standard paths."
}

function Find-Tool([string]$vsRoot, [string]$name, [string[]]$extraCandidates) {
    $vsToolsDir = Join-Path $vsRoot "Common7\IDE\CommonExtensions\Microsoft\CMake"
    $vsHit = Get-ChildItem -Path $vsToolsDir -Filter $name -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($vsHit) { return $vsHit.FullName }
    foreach ($c in $extraCandidates) {
        if ($c -and (Test-Path $c)) { return $c }
    }
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw "Required build tool '$name' not found."
}

function Set-QtRuntimeEnv {
    if (-not (Test-Path $vcpkgRoot)) {
        throw "Prebuilt Qt6 directory not found at $vcpkgRoot"
    }
    $env:PATH = "$qtBin;$env:PATH"
    $env:QT_PLUGIN_PATH = $qtPlugins
    $env:QT_QPA_PLATFORM_PLUGIN_PATH = $qtPlatformPlugins
}

if ($Action -eq "clean") {
    if (Test-Path $buildDir) {
        Remove-Item -Path $buildDir -Recurse -Force
        Write-Host "Removed $buildDir"
    }
    exit 0
}

if ($Action -eq "build") {
    $vsRoot = Find-VsInstallPath
    $vsDevCmd = Join-Path $vsRoot "Common7\Tools\VsDevCmd.bat"
    $cmakeSearch = @(
        (Get-ChildItem -Path (Join-Path $repoRoot ".tools\vcpkg\downloads\tools") -Filter "cmake.exe" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1).FullName
    )
    $cmakeExe = Find-Tool $vsRoot "cmake.exe" $cmakeSearch
    $ninjaExe = Find-Tool $vsRoot "ninja.exe" @()

    $cacheFile = Join-Path $buildDir "CMakeCache.txt"
    $needsCleanConfigure = $false
    if (-not (Test-Path $cacheFile)) {
        $needsCleanConfigure = $true
    } else {
        $cacheText = Get-Content $cacheFile -Raw
        $normRepo = $repoRoot.Replace('\', '/')
        if (($cacheText -notmatch [regex]::Escape($normRepo)) -or ($cacheText -match "Expert Gaming") -or ($cacheText -match "C:/Program Files/Microsoft Visual Studio/2022/Community")) {
            $needsCleanConfigure = $true
        }
    }

    if ($needsCleanConfigure -and (Test-Path $buildDir)) {
        Write-Host "Clearing stale CMakeCache in $buildDir..."
        Remove-Item -Path $buildDir -Recurse -Force
    }

    if (-not (Test-Path $cacheFile)) {
        $vcpkgPrefix = $vcpkgRoot.Replace('\', '/')
        $ninjaFwd = $ninjaExe.Replace('\', '/')
        $cmdLine = ('"{0}" -arch=x64 >nul && "{1}" -S "{2}" -B "{3}" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="{4}" -DCMAKE_MAKE_PROGRAM="{5}"' -f $vsDevCmd, $cmakeExe, $repoRoot, $buildDir, $vcpkgPrefix, $ninjaFwd)
        Write-Host "Configuring quick Release preset..."
        & cmd.exe /c $cmdLine
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }

    $buildCmd = ('"{0}" -arch=x64 >nul && "{1}" --build "{2}" --config Release --target mangastudio_native' -f $vsDevCmd, $cmakeExe, $buildDir)
    Write-Host "Building Crow Studio (mangastudio_native)..."
    & cmd.exe /c $buildCmd
    exit $LASTEXITCODE
}

if (-not (Test-Path $exePath)) {
    throw "Executable not found at $exePath. Run -Action build first."
}

Set-QtRuntimeEnv

if ($Action -eq "selftest") {
    & $exePath --selftest
    $codeHeadless = $LASTEXITCODE
    $codeGui = 0
    if ($codeHeadless -eq 0) {
        & $exePath --selftest-gui
        $codeGui = $LASTEXITCODE
    }
    $code = if ($codeHeadless -ne 0) { $codeHeadless } else { $codeGui }
    $logDir = Join-Path $env:APPDATA "MangaStudio\MangaStudio\logs"
    if (Test-Path $logDir) {
        $latestLog = Get-ChildItem $logDir -Filter "studio-*.log" | Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if ($latestLog) {
            if ($code -ne 0) {
                Write-Host "=== Tail of $($latestLog.FullName) ==="
                Get-Content $latestLog.FullName -Tail 35
            } else {
                Get-Content $latestLog.FullName -Tail 12
            }
        }
    }
    exit $code
}

if ($Action -eq "demo") {
    if (-not $VrmPath -or -not $OutDir) {
        throw "-VrmPath and -OutDir are required for -Action demo."
    }
    & $exePath --render-vrm-demo $VrmPath $OutDir
    exit $LASTEXITCODE
}

if ($Action -eq "audit") {
    if (-not $VrmPath -or -not $OutDir) {
        throw "-VrmPath (dir) and -OutDir (output png path) are required for -Action audit."
    }
    & $exePath --audit-vrm-dir $VrmPath $OutDir
    exit $LASTEXITCODE
}

if ($Action -eq "launch") {
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $exePath
    $psi.WorkingDirectory = $buildDir
    $psi.UseShellExecute = $false
    [System.Diagnostics.Process]::Start($psi) | Out-Null
    Write-Host "Launched Crow Studio from $exePath"
    exit 0
}
