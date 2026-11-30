# projectSTS

类杀戮尖塔（Slay the Spire 风格）卡牌游戏，Cocos2d-x 3.17.2 / C++ / Win32。

## 组员上手（首次四步）

1. **装 Visual Studio 2026**，安装时勾选「使用 C++ 的桌面开发」（含 MSVC v145 工具集和 Windows 10/11 SDK）。
2. **准备引擎**：拿到 cocos2d-x **3.17.2** 的完整目录（含 `external/` 依赖），解压到**纯英文、无空格**路径，例如 `D:\cocos2d-x-3.17.2`。
   - 从网盘/群文件拿打包好的引擎最省事，版本也一致；
   - 若自行下载：`https://github.com/cocos2d/cocos2d-x/archive/refs/tags/cocos2d-x-3.17.2.zip`，解压后还需在引擎目录执行 `python download-deps.py` 拉取第三方库。
3. **克隆仓库后，在仓库根目录执行**：

```bat
powershell -ExecutionPolicy Bypass -File .\setup_env.ps1 -EnginePath D:\cocos2d-x-3.17.2
```

脚本会依次：创建 `cocos2d` 目录联接 → 检查 VS 与 SDK → 编译 Debug|Win32。看到 `编译成功` 即可。

4. 打开 `proj.win32\projectSTS.sln`，启动项目选 `projectSTS`，按 **F5**。

## 环境版本

| 项 | 版本 |
| --- | --- |
| 引擎 | Cocos2d-x 3.17.2 |
| IDE | Visual Studio 2026（v145 工具集） |
| SDK | Windows SDK 10.0.26100 |
| 平台 | Windows x86（Win32） |

## 目录结构

```
Classes/      游戏逻辑（主要写这里）
Resources/    图片、字体、音频
proj.win32/   VS 解决方案与工程
cocos2d/      -> 引擎的目录联接（不提交）
```

## 命令行构建

```bat
msbuild proj.win32\projectSTS.sln /p:Configuration=Debug /p:Platform=Win32
```

产物：`proj.win32\Debug.win32\projectSTS.exe`。

## 常见问题

| 现象 | 原因与处理 |
| --- | --- |
| 找不到 `cocos2d` 目录 / 头文件缺失 | 目录联接没建，重跑 `setup_env.ps1` |
| `MSB8036 找不到 Windows SDK` | 装的 SDK 版本不对，用 VS Installer 补装 Windows 10/11 SDK |
| `找不到 v143/v145 工具集` | VS 没装 C++ 工作负载，VS Installer 里补上 |
| 编译报奇怪的语法错误 | 仓库路径含中文，换到纯英文路径 |
| `external` 里缺 recast/chipmunk | 引擎依赖不全，执行 `python download-deps.py` |

## 协作约定

- 每人用自己的 GitHub 账号提交，提交信息写清模块，例如 `feat(battle): 实现抽牌与弃牌`
- 开工前先 Pull，收工后 Push
- `cocos2d/`、`proj.win32/Debug.win32/`、`*.log` 已在 `.gitignore` 中，不要强行提交
- 新增 `.cpp` 后记得在 VS 里右键项目 → 添加 → 现有项，否则不参与编译
