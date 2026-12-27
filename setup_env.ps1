[CmdletBinding(DefaultParameterSetName='Local')]
param(
    [Parameter(ParameterSetName='Local')][string]$EnginePath = $env:COCOS2DX_ROOT,
    [Parameter(Mandatory, ParameterSetName='Fetch')][string]$FetchEngine,
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Debug',
    [Parameter(ParameterSetName='Local')][switch]$LaunchOnly,
    [switch]$CheckOnly
)
$ErrorActionPreference = 'Stop'
$repo = $PSScriptRoot
$link = Join-Path $repo 'cocos2d'
$sdk = '10.0.26100.0'
$pf = [Environment]::GetFolderPath('ProgramFilesX86')
$vswhere = Join-Path $pf 'Microsoft Visual Studio\Installer\vswhere.exe'
if (!(Test-Path -LiteralPath $vswhere)) { throw '请先安装 Visual Studio 2022 与“使用 C++ 的桌面开发”。' }
$vs = & $vswhere -latest -version '[17.0,18.0)' -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.Component.MSBuild -property installationPath
if (!$vs) { throw '需要 VS 2022、MSBuild、MSVC v143 x86/x64，请用 Visual Studio Installer 补装。' }
$msbuild = Join-Path $vs 'MSBuild\Current\Bin\MSBuild.exe'
$tools = Join-Path $vs 'VC\Tools\MSVC'
if (!(Test-Path $msbuild) -or !(Test-Path "$tools\14.*\bin\Hostx64\x86\cl.exe") -or
    !(Test-Path "$vs\MSBuild\Microsoft\VC\v170\Platforms\Win32\PlatformToolsets\v143\Toolset.props")) {
    throw "缺少 MSBuild 或 v143 Win32 工具集：$vs"
}
$kits = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots').KitsRoot10
foreach ($file in @("Include\$sdk\um\Windows.h", "Include\$sdk\ucrt\stdio.h",
                    "Lib\$sdk\um\x86\kernel32.lib", "Lib\$sdk\ucrt\x86\ucrt.lib", "bin\$sdk\x86\rc.exe")) {
    if (!(Test-Path -LiteralPath (Join-Path $kits $file))) { throw "请补装 Windows SDK $sdk，缺少 $file" }
}
Write-Host "VS 2022 $vs | v143 | Windows SDK $sdk | $Configuration Win32"
$output = Join-Path $repo "proj.win32\$Configuration.win32"
$exe = Join-Path $output 'projectSTS.exe'
$redist = (Get-Content -LiteralPath "$vs\VC\Auxiliary\Build\Microsoft.VCRedistVersion.default.txt" -Raw).Trim()
$crt = "$vs\VC\Redist\MSVC\$redist\debug_nonredist\x86\Microsoft.VC143.DebugCRT"
$ucrt = "$kits\bin\$sdk\x86\ucrt"
foreach ($dll in @("$crt\vcruntime140d.dll", "$crt\msvcp140d.dll", "$ucrt\ucrtbased.dll")) {
    if (!(Test-Path -LiteralPath $dll)) { throw "缺少 x86 调试运行库，请修复 VS 2022 C++ 工作负载和 SDK：$dll" }
}
if ($LaunchOnly) {
    if ($CheckOnly) { throw '-LaunchOnly 不能与 -CheckOnly 同时使用。' }
    if (!(Test-Path $exe -PathType Leaf)) { throw "请先编译 $Configuration Win32。" }
    # 原装 uv.dll 也用调试 CRT，仅对本次子进程补充搜索路径。
    $start = New-Object System.Diagnostics.ProcessStartInfo
    $start.UseShellExecute = $false
    $start.FileName = $exe
    $start.WorkingDirectory = $output
    $start.EnvironmentVariables['PATH'] = "$crt;$ucrt;$env:PATH"
    $game = [Diagnostics.Process]::Start($start)
    if ($game.WaitForExit(2000) -and $game.ExitCode -ne 0) { throw "启动失败，退出码 $($game.ExitCode)" }
    Write-Host "已启动 $exe (PID $($game.Id))"
    exit 0
}
$entry = Get-ChildItem -LiteralPath $repo -Force | Where-Object { $_.Name -eq 'cocos2d' }
if ($PSCmdlet.ParameterSetName -eq 'Fetch') {
    if ($CheckOnly -or $entry) { throw '下载仅用于首次配置。已有 cocos2d 时请去掉 -FetchEngine。' }
    $dest = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($FetchEngine)
    & "$repo\tools\prepare_engine.ps1" -Destination $dest
    $EnginePath = Join-Path $dest 'engine'
}
if ($entry) {
    if ($entry.LinkType -ne 'Junction' -or !$entry.Target) { throw 'cocos2d 已存在且不是目录联接，未修改。请使用干净检出目录。' }
    $target = @($entry.Target)[0]
    if (!$EnginePath) { $EnginePath = $target }
    if ((Get-Item -LiteralPath $target).FullName -ne (Get-Item -LiteralPath $EnginePath).FullName) {
        throw "已有联接指向 $target，指定的是 $EnginePath。请核对路径和 COCOS2DX_ROOT，未更改联接。"
    }
}
if (!$EnginePath) { throw '首次运行请用 -FetchEngine 下载到新目录，或用 -EnginePath 指定完整的 Cocos2d-x 3.17.2。' }
$root = (Get-Item -LiteralPath $EnginePath).FullName
if ($root -match '[^\x21-\x7e]' -or $repo -match '[^\x21-\x7e]') {
    Write-Warning '旧引擎构建脚本可能无法处理空格或中文，建议使用简短英文路径。'
}
$header = Get-Content -LiteralPath "$root\cocos\cocos2d.h" -Raw -Encoding UTF8
$config = Get-Content -LiteralPath "$root\external\config.json" -Raw -Encoding UTF8 | ConvertFrom-Json
if ($header -notmatch '(?m)^\s*#define\s+COCOS2D_VERSION\s+0x00031702\b' -or $config.version -ne 'v3-deps-158') {
    throw '版本不匹配，需要 Cocos2d-x 3.17.2 和 v3-deps-158。'
}
foreach ($file in @('cocos\2d\libcocos2d.vcxproj', 'cocos\2d\cocos2dx.props',
                    'cocos\editor-support\spine\proj.win32\libSpine.vcxproj',
                    'external\recast\proj.win32\librecast.vcxproj', 'external\json\document.h',
                    'external\chipmunk\include\chipmunk\chipmunk.h', 'external\uv\prebuilt\win32\uv.dll',
                    'external\websockets\prebuilt\win32\websockets.dll', 'external\curl\prebuilt\win32\libcurl.lib')) {
    if (!(Test-Path -LiteralPath (Join-Path $root $file) -PathType Leaf)) { throw "引擎依赖不完整，缺少 $file" }
}
$versions = Join-Path $root 'external\version.json'
if (Test-Path -LiteralPath $versions) {
    $deps = Get-Content -LiteralPath $versions -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($deps.prebuilt_libs_version -ne 'v3-deps-158') { throw 'external 依赖实际版本应为 v3-deps-158。' }
}
# 精简 SDK 可能没有 version.json，仍校验两份关键 Win32 二进制；分发用的 uv.dll 只进候选包。
$expected = @{
    'uv\prebuilt\win32\uv.dll' = '40CDBC029AFB3A4026A1AADBEBDE6D1E8F97153034D23D8277DD6256E4955A0E'
    'websockets\prebuilt\win32\websockets.dll' = '62DD91FDF3E18CABAEEBB80203918BD5F84D9443E8D547185F0BA4BC29F1270B'
}
foreach ($file in $expected.Keys) {
    if ((Get-FileHash -Algorithm SHA256 -LiteralPath "$root\external\$file").Hash -ne $expected[$file]) {
        throw "Win32 引擎依赖与 v3-deps-158 不一致：$file"
    }
}
# 稀疏检出可能有头文件却没有实现，直接读取引擎清单，避免耗时编译后才发现缺件。
foreach ($path in @('cocos\2d\libcocos2d.vcxproj', 'cocos\editor-support\spine\proj.win32\libSpine.vcxproj',
                    'external\recast\proj.win32\librecast.vcxproj')) {
    $project = Join-Path $root $path
    [xml]$xml = Get-Content -LiteralPath $project -Raw -Encoding UTF8
    foreach ($source in $xml.SelectNodes("//*[local-name()='ClCompile' and @Include]")) {
        $file = Join-Path (Split-Path -Parent $project) $source.Include
        if (![IO.File]::Exists($file)) { throw "引擎工程 $path 缺少编译文件 $($source.Include)，请使用完整依赖。" }
    }
}
Write-Host "Cocos2d-x 3.17.2 | v3-deps-158 | $root"
if ($CheckOnly) { Write-Host '环境预检通过，未创建联接或执行编译。'; exit 0 }
if (!$entry) { New-Item -ItemType Junction -Path $link -Target $root | Out-Null }

# 限制并行度，避免引擎和应用同时启动过多编译器。
& $msbuild "$repo\proj.win32\projectSTS.sln" "/p:Configuration=$Configuration" /p:Platform=Win32 /p:PlatformToolset=v143 "/p:WindowsTargetPlatformVersion=$sdk" /p:CL_MPCount=4 /m:1 /nr:false /v:minimal /nologo
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
foreach ($file in @('projectSTS.exe', 'Resources\cards.json', 'uv.dll', 'websockets.dll')) {
    if (!(Test-Path -LiteralPath (Join-Path $output $file) -PathType Leaf)) { throw "输出缺件：$file" }
}
Write-Host "编译成功：$exe" -ForegroundColor Green
Write-Host "启动命令：powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup_env.ps1 -Configuration $Configuration -LaunchOnly"
