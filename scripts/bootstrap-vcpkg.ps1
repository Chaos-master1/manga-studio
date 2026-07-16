param(
    [string]$InstallRoot = (Join-Path $PSScriptRoot "..\\.tools\\vcpkg")
)

function Apply-QtbasePortHotfix {
    param(
        [Parameter(Mandatory = $true)]
        [string]$VcpkgRoot
    )

    $portFile = Join-Path $VcpkgRoot "ports\\qtbase\\portfile.cmake"
    if (-not (Test-Path $portFile)) {
        Write-Warning "Qt portfile not found at $portFile"
        return
    }

    $content = Get-Content $portFile -Raw
    $updated = $content

    if ($updated -notmatch "QTBASE_PKGCONFIG_OPTIONS") {
        $updated = $updated.Replace(
@'
set(ENV{PKG_CONFIG} "${PKGCONFIG}")
'@,
@'
unset(ENV{PKG_CONFIG})
set(QTBASE_PKGCONFIG_OPTIONS
        "-DPKG_CONFIG_EXECUTABLE:FILEPATH=${PKGCONFIG}"
        "-DPKG_CONFIG_ARGN:STRING="
)
'@
        )
    }

    $updated = $updated.Replace(
        "list(APPEND FEATURE_CORE_OPTIONS -DFEATURE_pkg_config:BOOL=ON)",
        "list(APPEND FEATURE_CORE_OPTIONS -DFEATURE_pkg_config:BOOL=OFF)"
    )

    if ($updated -notmatch [regex]::Escape('${QTBASE_PKGCONFIG_OPTIONS}')) {
        $updated = $updated.Replace(
@'
qt_install_submodule(PATCHES    ${${PORT}_PATCHES}
                     TOOL_NAMES ${TOOL_NAMES}
                     CONFIGURE_OPTIONS
                        ${FEATURE_OPTIONS}
'@,
@'
qt_install_submodule(PATCHES    ${${PORT}_PATCHES}
                     TOOL_NAMES ${TOOL_NAMES}
                     CONFIGURE_OPTIONS
                        ${QTBASE_PKGCONFIG_OPTIONS}
                        ${FEATURE_OPTIONS}
'@
        )
    }

    if ($updated -ne $content) {
        Set-Content -Path $portFile -Value $updated -NoNewline
        Write-Host "Applied local qtbase hotfix at $portFile"
    } else {
        Write-Host "qtbase hotfix already present at $portFile"
    }
}

$resolvedRoot = [System.IO.Path]::GetFullPath($InstallRoot)

if (-not (Test-Path $resolvedRoot)) {
    Write-Host "Cloning vcpkg into $resolvedRoot"
    git clone https://github.com/microsoft/vcpkg.git $resolvedRoot
} else {
    Write-Host "Using existing vcpkg at $resolvedRoot"
}

& (Join-Path $resolvedRoot "bootstrap-vcpkg.bat")
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

Apply-QtbasePortHotfix -VcpkgRoot $resolvedRoot
