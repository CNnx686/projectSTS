# 向尽头 · projectSTS

横屏卡牌冒险游戏，提供 Windows 桌面版和 Android 试玩版。选择哈耶克或莱恩利，在地图上挑选路线、出牌作战、收集遗物，挑战首领。局域网模式支持两人合作战斗。

| 你手里有什么 | 从哪里开始 |
| --- | --- |
| 老师或组员提供的 `Release-candidate` 完整压缩包 | [直接试玩](#直接试玩) |
| Windows 源代码 | [从源码运行](#从源码运行) |
| Android 手机或 Android 开发环境 | [横屏试玩端 · 安装、编译与操作](docs/android.md) |
| 游戏已打开 | [操作与存档](#操作与存档) · [双人联机](#双人联机) |
| 需要改代码 | [目录与开发规范](#目录与开发规范) · [回归检查](#回归检查) |

## 直接试玩

1. 把压缩包完整解压到可写目录，例如 `D:\Games\Expedition`。保留程序旁的 DLL 和 `Resources` 目录。
2. 双击候选包内的 `projectSTS.exe`，主菜单应显示「向尽头」「新游戏」「继续游戏」「联机」「设置」「退出游戏」。第一次没有存档时，「继续游戏」不可用。
3. 若提示缺少正式版 VC 运行库，请安装微软 [Visual C++ x86 运行库](https://aka.ms/vs/17/release/vc_redist.x86.exe)。64 位 Windows 运行这个 Win32 游戏也要用 x86 运行库。

仓库的 **Code → Download ZIP** 只包含源码。开发用的 `Release.win32` 目录中，原装引擎的 `uv.dll` 仍依赖调试 CRT。不要直接把该目录发给其他人，详见[候选包制作与验证](docs/issue-37-enemy-content-id.md)。

## 从源码运行

### 统一构建环境

| 项目 | 基准 |
| --- | --- |
| 开发机 | Windows x64，游戏目标为 **Win32 / x86** |
| IDE 和编译器 | Visual Studio **2022** 17.x，已测 Community 17.14，MSVC **v143**，C++17，`/utf-8` |
| Windows SDK | **10.0.26100.0**，含 x86 库和资源编译器 |
| 游戏引擎 | [Cocos2d-x 3.17.2](https://github.com/cocos2d/cocos2d-x/tree/1528ea01d2749b4ef65e97f79cffa6135fe13c4d) 和 [v3-deps-158](https://github.com/cocos2d/cocos2d-x-3rd-party-libs-bin/tree/793062ed3c0996e9c14c57b14ce338a029b4aa20) |
| 首次配置 | Git for Windows、Windows PowerShell 5.1、能访问 GitHub 的网络 |
| 可选维护工具 | Python 3.10+ 用于仓库检查和打包，clang-format 19 用于 C++ 排版 |

在 Visual Studio Installer 中安装 **Visual Studio 2022**，勾选「使用 C++ 的桌面开发」。在「单个组件」里确认已选「MSVC v143 - VS 2022 C++ x64/x86 生成工具」和 Windows 11 SDK 10.0.26100。只在电脑上安装 Cocos Creator 无法提供本项目需要的 C++ 引擎。

### 第一次运行

打开普通 PowerShell。下面的示例使用新目录 `D:\projectSTS` 和 `D:\sts-sdk`。如果它们已存在，请另选两个短英文路径。已克隆项目的组员直接进入自己的仓库根目录，跳过第一行。

```powershell
git clone https://github.com/CNnx686/projectSTS.git D:\projectSTS
Set-Location D:\projectSTS
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup_env.ps1 -FetchEngine D:\sts-sdk
```

首次命令会检查 VS 和 SDK，下载两份固定提交，准备专用引擎，将其中三个引擎工程设为 v143 和指定 SDK，再建立仓库下的 `cocos2d` 目录联接并构建 Debug。只对本次 PowerShell 进程设置执行策略。下载目录必须尚未创建；脚本不会替换已有引擎。请保留 `D:\sts-sdk\engine`。

看到「编译成功」后，在同一 PowerShell 窗口运行以下命令。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup_env.ps1 -LaunchOnly
```

启动命令仅为游戏进程添加本机 x86 调试运行库搜索路径，不改系统环境变量。直接双击开发版 exe 可能找不到调试 DLL。启动开发用 Release 时，给同一命令加上 `-Configuration Release`。

也可以用 VS 2022 打开 `proj.win32\projectSTS.sln`，右键 **projectSTS → 设为启动项目**，选择 **Debug | Win32**，按 **F5**。找不到 Win32 时，请在配置管理器里确认当前打开的是上述解决方案。

### 已有完整引擎或需要重新编译

手动准备的引擎根目录要同时含有 `cocos\cocos2d.h`、`external\config.json`、Win32 预编译库和依赖源码。只下载引擎源码缺少配套依赖。下面第一行只预检，第二行才会创建联接并构建。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup_env.ps1 -EnginePath D:\sts-sdk\engine -CheckOnly
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup_env.ps1 -EnginePath D:\sts-sdk\engine
```

脚本不会重定向手动提供的 SDK 工程。原始引擎若仍指向旧 Windows SDK，请优先用上面的命令行构建。需要在 IDE 调试时，使用首次运行流程生成专用引擎，避免改动其他项目共享的 SDK。

以后在仓库根目录执行以下命令即可。默认沿用已有联接，若设置了 `COCOS2DX_ROOT`，它也应指向同一个引擎目录。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup_env.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup_env.ps1 -Configuration Release
```

两套输出分别位于 `proj.win32\Debug.win32` 和 `proj.win32\Release.win32`。更新或删除资源后，建议从空输出目录重新构建，以免旧资源残留。

## 操作与存档

- **开局**　点击「新游戏」，选角色并确认。确认新开局会清理上一局的进度。如需保留，先退出游戏并备份存档。
- **走地图**　选择标为可前往的节点。战斗获胜后可选奖励或跳过，宝箱可领取遗物，在休息节点按界面提示操作。
- **出牌**　看牌面费用和当前能量。点击需要敌方目标的牌后再点敌人，其他牌点击后直接尝试打出。能量不足时请换牌或结束回合。根据敌人意图决定是否留出能量防御。
- **伤害为零时**　点开战斗日志中带「+」的条目查看每段结算。负力量时轻击和星火每次施放的固定段至少有 1 点盾前伤害，护盾可完全挡住。随机追加仍可能为 0。联机请双方都更新，结算以房主版本为准。
- **继续游戏**　单机按地图检查点存档，含首领战前检查点。重新启动后从「继续游戏」回到最近保存的进度。战斗中的每次操作不会单独存档。通关或失败后本局存档会清理。
- **存档位置**　默认文件名运行时通常是 `%LOCALAPPDATA%\projectSTS\save_slot1.json`。Debug 和 Release 可能共用同一个槽位。遇到存档损坏或版本不兼容，请先保留原文件。
- **设置**　可调音量，Windows 可切换全屏或窗口。按主菜单「退出游戏」退出。
- **宝箱与遗物**　进入地图上的可达宝箱，先看遗物插画与效果，再点「领取遗物」或「跳过」。跳过后不能回到该宝箱。地图左侧牌组下方的图标包含初始遗物和本局已领取的遗物，点图标可重看，点「返回地图」关闭详情。
- **试听与回看**　打开「设置 → 胜负演出」，选择哈耶克或莱恩利的胜、败场次。再次点同一场可重播，返回设置恢复菜单声。预览不读写冒险进度。
- **战斗与结局**　普通战斗获胜后有约两秒的庆祝动作。击败首领或冒险失败后看完整演出。想听完《破晓》或《余烬》，请停留约八秒。

第一次试玩可用这条路径确认基本功能。新游戏 → 选角 → 可达战斗节点 → 出一张牌 → 结束回合 → 胜利后处理奖励 → 返回地图 → 重新启动并继续游戏。

## 双人联机

1. 两台电脑接入同一局域网，使用同版完整包。房主进入「联机」并点击「创建房间」。
2. 房主在终端运行 `ipconfig`，把当前 Wi-Fi 或以太网的 **IPv4 地址**告诉队友。客端输入该地址，点击「加入房间」。端口固定为 TCP 17853，输入框只填地址。
3. 双方选择自己的角色并点击「准备」。要换角色先取消准备。双方就绪后，由房主点击「开始战斗」。
4. 合作战斗结束后按提示回到大厅。断开或超时后重新建房加入。联机对战独立于单机冒险存档。

同一台电脑双开时，客端可用 `127.0.0.1`。跨设备请使用房主的实际局域网地址。连接失败先核对同网段、网络隔离和房主的专用网络防火墙规则，无需关闭防火墙。

## 常见问题

| 现象 | 处理 |
| --- | --- |
| 找不到 MSBuild、MSB8020 或 MSB8036 | 用 Installer 补装 VS 2022 v143 和 SDK 10.0.26100.0，重新执行预检。 |
| `cocos2d` 已存在或指向另一目录 | 用 `Get-Item .\cocos2d -Force \| Format-List LinkType,Target` 核对路径。确认环境变量和参数一致，保留原目录，必要时在新工作目录配置。 |
| 下载中断，或缺少 clipper、recast、chipmunk 等文件 | 检查网络和磁盘，在新的下载目录运行首次配置。已有仓库联接时请用干净检出目录。 |
| 提示缺少 `ucrtbased.dll`、`VCRUNTIME140D.dll` 或启动报 0xc0000135 | 试玩请检查候选包是否完整。开发机检查 C++ 工作负载和输出目录中的 DLL。不要从第三方网站下载单个 DLL。 |
| 提示无法读取游戏内容 | 确保程序旁有完整 `Resources`，包含四份数据和四份 Schema。检查是否曾配置 `PROJECTSTS_CONTENT_DIR` 指向其他版本。 |
| 中文注释乱码 | 先关闭未保存的乱码文件，再按 UTF-8 重新打开。源码使用 UTF-8，编译参数为 `/utf-8`，PowerShell 脚本使用 UTF-8 BOM。 |

## 目录与开发规范

| 位置 | 用途 |
| --- | --- |
| `Classes/` 根目录 | 程序入口协调、战斗内核、牌堆、角色和效果定义 |
| `Classes/content/`、`Classes/adapters/` | 内容解析与校验、游戏只读接口及战斗适配 |
| `Classes/adventure/`、`Classes/net/` | 冒险流程、存档、局域网协议和会话 |
| `Classes/Scenes/`、`Classes/Views/`、`Classes/Audio/` | 场景、界面组件和音频 |
| `Resources/` | 运行时数据、Schema、立绘、UI、字体、音频、署名 |
| `proj.win32/` | VS 解决方案、工程清单、筛选器和 Windows 入口 |
| `proj.android/` | Android 横屏入口、原生库构建、APK 打包与校验 |
| `tests/`、`tools/` | 回归用例、工程检查、依赖准备和发布工具 |
| `examples/cocos2d-x/` | 原始引擎示例，独立保存，不参与游戏编译和制包 |
| `docs/` | [架构](docs/架构约定.md)、[战斗规则](docs/规则说明.md)、[数据格式](docs/数据格式.md)、[地图](docs/地图设计.md)、[代码规范](docs/development.md)、AI 记录 |

## 回归检查

在仓库根目录打开 **x86 Native Tools Command Prompt for VS 2022**，运行 `run_tests.cmd`。它依次执行 A 战斗、C/D 流程和网络、B 内容、Stage 独立桥接测试，任一套失败即返回非零。日志位置随命令打印。

安装 Python 后可执行 `python -X utf8 tools/check_source.py` 核对编码、文件名和工程清单。完整排版检查及新增文件流程见[开发规范](docs/development.md)。
