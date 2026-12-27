# 仅在新目录中准备固定版本。不得覆盖用户提供的 SDK。
param([Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $Destination) {
    throw "目录已存在，未修改。请使用 -EnginePath 指向已准备的引擎，或指定新的下载目录：$Destination"
}
$git = (Get-Command git.exe -ErrorAction Stop).Source
function Get-PinnedSource($Name, $Tag, $Commit, $Path) {
    & $git clone --depth 1 --branch $Tag "https://github.com/cocos2d/$Name.git" $Path
    if ($LASTEXITCODE -ne 0) { throw "下载失败：$Name，请检查 Git 与网络连接。" }
    $head = & $git -C $Path rev-parse HEAD
    if ($LASTEXITCODE -ne 0 -or $head -ne $Commit) { throw "版本不匹配：$Name，停止配置。" }
}

New-Item -ItemType Directory -Path $Destination | Out-Null
$engine = Join-Path $Destination 'engine'
$deps = Join-Path $Destination 'deps'
Get-PinnedSource 'cocos2d-x' 'cocos2d-x-3.17.2' '1528ea01d2749b4ef65e97f79cffa6135fe13c4d' $engine
Get-PinnedSource 'cocos2d-x-3rd-party-libs-bin' 'v3-deps-158' '793062ed3c0996e9c14c57b14ce338a029b4aa20' $deps
$prefix = $engine.Replace('\', '/') + '/external/'
& $git -C $deps checkout-index --all "--prefix=$prefix"
if ($LASTEXITCODE -ne 0) { throw '写入 external 失败，请检查目录权限和剩余空间。' }

# 上游工程仍指定旧 SDK，F5 不会继承命令行 /p，因此在这份专用副本中同步三个工程。
foreach ($project in @('cocos\2d\libcocos2d.vcxproj',
                       'cocos\editor-support\spine\proj.win32\libSpine.vcxproj',
                       'external\recast\proj.win32\librecast.vcxproj')) {
    $file = Join-Path $engine $project
    [xml]$xml = Get-Content -LiteralPath $file -Raw -Encoding UTF8
    $ns = $xml.DocumentElement.NamespaceURI
    $globals = $xml.Project.PropertyGroup | Where-Object { $_.Label -eq 'Globals' }
    $sdk = $globals.SelectSingleNode("*[local-name()='WindowsTargetPlatformVersion']")
    if (!$sdk) { $sdk = $globals.AppendChild($xml.CreateElement('WindowsTargetPlatformVersion', $ns)) }
    $sdk.InnerText = '10.0.26100.0'
    $configs = @($xml.Project.PropertyGroup | Where-Object { $_.Label -eq 'Configuration' })
    if ($configs.Count -lt 2) { throw "无法识别引擎工程：$project" }
    foreach ($group in $configs) {
        foreach ($old in $group.SelectNodes("*[local-name()='PlatformToolset']")) {
            [void]$group.RemoveChild($old)
        }
        $tool = $group.AppendChild($xml.CreateElement('PlatformToolset', $ns))
        $tool.InnerText = 'v143'
    }
    $xml.Save($file)
}
