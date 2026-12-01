param(
 [string]$ToolchainBin = ''
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if (!$ToolchainBin) {
 $gccCommand = Get-Command arm-none-eabi-gcc.exe -ErrorAction SilentlyContinue
 if ($gccCommand) { $ToolchainBin = Split-Path $gccCommand.Source }
 else {
  $ideRoots = @('C:\ST', 'C:\Program Files\STMicroelectronics')
  foreach ($ideRoot in $ideRoots) {
   if (Test-Path -LiteralPath $ideRoot) {
    $gccFile = Get-ChildItem -LiteralPath $ideRoot -Filter arm-none-eabi-gcc.exe -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($gccFile) { $ToolchainBin = $gccFile.DirectoryName; break }
   }
  }
 }
}
if (!(Test-Path -LiteralPath "$ToolchainBin\arm-none-eabi-gcc.exe")) {
 throw 'Install STM32CubeIDE or pass -ToolchainBin pointing to its ARM GCC bin folder.'
}
$build = 'build'
Push-Location -LiteralPath $root
try {
New-Item -ItemType Directory -Force -Path $build | Out-Null
$common = @('-mcpu=cortex-m4','-mthumb','-mfpu=fpv4-sp-d16','-mfloat-abi=hard','-DSTM32F446xx','-DUSE_HAL_DRIVER','-Og','-g3','-ffunction-sections','-fdata-sections','-Wall','-Wextra')
$includes = @(
 'Core', 'Core/Platform', 'Core/Platform/STM32', 'Drivers/HAL/Inc', 'Drivers/CMSIS/Device', 'Drivers/CMSIS/Core',
 'Middlewares/FreeRTOS/include', 'Middlewares/FreeRTOS/portable/GCC/ARM_CM4F'
) | ForEach-Object { '-I' + $_ }
$sources = @(Get-ChildItem -Path "$root\Core" -Recurse -File -Filter '*.c') +
           @(Get-ChildItem -Path "$root\Drivers\HAL\Src" -File -Filter '*.c') +
           @(Get-ChildItem -Path "$root\Middlewares\FreeRTOS" -Recurse -File -Filter '*.c') +
           @(Get-ChildItem -Path "$root\Core" -Recurse -File -Filter '*.s')
$objects = @()
foreach ($source in $sources) {
 $sourceRelative = $source.FullName.Substring($root.Length + 1)
 $obj = Join-Path $build ($sourceRelative + '.o')
 New-Item -ItemType Directory -Force -Path (Split-Path $obj) | Out-Null
 $extra = if ($source.Extension -eq '.c') { @('-std=c11') } else { @('-x','assembler-with-cpp') }
 $compileArgs = @($common) + @($includes) + @($extra) + @('-c', $sourceRelative, '-o', $obj)
 & "$ToolchainBin\arm-none-eabi-gcc.exe" @compileArgs
 if ($LASTEXITCODE) { throw "Compile failed: $($source.Name)" }
 $objects += $obj
}
$elf = 'build/motor_f446re.elf'
& "$ToolchainBin\arm-none-eabi-gcc.exe" @common @objects '-T' 'STM32F446RE_FLASH.ld' '--specs=nosys.specs' '-Wl,--gc-sections' ('-Wl,-Map=' + "$build/motor_f446re.map") '-Wl,--no-warn-rwx-segments' '-lm' -o $elf
if ($LASTEXITCODE) { throw 'Link failed' }
& "$ToolchainBin\arm-none-eabi-objcopy.exe" -O binary $elf "$build\motor_f446re.bin"
if ($LASTEXITCODE) { throw 'Binary conversion failed' }
& "$ToolchainBin\arm-none-eabi-objcopy.exe" -O ihex $elf "$build\motor_f446re.hex"
if ($LASTEXITCODE) { throw 'Hex conversion failed' }
& "$ToolchainBin\arm-none-eabi-size.exe" $elf
Write-Output "Build OK: $elf"
} finally { Pop-Location }
