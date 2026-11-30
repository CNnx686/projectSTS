param(
    [string]$EnginePath = $env:COCOS2DX_ROOT
)

# projectSTS 一键环境配置：创建引擎目录联接 -> 检查 VS/SDK -> 编译 Debug|Win32
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $MyInvocation.MyCommand.Path

Write-Host "== projectSTS 环境配置 ==" -ForegroundColor Cyan
Write-Host "仓库目录: $repo"

# 1. 定位引擎
if (-not $EnginePath) {
    foreach ($p in @('D:\cocos2d-x-3.17.2', 'C:\cocos2d-x-3.17.2', "$env:USERPROFILE\cocos2d-x-3.17.2", 'D:\cocos2d-x')) {
        if (Test-Path (Join-Path $p 'cocos\2d\libcocos2d.vcxproj')) { $EnginePath = $p; break }
    }
}
if (-not $EnginePath -or -not (Test-Path (Join-Path $EnginePath 'cocos\2d\libcocos2d.vcxproj'))) {
    Write-Host "找不到 cocos2d-x 3.17.2 引擎。" -ForegroundColor Red
    Write-Host "请指定路径后重试，例如：" -ForegroundColor Yellow
    Write-Host "  powershell -ExecutionPolicy Bypass -File .\setup_env.ps1 -EnginePath D:\cocos2d-x-3.17.2"
    exit 1
}
$EnginePath = (Resolve-Path $EnginePath).Path
Write-Host "引擎目录: $EnginePath"

# 引擎依赖是否齐全（GitHub 源码包需要 download-deps.py）
$external = Join-Path $EnginePath 'external'
if (-not (Test-Path (Join-Path $external 'recast')) -or -not (Test-Path (Join-Path $external 'chipmunk'))) {
    Write-Host "引擎的 external 依赖不完整，请先在引擎目录执行：" -ForegroundColor Red
    Write-Host "  python download-deps.py"
    exit 1
}

# 2. 中文路径提醒
if ($repo -match '[^\x00-\x7F]') {
    Write-Host "警告：仓库路径含非 ASCII 字符，MSVC 可能报错，建议换到纯英文路径。" -ForegroundColor Yellow
}

# 3. 创建 cocos2d 目录联接
$link = Join-Path $repo 'cocos2d'
if (Test-Path $link) {
    $item = Get-Item $link -Force
    $target = if ($item.Target) { @($item.Target)[0] } else { '' }
    if ($target -and ($target -ne $EnginePath)) {
        Write-Host "cocos2d 已存在但指向 $target，与指定引擎不一致。" -ForegroundColor Yellow
        Write-Host "如需重建：先删除该目录，再重新运行本脚本。"
    } else {
        Write-Host "cocos2d 联接已存在: -> $EnginePath"
    }
} else {
    cmd /c mklink /J "$link" "$EnginePath" | Out-Null
    if (Test-Path (Join-Path $link 'cocos\2d\libcocos2d.vcxproj')) {
        Write-Host "已创建 cocos2d 联接: -> $EnginePath" -ForegroundColor Green
    } else {
        Write-Host "创建联接失败，请用管理员身份重试。" -ForegroundColor Red
        exit 1
    }
}

# 4. 检查 Visual Studio / MSBuild
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { $vswhere = "$env:ProgramFiles\Microsoft Visual Studio\Installer\vswhere.exe" }
if (-not (Test-Path $vswhere)) {
    Write-Host "未找到 Visual Studio 安装器，请先安装 Visual Studio 2026 并勾选「使用 C++ 的桌面开发」。" -ForegroundColor Red
    exit 1
}
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) {
    Write-Host "Visual Studio 缺少 C++ 工具，请在 VS Installer 中安装「使用 C++ 的桌面开发」。" -ForegroundColor Red
    exit 1
}
$msbuild = Join-Path $vsPath 'MSBuild\Current\Bin\MSBuild.exe'
Write-Host "Visual Studio: $vsPath"

$sdks = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\Include" -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^10\.0\.\d+' } | Select-Object -ExpandProperty Name
if ($sdks) {
    Write-Host ("Windows SDK: " + ($sdks -join ', '))
} else {
    Write-Host "未检测到 Windows 10/11 SDK，请在 VS Installer 中安装。" -ForegroundColor Red
    exit 1
}

# 5. 编译
$sln = Join-Path $repo 'proj.win32\projectSTS.sln'
Write-Host "`n开始编译 Debug|Win32（首次会编译整个引擎，约 3-8 分钟）..." -ForegroundColor Cyan
& $msbuild $sln /p:Configuration=Debug /p:Platform=Win32 /m /v:minimal /nologo
if ($LASTEXITCODE -ne 0) {
    Write-Host "`n编译失败，请查看上方 error 行。" -ForegroundColor Red
    exit $LASTEXITCODE
}

$exe = Join-Path $repo 'proj.win32\Debug.win32\projectSTS.exe'
Write-Host "`n编译成功: $exe" -ForegroundColor Green
Write-Host "下一步：双击 proj.win32\projectSTS.sln 打开，启动项目选 projectSTS，按 F5 运行。"
