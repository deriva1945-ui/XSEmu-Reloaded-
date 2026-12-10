param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$BuildDirectory = 'build',
    # XSEmu Reloaded: the repository whose releases this build updates from (the workflow passes its own,
    # github.repository); empty: launcher/cmake/Repositorios.cmake
    [string]$UpdateRepository = ''
)

$ErrorActionPreference = 'Stop'
cmake -S launcher -B $BuildDirectory -G Ninja -DCMAKE_BUILD_TYPE=Release "-DXSEMU_LAUNCHER_VERSION:STRING=$Version" -DXSEMU_LAUNCHER_RELEASED=ON -DXSEMU_DEV_TOOLS=OFF -DXSEMU_DEV_BUSY_MARKER=OFF "-DXSEMU_UPDATE_REPOSITORY:STRING=$UpdateRepository"
if ($LASTEXITCODE -ne 0) { throw "Launcher configure failed for version $Version" }
$cache = Get-Content (Join-Path $BuildDirectory 'CMakeCache.txt')
if ($cache -notcontains "XSEMU_LAUNCHER_VERSION:STRING=$Version") { throw "Launcher version did not round-trip: $Version" }
if ($cache -notcontains 'XSEMU_DEV_BUSY_MARKER:BOOL=OFF') { throw 'Release launcher enables the internal busy marker' }
if ($cache -notcontains 'XSEMU_LAUNCHER_RELEASED:BOOL=ON') { throw 'Release launcher is not marked as a release, so it would never offer its own updates' }
