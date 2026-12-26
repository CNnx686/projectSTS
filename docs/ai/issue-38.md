# AI 使用报告 · 前端素材与加载层

2026-12-26 · M3-W4 · 负责人 CNnx686 · [Issue #38](https://github.com/CNnx686/projectSTS/issues/38) · [本分支 PR](https://github.com/CNnx686/projectSTS/pulls?q=is%3Apr+head%3Afeat%2F38-ai-art-assets-and-manifest)

## 采用范围与人工复核

- 前端主 Agent 用 OpenAI 内置 ImageGen 以文字生成 10 张原画，查看结果并用 Python / Pillow 自动处理为 27 张 PNG 和一张 JPEG 拼图。没有外部图片输入。具体日期、提示词摘要、图集位置、处理方式与拟分发范围见[逐项清单](../art/assets.md)和[伴包说明](../../Resources/credits/ART_CREDITS.md)。拼图为成品缩略图，未作为引擎截图。
- Codex 对照交付清单与原画日期，原样复制成品，写入 `Views/ArtManifest`、Win32 工程登记、文档与台账，并编写隔离校验脚本和渲染探针。接入方式和对照表仅用于表现层。采用了上述实现与记录。原画、脚本、完整构建日志、可执行文件和依赖均留在仓库之外。
- 从 `main@fccf8d9` 建分支，[实现提交 609a47d](https://github.com/CNnx686/projectSTS/commit/609a47d1cefb224621025543af07b112d176e6b6)，玩家间距修复已另交 [PR #41](https://github.com/CNnx686/projectSTS/pull/41)。只读核对 [#37 接口](https://github.com/CNnx686/projectSTS/commit/ab7d467d8372b5506f300b6e412f51e115debd91)，未引入其改动。核对 #41 的 `4079163` 和 [PR #42](https://github.com/CNnx686/projectSTS/pull/42) 的 `28b6730`，改动文件无交集。未改场景、战斗逻辑、数据、网络或存档。选角、实战和其他场景的接入及交互验收留给 #39、#40。
- 本次无已记录的人工修图、人工修正、法律审查或正式批准。请非作者在最终提交核对素材边缘、实际可读性、授权范围、目录绑定及异常分支。未批准、合并或发布。

## 构建与复制

Windows 本机隔离树，Cocos2d-x 3.17.2，Visual Studio 2022 Community，MSVC v143 x86。分别在项目根目录执行下列命令，两个配置独立输出。省略仅控制日志详细程度的参数。

```powershell
foreach ($cfg in 'Debug','Release') {
    MSBuild.exe proj.win32\projectSTS.vcxproj /t:Rebuild /p:BuildProjectReferences=false "/p:SolutionDir=$PWD\proj.win32\" "/p:Configuration=$cfg" /p:Platform=Win32 /p:PlatformToolset=v143 /p:WindowsTargetPlatformVersion=10.0.26100.0 /p:CL_MPCount=3 /m:1 /nr:false
}
```

- 复用 #36 同版、同配置构建的引擎及依赖 DLL、LIB，未复用游戏对象文件。对照上次构建的 SDK 输入清单，5,338 项中 5,335 项 SHA-256 相同。其余是 libcocos2d、libSpine、librecast 三份 Win32 工程的默认工具集，以及 libcocos2d 的默认 Windows SDK 版本。两次命令行都显式覆盖为上列版本。复核缓存 DLL 的历史哈希和复制字节，未修改共享 SDK。
- 项目本身全量编译、链接，输出目录预先只有依赖文件。沿用原工程的 `xcopy /D /E /I /F /Y` 递归复制 Resources。未验证增量删除旧文件或制作候选安装包，干净打包由 #37 负责。
- 两配置均新编译 30 个项目对象文件并完成链接。按 MSBuild 汇总，Debug 为 0 错误、23 警告，Release 为 0 错误、22 警告。告警来自 SDK 的 RapidJSON 头文件（C4996），Debug 另有 LNK4075。分别从两套输出读取 27 张 PNG、`credits/ART_CREDITS.md`、四份正式 JSON 和四份 schema，各 36 个文件与对应源文件逐字节及 SHA-256 相同。
- 用 Python、Pillow、SHA-256 核对 27 个文件的类别、ID、路径、尺寸与像素格式。JPEG 及各 PNG 均与交付源逐字节一致。25 张 RGBA 图各含透明、半透明与不透明像素，非零 alpha 包围盒未触及画布边界，三张卡框中心全透明。两张背景为 RGB。已核对两份清单及工程登记。
- 原装 Release 的 `uv.dll` 仍直接导入 `VCRUNTIME140D.dll` 和 `ucrtbased.dll`，用 pefile 复查。未复制调试 CRT 或替换 DLL。实测限开发环境，不作独立分发验收。

## 实测与回归

在隔离副本编译独立探针，链接当次 `ArtManifest.obj` 和同配置 libcocos2d，子进程 PATH 加入已安装的 x86 开发运行库。以独立 Windows 桌面和不含 Resources 的工作目录启动，创建 1280×720 GL 视图。先用源素材验证 Debug，再对两份构建输出的资源副本分别测试。仅修改各探针副本。

| 操作 | 观察结果 |
| --- | --- |
| 逐项调用 `pathFor`、`create`，核对文件、尺寸、子节点、缩放、锚点和纹理复用 | 27/27 生成真实 Sprite。六个正式键均为 RGBA8888，角色与敌人底部对齐，等比缩放未越界 |
| 请求错类别、翻译名及含目录片段的键 | 均无路径。未用翻译名、单位索引或拼接路径加载 |
| 输入自定义 ID、空键，移走已缓存的史莱姆，逐出骷髅法师纹理后将 PNG 截断至 64 字节 | 每种请求三次，各返回 96×96 居中问号框。名字标签、血条、数值和意图均为同级独立节点，边界不相交。损坏文件触发预期的 libpng 读取错误，未反复解码 |
| 逐出正常岩甲兽纹理、截断能量图至 2 字节、空角色 ID、再取攻击图标 | 正常纹理可重新加载，短文件和空键回退，后续图标正常。探针截图成功，进程退出 0 |

探针初编时 `Size` 的花括号赋值有歧义，改为显式类型。首次 Debug 预跑在系统负载较高时超过 90 秒，延长测试等待后通过。构建输出的帧缓冲由 `utils::captureScreen` 获取。Debug 与 Release 两张 PNG 的 SHA-256 均为 `51344bbfdd09fe427f0d56d5245bb0da3f7c169475fd78dbf64da4a39cfb3cd6`。 本测试用独立场景放置素材和状态示例，未改动或测评 #39 的正式战斗布局。

MSVC x86、C++17、断言开启。运行 `run_a_tests.cmd`、`run_b_tests.cmd`，另编译 `tests/StageABridgeTest.cpp` 与 `run_cd_tests.cmd` 中的 C/D 测试源，后两者复用同一批新编译的业务对象文件并链接 `Ws2_32.lib`。A 19 项、B 16 组、Stage A 7 组、C/D 48 项均通过。另从隔离工作目录指定 `PROJECTSTS_CONTENT_DIR` 后复跑 90/90。未跑 GCC 或物理双机测试。
