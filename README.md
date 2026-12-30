# 向尽头 · projectSTS

横屏卡牌冒险游戏，提供 Windows 桌面版和 Android 试玩版。选择哈耶克或莱恩利，在地图上挑选路线、出牌作战、收集遗物，挑战首领。局域网可选双人单场战斗或六层整章冒险。

## 项目文档

[运行、操作与联机](docs/README.md) · [设计与实现报告](docs/项目设计与实现报告.md) · [加分项与测试报告](docs/加分项与测试报告.md) · [AI 使用说明](docs/AI使用说明.md)

![双人合作战斗中的两名角色与敌方意图](docs/插图/team-1280.png)

| 想了解什么 | 建议从这里读起 |
| --- | --- |
| 玩法与成长 | [出牌与结算](docs/规则说明.md) · [路线和奖励](docs/地图设计.md) · [背包与存档](docs/项目设计与实现报告.md#fig-inventory) |
| 程序怎么组织 | [架构约定](docs/架构约定.md) · [类图与流程图](docs/项目设计与实现报告.md#figures) · [内容数据格式](docs/数据格式.md) · [C++ 设计取舍](docs/项目设计与实现报告.md#cpp) |
| 双端如何协作 | [发现与入房](docs/项目设计与实现报告.md#fig-network) · [整章同步](docs/项目设计与实现报告.md#chapter06) · [断线恢复](docs/项目设计与实现报告.md#fig-reconnect) |
| 如何复现实验 | [固定手牌的两种打法](docs/项目设计与实现报告.md#design-trace) · [整局胜败对照](docs/项目设计与实现报告.md#design-journey) · [测试与验证范围](docs/加分项与测试报告.md#bonus-suites) |
| 引擎与素材 | [来源与用途](docs/项目设计与实现报告.md#rights) · [许可汇编](docs/第三方许可与来源.txt) |

## 快速开始

| 你手里有什么 | 从哪里开始 |
| --- | --- |
| 老师或组员提供的 `Release-candidate` 完整压缩包 | [直接试玩](#直接试玩) |
| Windows 源代码 | [从源码运行](#从源码运行) |
| Android 手机或 Android 开发环境 | [横屏试玩端 · 安装、编译与操作](docs/android.md) |
| 游戏已打开 | [操作与存档](#操作与存档) · [双人联机](#双人联机) |
| 需要改代码 | [目录与开发规范](#目录与开发规范) · [回归检查](#回归检查) |

## 直接试玩

1. 把 Windows 运行包完整解压到全英文的可写短路径，例如 `D:\Games\Expedition`。保留程序旁的 DLL 和 `Resources` 目录。
2. 双击候选包内的 `projectSTS.exe`，主菜单应显示「向尽头」「新游戏」「继续游戏」「联机」「设置」「退出游戏」。第一次没有存档时，「继续游戏」不可用。
3. 缺少 DLL 时，对照[Windows 运行库表](#win-runtime)按报错文件安装相应的 x86 组件。

Windows 窗口使用[能量球](Resources/art/ai/icons/energy.png)作为[图标](proj.win32/res/game.ico)。ICO 内封装原始 128×128 透明 PNG，来源见[美术记录](Resources/credits/ART_CREDITS.md)。

仓库的 **Code → Download ZIP** 包含源码、资源及文档，不附可直接运行的 EXE 或 APK。开发用的 `Release.win32` 目录中，原装引擎的 `uv.dll` 仍依赖调试 CRT。不要直接把该目录发给其他人，详见[候选包制作与验证](docs/issue-37-enemy-content-id.md)。

<a id="win-runtime"></a>

### Windows 首次运行与缺少 DLL 的处理

本游戏是 **Win32（x86）** 程序，在 64 位 Windows 上也需要 x86 运行库。若已能启动，无需重复安装。若系统提示缺少下表文件，请从[微软 Visual C++ 可再发行组件下载页](https://learn.microsoft.com/zh-cn/cpp/windows/latest-supported-vc-redist?view=msvc-170)找到对应年份，选 **X86**，安装或修复后重新打开游戏。

| 启动提示中缺少的文件 | 对应的 x86 运行库 | 随包使用它的文件举例 |
| --- | --- | --- |
| `MSVCR100.dll` | Visual C++ 2010 SP1 | `sqlite3.dll` |
| `MSVCR110.dll` | Visual C++ 2012 Update 4 | `OpenAL32.dll`、`libvorbisfile.dll`、`libmpg123.dll` |
| `MSVCR120.dll` | Visual C++ 2013 | `libcurl.dll`、`libcrypto-1_1.dll`、`libssl-1_1.dll` |
| `MSVCP140.dll`、`VCRUNTIME140.dll` | [Visual C++ v14 x86](https://aka.ms/vc14/vc_redist.x86.exe) | `projectSTS.exe`、`libcocos2d.dll` |

前三代运行库已停止支持，各版本并行安装。安装 v14 或只安装 x64 版均不能替代前三项。表中依赖来自本版程序和 DLL 的导入表。请勿从第三方站点下载散装 DLL。若提示缺少 `libcocos2d.dll` 或 `OpenAL32.dll`，先完整解压 Windows 交付目录。若提示缺少 `ucrtbased.dll` 或 `VCRUNTIME140D.dll`，检查是否误用了开发目录里的程序或 `uv.dll`。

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
- **走地图**　选择标为可前往的节点。战斗获胜后可选奖励或跳过，宝箱可领取遗物或补充一瓶药。在休息节点可以回血或删牌。
- **出牌**　看牌面费用和当前能量。点击需要敌方目标的牌后再点敌人，其他牌点击后直接尝试打出。能量不足时请换牌或结束回合。根据敌人意图决定是否留出能量防御。
- **伤害为零时**　点开战斗日志中带「+」的条目查看每段结算。负力量时轻击和星火每次施放的固定段至少有 1 点盾前伤害，护盾可完全挡住。随机追加仍可能为 0。联机请双方都更新，结算以房主版本为准。
- **继续游戏**　单机按地图检查点存档，含首领战前检查点。重新启动后从「继续游戏」回到最近保存的进度。战斗中的每次操作不会单独存档。通关或失败后本局存档会清理。
- **存档位置**　默认文件名运行时通常是 `%LOCALAPPDATA%\projectSTS\save_slot1.json`。Debug 和 Release 可能共用同一个槽位。遇到存档损坏或版本不兼容，请先保留原文件。
- **设置**　可调音量，Windows 可切换全屏或窗口。按主菜单「退出游戏」退出。
- **宝箱与遗物**　进入地图上的可达宝箱，先看遗物插画与效果，再决定领取遗物、补充一种药剂或跳过，每个宝箱只结算一次。跳过后不能回到该宝箱。地图左侧牌组下方的图标包含初始遗物和本局已领取的遗物，点图标可重看，点「返回地图」关闭详情。
- **试听与回看**　打开「设置 → 胜负演出」，选择哈耶克或莱恩利的胜、败场次。再次点同一场可重播，返回设置恢复菜单声。预览不读写冒险进度。
- **战斗与结局**　普通战斗获胜后有约两秒的庆祝动作。击败首领或冒险失败后看完整演出。想听完《破晓》或《余烬》，请停留约八秒。

第一次试玩可用这条路径确认基本功能。新游戏 → 选角 → 可达战斗节点 → 出一张牌 → 结束回合 → 胜利后处理奖励 → 返回地图 → 重新启动并继续游戏。

## 双人联机

1. Windows 和 Android 都更新到同一试玩版本，连接同一个可信局域网。一方进入「联机 → 创建房间」。推荐先用 Windows 当房主。
2. 另一方留在联机页，点击带房主地址的「加入附近房间」按钮。多间房时可点「下一间」。如果数秒后未发现，手动输入房主当前的 IPv4 地址再点「加入房间」。用手机开热点、电脑建房时，手机上填**电脑连接热点后获得的 Wi-Fi 地址**，不用填端口。Windows 热点修订版会在等待队友时显示这个地址，也可运行 `ipconfig` 核对无线网卡的 IPv4。
3. 双方各选角色并「准备」。房主点「单场战斗」可直接打一局，双方支持新协议时还可点「整章冒险」。缺少整章入口时先确认使用相同新版，准备后再开始。
4. **整章冒险**由房主从可达路线中选一条。先等队友用完药再出发。战后各领一张牌或跳过。宝箱可领遗物或补一瓶药，篝火可回血或删一张牌。双方确认后继续。首领胜利或团灭后，两席分别确认回厅。
5. **短时断线**会自动尝试恢复，保持两个进程和房主地址不变，30 秒内恢复网络。恢复时以最新快照为准。若未看到之前的操作生效，请核对手牌和库存再点。退出、超时或重启进程后需重新建房。联机不写单机档。

## 地图和背包

- **单人**　开局后点地图左侧的「背包 · 药剂」。左栏显示两种药的数量、效果和使用按钮，右栏展示已持有的遗物插画、名称和触发效果。地图上的遗物图标仍能打开大图。
- **整章冒险**　双方在同一张六层地图上看路线。金色为当前位置，青色连线通往可选节点。左侧有两名角色和各自的背包。点「我的背包」用药，点「队友背包」只查看。房主等队友用完药再点击青色节点。客端看到「等待房主确认」时请勿重复点击。
- **使用时机**　两种模式都在地图选路时用药。开局每人各一瓶，每种最多两瓶。独立单场合作与战斗中没有用药入口。宝箱中领取遗物和补药只能选一项。

| 药品 | 效果 | 快速验证 |
| --- | --- | --- |
| 疗伤药 | 恢复最多 12 点生命，满血时禁用 | 74/80 喝后为 80/80，数量减一 |
| 体力药 | 当前生命和本章上限同时加 5，满血可用 | 哈耶克从 80/80 变为 85/85，队友数值不变 |

单机起点用药在完成首个节点后保存。此后地图用药会立即更新检查点，存档失败可重试写档。0.6 可读取旧版进度，旧档缺药品数据时每种各一瓶。请先备份旧档，避免用旧程序覆盖新进度。

### 局域网连接提示

游戏使用 TCP 17853，发现使用 UDP 17854。接入点可能隔离客户端或过滤广播。发现受限时可手动加入，网络隔离时需先换到允许两端互通的网络。仅在可信网络按需放行，勿将端口映射到公网。同机双开可填 `127.0.0.1`。

[玩法与断线演示](docs/adr/060-expedition.md) · [本批实测和未验范围](docs/ai/issue-60.md)。在与下文相同的开发者命令行运行 `run_cd_tests.cmd --expedition` 可单独走六层网络回归。

## 常见问题

| 现象 | 处理 |
| --- | --- |
| 找不到 MSBuild、MSB8020 或 MSB8036 | 用 Installer 补装 VS 2022 v143 和 SDK 10.0.26100.0，重新执行预检。 |
| `cocos2d` 已存在或指向另一目录 | 用 `Get-Item .\cocos2d -Force \| Format-List LinkType,Target` 核对路径。确认环境变量和参数一致，保留原目录，必要时在新工作目录配置。 |
| 下载中断，或缺少 clipper、recast、chipmunk 等文件 | 检查网络和磁盘，在新的下载目录运行首次配置。已有仓库联接时请用干净检出目录。 |
| 提示缺少 `ucrtbased.dll`、`VCRUNTIME140D.dll` 或启动报 0xc0000135 | 试玩请检查候选包是否完整。开发机检查 C++ 工作负载和输出目录中的 DLL。不要从第三方网站下载单个 DLL。 |
| 提示无法读取游戏内容 | 0.6 在部分中文路径下会报 `cards.json: cannot open file`。先将整个运行目录复制到 `D:\STSPlay` 等全英文路径，再启动。确保程序旁有完整 `Resources`，包含四份数据和四份 Schema。检查是否曾配置 `PROJECTSTS_CONTENT_DIR` 指向其他版本。 |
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
