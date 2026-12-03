# Builds this CCS project from the command line with CCS's headless builder,
# using the same .cproject settings as the IDE, and optionally flashes the
# LaunchPad through the XDS110 with DSLite.
#
#   powershell.exe -ExecutionPolicy RemoteSigned -File .\Build-Firmware.ps1 [-Flash]
param(
    [switch]$Flash,
    [string]$CcsRoot = 'C:/ti/ccs2101/ccs',
    [string]$Workspace = (Join-Path $env:TEMP 'smart-pc-fan-controller/ccs-workspace')
)

$ErrorActionPreference = 'Stop'
$project = 'Smart-PC-Fan-Controller'
$cli = Join-Path $CcsRoot 'eclipse/ccs-server-cli.bat'
$dslite = Join-Path $CcsRoot 'ccs_base/DebugServer/bin/DSLite.exe'
New-Item -ItemType Directory -Force -Path $Workspace | Out-Null

# Quote the -ccs.* flags: unquoted, PowerShell splits them at the dot.
# Importing also pulls in the referenced ../freertos_kernel project.
& $cli -noSplash -workspace $Workspace -application com.ti.ccs.apps.importProject `
    '-ccs.location' $PSScriptRoot '-ccs.autoImportReferencedProjects' 'true' | Out-Null

$log = & $cli -noSplash -workspace $Workspace -application com.ti.ccs.apps.buildProject `
    '-ccs.projects' $project '-ccs.configuration' 'Debug' 2>&1
$log | Select-String -Pattern ': error|: warning|Problem summary|headless build complete' |
    Where-Object { $_ -notmatch 'msp432p401r_classic.h' } | ForEach-Object { $_.Line }
if (-not ($log -match '0 out of 1 projects have errors')) { throw 'CCS build failed.' }

$firmware = Join-Path $PSScriptRoot "Debug/$project.out"
Write-Output $firmware

if ($Flash) {
    & $dslite flash -c (Join-Path $PSScriptRoot 'targetConfigs/MSP432P401R.ccxml') -e -f -v $firmware
    if ($LASTEXITCODE -ne 0) { throw 'Flashing failed.' }
    Write-Output 'Flashed. Press the LaunchPad reset button (or power-cycle) to start.'
}
