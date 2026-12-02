param(
    [switch]$FreeRTOS,
    [string]$CourseRoot = 'E:/Github/school/cmpe146-2026-MSP-EXP432P401R',
    [string]$SdkRoot = 'C:/ti/simplelink_msp432p4_sdk_3_40_01_02',
    [string]$ToolchainBin = 'C:/ti/arm-gnu-toolchain-15.3.rel1-mingw-w64-x86_64-arm-none-eabi/bin'
)

$ErrorActionPreference = 'Stop'
$mode = if ($FreeRTOS) { 'freertos' } else { 'polling' }
$buildDirectory = Join-Path $env:TEMP "smart-pc-fan-controller/$mode"
New-Item -ItemType Directory -Force -Path $buildDirectory | Out-Null
$gcc = Join-Path $ToolchainBin 'arm-none-eabi-gcc.exe'
$gxx = Join-Path $ToolchainBin 'arm-none-eabi-g++.exe'
$sdk = "$SdkRoot/source"
$deviceRoot = "$sdk/ti/devices/msp432p4xx"
$common = @(
    '-mcpu=cortex-m4', '-mthumb', '-mfpu=fpv4-sp-d16', '-mfloat-abi=hard',
    '-Og', '-g3', '-ffunction-sections', '-fdata-sections', '-D__MSP432P401R__',
    "-I$sdk", "-I$deviceRoot/inc", "-I$sdk/third_party/CMSIS/Include", "-I$CourseRoot"
)
$cSources = @(
    "$deviceRoot/startup_system_files/gcc/startup_msp432p401r_gcc.c",
    "$deviceRoot/startup_system_files/system_msp432p401r.c"
)
$cppSources = @(
    "$PSScriptRoot/main.cpp",
    "$PSScriptRoot/app/FanController.cpp",
    "$PSScriptRoot/drivers/PcFan.cpp",
    "$PSScriptRoot/drivers/Thermistor.cpp",
    "$PSScriptRoot/platform/LaunchPad.cpp"
)
if ($FreeRTOS) {
    $kernel = "$CourseRoot/freertos_kernel/FreeRTOS/Source"
    $port = "$kernel/portable/GCC/ARM_CM4F"
    $common += @('-DFAN_USE_FREERTOS', "-I$PSScriptRoot/rtos", "-I$kernel/include", "-I$port")
    $cSources += @(
        "$kernel/tasks.c", "$kernel/list.c", "$kernel/queue.c", "$kernel/timers.c",
        "$port/port.c", "$kernel/portable/MemMang/heap_4.c"
    )
    $cppSources += @(
        "$PSScriptRoot/rtos/Tasks.cpp",
        "$PSScriptRoot/app/Display.cpp",
        "$PSScriptRoot/drivers/Ssd1306.cpp"
    )
}

$objectFiles = foreach ($source in $cSources + $cppSources) {
    $objectFile = Join-Path $buildDirectory ((Split-Path -Leaf $source) + '.o')
    if ($source.EndsWith('.cpp')) {
        & $gxx @common -std=c++17 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -fno-threadsafe-statics -c $source -o $objectFile
    } else {
        & $gcc @common -c $source -o $objectFile
    }
    if ($LASTEXITCODE -ne 0) { throw "Compilation failed for $source" }
    $objectFile
}

$elf = Join-Path $buildDirectory 'fan-controller.elf'
& $gxx @common '--specs=nano.specs' '--specs=nosys.specs' '-Wl,--gc-sections' -T "$deviceRoot/linker_files/gcc/msp432p401r.lds" @objectFiles -lm -o $elf
if ($LASTEXITCODE -ne 0) { throw 'Firmware link failed.' }
Write-Output $elf
