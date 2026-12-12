[CmdletBinding()]
param(
    [Parameter(Mandatory, Position = 0)]
    [ValidateSet('1.6', '2.8', '4.0', 'all')]
    [string] $Version
)

$ErrorActionPreference = 'Stop'

$projects = [ordered]@{
    '1.6' = @{ Solution = 'redirect16.sln'; Config = 'config.json' }
    '2.8' = @{ Solution = 'redirect28.sln'; Config = 'source\config.sample.json' }
    '4.0' = @{ Solution = 'redirect40.sln'; Config = 'source\config.json' }
}

$msbuild = (Get-Command MSBuild.exe -CommandType Application -ErrorAction SilentlyContinue).Source
$programFilesX86 = [Environment]::GetFolderPath('ProgramFilesX86')
if (-not $msbuild -and $programFilesX86) {
    $vswhere = Join-Path $programFilesX86 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
        $components = @('Microsoft.Component.MSBuild', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64')
        $msbuild = & $vswhere -latest -products '*' -requires @components -find 'MSBuild\Current\Bin\amd64\MSBuild.exe'
    }
}
if (-not $msbuild) {
    throw 'MSBuild was not found. Install Visual Studio or Build Tools with MSVC v145 and the Windows SDK.'
}

$selectedVersions = if ($Version -eq 'all') { $projects.Keys } else { $Version }
foreach ($selectedVersion in $selectedVersions) {
    $project = $projects[$selectedVersion]
    $versionRoot = Join-Path $PSScriptRoot "versions\$selectedVersion"
    $solution = Join-Path $versionRoot "source\$($project.Solution)"
    $config = Join-Path $versionRoot $project.Config
    if (-not (Test-Path -LiteralPath $config -PathType Leaf)) {
        throw "Missing configuration template: $config"
    }

    Write-Host "Building $selectedVersion (Release|x64)"
    & $msbuild $solution '/m' '/nologo' '/v:minimal' '/p:Configuration=Release' '/p:Platform=x64'
    if ($LASTEXITCODE -ne 0) {
        throw "MSBuild failed for $selectedVersion (exit code $LASTEXITCODE)."
    }

    $dll = Join-Path $versionRoot 'source\bin\Release-x64\version.dll'
    if (-not (Test-Path -LiteralPath $dll -PathType Leaf)) {
        throw "Missing build output: $dll"
    }
    $output = Join-Path $PSScriptRoot "dist\$selectedVersion"
    New-Item -Path $output -ItemType Directory -Force | Out-Null
    Copy-Item -LiteralPath $dll -Destination (Join-Path $output 'version.dll') -Force
    Copy-Item -LiteralPath $config -Destination (Join-Path $output 'config.json') -Force
    Write-Host "Output: $output"
}
