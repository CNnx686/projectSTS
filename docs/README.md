# 向尽头 · 运行与操作

[仓库首页](../README.md)　·　[设计与实现](项目设计与实现报告.md)　·　[加分项与测试](加分项与测试报告.md)　·　[AI 使用说明](AI使用说明.md)

**同济大学 2026 年《程序设计范式》期末项目　/　选题三　/　0.6**

《向尽头》是一款横屏回合制卡牌冒险游戏。选择哈耶克或莱恩利，在六层地图上规划路线，调整牌组，利用遗物和药剂挑战守门者。Windows 电脑与 Android 手机可在同一局域网里合作。

| 想体验什么 | 从哪里开始 | 一局结束的标志 |
|---|---|---|
| 一人探索 | 新游戏 → 选角，或继续游戏 | 击败首领或角色倒下。关卡之间可以从本机检查点继续 |
| 双人单场合作 | 联机 → 各自选角并准备 → 房主选「单场战斗」 | 一场结束即回大厅，不进入地图 |
| 两人完整冒险 | 联机 → 各自选角并准备 → 房主选「整章冒险」 | 共走六层。战后各选奖励，击败首领或全队倒下后，双方确认回厅 |

**第一次试玩建议选整章冒险。** 两人都选哈耶克，只让一人喝体力药。查看双方背包和下一战的生命上限，一人应为 85，另一人仍为 80。遇到宝箱时，两人还可以分别选择遗物和药品。

## 选择启动方式

通过 GitHub 下载的是源码、资源和文档。首次运行请按 [Windows 构建](#windows-build)或 [Android 构建](#android-build)操作。若已取得 0.6 课程包，解压后可直接运行下表中的程序，无需另装引擎。下表路径相对于课程包根目录。

| 平台 | 打开哪个文件 | 启动条件 |
|---|---|---|
| Windows | `可执行文件/Windows/projectSTS.exe` | 先把整个 `Windows` 文件夹复制到 `D:\STSPlay` 等全英文可写短路径，保留 DLL 和 `Resources`，再双击运行 |
| Android | `可执行文件/Android/ProjectSTS-Android-arm64-0.6.apk` | 在 Android 8.0 以上（含 8.0）的 ARM64 设备安装调试签名试玩版。横屏操作。签名冲突时先保留原应用和存档 |

**首次运行 Windows 版**　请保留整个 Windows 目录。若提示缺少 DLL，按[运行库对照表](#win-runtime)查找。“继续游戏”始终显示，只有存档能成功恢复时才可点击。没有存档会提示开始新冒险，损坏和版本不兼容分别提示原因。

**准备双人试玩**　直接阅读[局域网联机](#lan-play)。**从源码构建**　跳到 [Windows](#windows-build) 或 [Android](#android-build)。**复核测试**　查看[独立测试](#test-local)。

| 评阅内容 | 去哪里看 |
|---|---|
| 游戏规则、对象交互、C++ 特性、资源许可 | [项目设计与实现报告](项目设计与实现报告.md) |
| 选做功能、平台支持、回归统计、失败与边界用例 | [加分项与测试报告](加分项与测试报告.md) |
| AI 参与范围、修正依据、测试与技术复盘 | [AI 使用说明](AI使用说明.md) |

<a id="specs"></a>

## 规则与设计

本文对应《向尽头》0.6。程序对应 `3acfc4b`，修复已由 PR #63 合入主干 `88330ce`。游戏规则沿用 v1.32。[整章联机](项目设计与实现报告.md#chapter06)说明两人如何同步进度。[选题三核查表](加分项与测试报告.md#bonus-options)按课程要求列出演示和验证方法。历史截图和实测结果按原版本标注。

**看图了解项目**　从[读图索引](项目设计与实现报告.md#figures)进入。介绍代码时可先讲[系统架构](项目设计与实现报告.md#fig-system)和[战斗对象](项目设计与实现报告.md#fig-objects)。演示双人合作时可对照[发现与入房](项目设计与实现报告.md#fig-network)、[整章选路](项目设计与实现报告.md#fig-expedition)和[断线恢复](项目设计与实现报告.md#fig-reconnect)。

**离线阅读**　保留仓库目录结构，用支持 Markdown 表格和本地图片的编辑器打开 `docs/README.md`。文件链接直接指向仓库中的源码、示例和插图。预览器若不支持自定义锚点，可按章节标题检索。复核提交历史需要完整克隆。

**核对战斗规则**　先看[战意、破防与重斩](规则说明.md#first-hit)，再看[三件遗物的触发顺序](加分项与测试报告.md#three-relics)。联机时一人倒下，另一人仍可继续战斗，详见[双人合作](规则说明.md#rule-16)。

| 文档 | 适合查阅的内容 | 实现与验证 |
|---|---|---|
| [规则说明](规则说明.md) | 回合顺序、伤害与护盾、角色、牌表、联机和边界用例 | [战斗内核](项目设计与实现报告.md#design-core) · [负力量实测](加分项与测试报告.md#damage-case) |
| [地图设计](地图设计.md) | 27 个节点如何编号、生成和连线，怎样抽取战后奖励 | [冒险与存档](项目设计与实现报告.md#design-save) · [整局实验](项目设计与实现报告.md#design-journey) |
| [数据格式](数据格式.md) | 卡牌、角色、敌人、遗物的 JSON 字段、校验和扩展方式 | [内容加载](项目设计与实现报告.md#design-data) · [卡牌字段约束](../Resources/cards.schema.json) |
| [架构约定](架构约定.md) | 四个模块的职责、接口边界、状态和事件由谁管理 | [类设计与接口](项目设计与实现报告.md#objects) · [模块集成](项目设计与实现报告.md#integration) |

## 单人冒险

1. 选择「新游戏」并确认角色。新开局会清理旧进度，有保留需求时先退出并备份存档。
2. 在地图上点可前往的节点。每次沿一条连线前进，战后选牌或跳过，宝箱与休息节点均有独立操作。
3. 看敌人头上的意图，检查手牌左上角的费用。需指定目标时先点牌、再点敌人。再次点选可取消，电脑还支持右键或 Esc。其余牌直接尝试打出。
4. 点「结束回合」推进。异常伤害可展开右侧日志中带「+」的行。冒险胜负结算后可返回菜单。在「设置 → 胜负演出」可以单独预览结局。
5. 退出后用「继续游戏」恢复地图检查点。Windows 存档通常位于 `%LOCALAPPDATA%\projectSTS\save_slot1.json`。战斗中途没有逐步存档，设备间不共享进度。

<a id="bag06"></a>

### 背包在哪里，药品什么时候用

在地图左侧点「背包 · 药剂」。联机整章点「我的背包」，「队友背包」只能查看。药瓶在左，已持有的遗物和效果在右。遗物按条件自动触发，药品由本人在**选路时**决定是否使用。进入战斗、宝箱或篝火后，先完成当前节点再用药。

![整章背包的药品数量、作用与遗物说明](插图/06-pack.png)

| 操作 | 立刻能看到的结果 | 容易误判的情况 |
|---|---|---|
| 满血的哈耶克用一瓶体力药 | 80/80 → 85/85，本章生命上限和当前生命各加 5 | 进战和续档保留加成，开始新局重新计算 |
| 受伤后用一瓶疗伤药 | 最多回复 12 点。74/85 → 85/85 | 满血不能用，空瓶不能再扣 |
| 在宝箱补一瓶 | 每种开局一瓶，最多持有两瓶 | 领遗物、补一种药、跳过只能选一个。整章两人分开选 |

![单人宝箱的遗物与药剂选择](插图/06-chest.png)

**何时能退出。** 单机起点可以用药，完成首个节点后才产生检查点。此后在地图用药就会更新存档。旧版合法进度缺药剂字段时各给一瓶，读取新版档不会反复补发。升级前先备份，回退要配套恢复旧档。整章合作靠房主保留本局状态，无法关掉游戏后通过「继续游戏」恢复房间。

<a id="first-battle"></a>

## 第一场战斗　先看意图，再决定花掉哪一点能量

第一次推荐哈耶克。他有 80 点生命、3 点能量和 10 张起始牌。老练手套让本场第一张攻击牌伤害翻倍。若同时抽到战意、破防和重斩，可先打两张零费技能，把翻倍留给重斩。莱恩利有 65 点生命和 9 张起始牌，每个个人回合在 3 点基础能量外再获得 0 至 2 点，适合练习技能连锁。

![第一手牌。先读上方的敌方意图，再读左下角能量和手牌费用](插图/solo-1280.png)

1. **从地图找到第一场普通战。** 起点连到五个节点，四个是战斗，一个是宝箱。第一行普通战可能遇到两只史莱姆，也可能是骷髅法师。不要在这里反复重开找岩甲兽。
2. **试一次选靶和取消。** 选一张能量足够的攻击牌。目标高亮时，手牌和能量还没变化。再次点原牌取消，再选中它，点一个活着的敌人。核对日志中的牌名、目标和费用。
3. **双史莱姆的处理。** 每只都预告 3 × 2 时，若两只都存活并照常行动，总共会打 12 点。若起手有重斩和防御，先用重斩的 24 点伤害击倒一只，再花最后 1 点能量获得 5 点盾。另一只先打掉 3 点盾，第二段打掉剩下 2 点盾和 1 点生命。无其他效果时，生命从 80 变为 79。
4. **骷髅法师的处理。** 若本轮预告削弱力量，单纯叠临时盾不能防住这个状态。先用高伤害牌，下一轮再按实际力量检查伤害。没有抽到示例牌时，可照敌方预告安排本轮攻防。
5. **胜利后选一张牌或跳过。** 回到地图，核对当前生命和牌组张数。先完成一次节点再退出，重新启动后选择「继续游戏」，应回到地图检查点。若要观察删牌，进入休息点并确保牌组超过五张。

### 电脑与手机操作对照

| 要做的事 | Windows | Android | 观察位置 |
|---|---|---|---|
| 查看路线 | 鼠标移到节点 | 长按节点后松开 | 路线提示，不推进地图 |
| 查看牌面 | 悬停手牌 | 长按手牌 | 放大内容，能量不变 |
| 对敌出牌 | 单击卡牌，再单击目标 | 轻点卡牌，再轻点目标 | 手牌减少，日志出现确认结果 |
| 取消选靶 | 再点原牌、右键或 Esc | 再点原牌或返回键 | 高亮消失，手牌保留 |
| 查看数字来源 | 点击日志中带「+」的行 | 轻点同一行 | 查看扣盾、生命变化和修正来源 |
| 查看遗物 | 点击地图左栏图标 | 轻点图标 | 读效果后返回地图，位置不变 |
| 试听胜负演出 | 设置 → 胜负演出 | 同一入口 | 两角色共四场，可重播，不清除进度 |

<a id="lan-play"></a>

## 两人如何联机

1. 双方使用同版 0.6 程序，连入允许设备互访的可信局域网。手机开热点时，让电脑接入该热点，两端都停留在游戏前台。
2. 电脑进入「联机 → 创建房间」。手机打开联机页，等几秒，点带有电脑地址的「加入附近房间」。有多个房间时可切换。
3. 搜不到时，手机手动输入**电脑在该热点上获得的 Wi-Fi IPv4**，点「加入房间」。查看电脑房间显示的地址或运行 `ipconfig` 核对无线网卡。不填端口，勿填手机自己的地址或虚拟网卡地址。`127.0.0.1` 只适合同机两窗口测试。
4. 双方各选角色并准备。更换角色先取消准备。房主选「整章冒险」或「单场战斗」。若只有单场入口，先检查两端版本。
5. 整章地图上金色是当前位置，青色连线指向下一步。**房主先等队友用完药，再点一个可达节点。** 普通战和精英战后各自选牌或跳过。宝箱、篝火各选一次，先完成的一方等待另一方。
6. 首领胜利或全队倒下时，两人分别确认回厅。想再玩一局，重新准备即可。联机不会覆盖两人的单机进度。

![双人整章地图，左侧查看两席背包，右侧沿可达路线推进](插图/06-map.png)

[早期单场大厅取证图](插图/07-ready.png)用于对照旧版选角与准备状态。0.6 版房主可选择单场或整章。

**中途断网怎么办。** 看到「连接中断 · 进度已暂停」后，保留两个游戏进程和房主原地址，在 30 秒内恢复网络。等自动重连后先看当前节点、库存或当前回合。上次操作可能已被房主接受，请先核对再决定是否重试。主动离房、进程退出或等待超时需重新建房。[跨端实测与断网复验](加分项与测试报告.md#bonus-demo)

| 现场现象 | 怎样判断 |
|---|---|
| 两人选择同一角色 | 允许。以席位和行动提示分辨各自操作 |
| 同一敌人血量高于单机 | 合作按基础生命的 1.8 倍向上取整。17 血史莱姆变成 31 血 |
| 轮到队友时自己不能出牌 | 等队友结束其个人回合，存活玩家均结束后才轮到敌人 |
| 双方本轮失血不同 | 攻击逐段结算到各自的盾和生命。比较同一席位在两台设备上的数值 |
| 一人先倒下 | 倒下者旁观，队友获胜时按本章生命上限的一半向下取整复活，至少 1 点。整章带着这个生命值继续 |

<a id="windows-build"></a>

## 从源码运行 Windows 版

| 依赖 | 使用版本 |
|---|---|
| Windows 与开发工具 | Windows x64，Git for Windows，Windows PowerShell 5.1，首次准备需要联网 |
| Visual Studio | 2022，已测 17.14，选择「使用 C++ 的桌面开发」，安装 MSVC v143 x86/x64 构建工具 |
| Windows SDK | 10.0.26100.0，包含 x86 库与资源编译器 |
| 引擎 | [Cocos2d-x 3.17.2](https://github.com/cocos2d/cocos2d-x/tree/1528ea01d2749b4ef65e97f79cffa6135fe13c4d) 与 [v3-deps-158](https://github.com/cocos2d/cocos2d-x-3rd-party-libs-bin/tree/793062ed3c0996e9c14c57b14ce338a029b4aa20)，脚本固定具体提交 |
| 目标 | Debug / Win32，C++17，`/utf-8`。x64 系统也要选择 Win32 游戏目标 |

**准备源码目录。** 下面的示例使用 `D:\projectSTS`。首次使用可执行 `git clone https://github.com/CNnx686/projectSTS.git D:\projectSTS`，已有完整仓库可直接进入根目录。确认该目录中包含 `setup_env.ps1`、`Classes` 和 `Resources`。建议使用无空格的英文短路径。

首次准备引擎需要 Git for Windows 和网络。确认 `git --version` 可用，并把 `D:\sts-sdk` 换成尚不存在的目录。已有完整引擎时直接使用下方 `-EnginePath` 命令。

```powershell

Set-Location D:\projectSTS
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup_env.ps1 -FetchEngine D:\sts-sdk
```

[环境脚本](../setup_env.ps1)准备专用引擎、配置工具集、建立 `cocos2d` 目录联接并构建 Debug。保留 `D:\sts-sdk\engine`。出现编译成功提示后，在同一目录运行：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup_env.ps1 -LaunchOnly
```

也可打开 `proj.win32\projectSTS.sln`，将 `projectSTS` 设为启动项目，选择 Debug / Win32，按 F5。要跑四套无窗口回归，在 VS 2022 的 **x86 Native Tools Command Prompt** 里进入工程根目录，运行 `run_tests.cmd`。详见[测试报告](加分项与测试报告.md#bonus-top)。

### 已有引擎或需要 Release

先看引擎根目录下能否同时找到 `cocos\cocos2d.h`、`external\config.json` 和对应的预编译库。已有完整引擎时，以下命令替代首次下载步骤。将路径改成自己实际使用的目录。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup_env.ps1 -EnginePath D:\sts-sdk\engine -CheckOnly
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup_env.ps1 -EnginePath D:\sts-sdk\engine
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup_env.ps1 -Configuration Release
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup_env.ps1 -Configuration Release -LaunchOnly
```

| 目录 | 适用场景 | 核对方式 |
|---|---|---|
| `proj.win32\Debug.win32` | VS 断点调试 | 确认启动项目为 projectSTS，检查资源复制结果 |
| `proj.win32\Release.win32` | 开发机上验证优化构建 | 原装引擎的 uv.dll 仍可能需要调试运行库 |
| `可执行文件/Windows` | 直接试玩 | 课程包随附正式运行库版 `uv.dll`，无需复制本机 SDK 的同名文件 |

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

<a id="android-build"></a>

## 从源码运行 Android 版

在 Windows 上安装 Python 3.10+、JDK 21、Gradle 8.13、Android SDK Platform 36、Build-Tools 35.0.0、Platform-Tools、NDK 27.3.13750724 和 CMake 3.22.1。工程采用 AGP 8.11.1，目标 API 35，最低 API 26。把示例路径替换成本机安装位置。在工程根目录执行下列命令，首次准备 Android 引擎时请使用不存在的新目录。

```powershell
Set-Location D:\projectSTS
$env:JAVA_HOME = 'D:\Android\Jdk21'
$env:ANDROID_HOME = 'D:\Android\Sdk'
$env:Path = "$env:JAVA_HOME\bin;D:\Android\Tools\gradle-8.13\bin;$env:ANDROID_HOME\platform-tools;$env:Path"
.\tools\prepare_engine.ps1 -Destination D:\STS-Android-SDK
$env:COCOS2DX_ROOT = 'D:\STS-Android-SDK\engine'
.\proj.android\build_android.ps1
$apk = 'proj.android/out/arm64-v8a/projectSTS-arm64-v8a-debug.apk'
python -X utf8 proj.android/check_apk.py $apk arm64-v8a
```

已有含 Android 库的完整引擎时，跳过下载并将 `COCOS2DX_ROOT` 指向该目录。第一次运行会下载插件并编译原生库。

已有 APK 时直接在手机上打开安装。熟悉 ADB 的同学也可在上一步的 PowerShell 中执行以下命令，将 SERIAL 替换为已授权设备的序列号。先确认列表包含 `arm64-v8a`。同签名的旧试玩版可覆盖安装，避免丢失本地进度。

```powershell
adb devices
adb -s SERIAL shell getprop ro.product.cpu.abilist
adb -s SERIAL install -r $apk
adb -s SERIAL shell am start -n com.cnnx686.projectsts.debug/com.cnnx686.projectsts.GameActivity
```

打开后先试长按看牌、松手、点选和取消，再切换到后台并返回。若只想听结局，进入设置播放四个场次。联机期间请让游戏保持在前台。

<a id="test-local"></a>

## 独立测试

在 **x86 Native Tools Command Prompt for VS 2022** 中进入工程副本。先完成上方的 Windows 引擎准备，或设置 `COCOS2DX_ROOT` 指向带有 RapidJSON 头文件的完整引擎。

```bat
cd /d D:\projectSTS
call run_tests.cmd
echo %ERRORLEVEL%
```

完整通过时能看到 `[PASS] All four suites passed.` 和退出码 0。统计含 19 个内核程序、49 个流程与网络用例、16 个内容分组、12 个集成分组。配套实验位于 [docs/examples](examples/)，不会加入游戏工程。[路线枚举](加分项与测试报告.md#bonus-routes)、[固定手牌](项目设计与实现报告.md#design-trace)和[整局胜败对照](项目设计与实现报告.md#design-journey)分别提供独立命令，不计入 96 项。

`PROJECTSTS_CONTENT_DIR` 用于测试时指定独立的内容目录。[互通脚本](../tests/coop_interop.py)在临时副本中设置并恢复它。日常运行无需设置，复测正式数据前请检查是否残留了实验路径。

**另测整章与发现。** 在源码根目录的同一开发命令行运行 `call run_cd_tests.cmd --expedition`。输出中的 `Logs:` 会给出本轮临时目录。切换到该目录，运行 `cd_tests.exe --discovery`。后者需要本机允许局域网 UDP 收发。两项均单列，详见[扩展复验](加分项与测试报告.md#net06)。

<a id="verify-package"></a>

### 如何核对已有课程包或另行制包

以下命令仅适用于另行取得的 0.6 课程包。在含有 `可执行文件`、`项目文档`、`源代码` 的解压根目录运行。使用仓库自行构建时，请按[平台构建说明](#windows-build)及[候选包制作与验证](issue-37-enemy-content-id.md)操作。运行文件的用途见[资源与依赖](项目设计与实现报告.md#rights)。原验包环境为 Python 3.13.5、Pillow 11.3.0 和 pefile 2024.8.26。

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\可执行文件\Windows\projectSTS.exe'
Get-FileHash -Algorithm SHA256 -LiteralPath '.\可执行文件\Android\ProjectSTS-Android-arm64-0.6.apk'
python -X utf8 .\源代码\proj.android\check_apk.py .\可执行文件\Android\ProjectSTS-Android-arm64-0.6.apk arm64-v8a
```

比对[校验值和验证范围](加分项与测试报告.md#delivery-check)。APK 检查只依赖 Python 标准库。要从本机新编译的 Windows Release 目录制包，可在 **PowerShell** 额外执行以下步骤。将 `$game` 指向完成构建的源码副本，保留引擎原始的 `uv.dll`。将 `$uv` 指向解压出来的 Windows 文件夹，脚本只从那里读取已核验的 `uv.dll` 及其许可。

```powershell
$game = 'D:\projectSTS'
$uv = (Resolve-Path -LiteralPath '.\可执行文件\Windows').Path
$target = Join-Path $env:TEMP ('STS-' + [guid]::NewGuid().ToString('N'))
python -m pip install Pillow==11.3.0 pefile==2024.8.26
python -X utf8 "$game\tools\package_release.py" --candidate $target --uv-dir $uv
python -X utf8 "$game\tools\package_release.py" --candidate $target --verify-only
```

原始输出、正式库来源和新包必须分开，目标文件夹由脚本创建。若出现资源多余或缺失，先确认构建目录没有混入其他版本文件。独立复跑历史协议互通需要完整 Git 历史，见[历史核验](项目设计与实现报告.md#git-replay)。

## 遇到问题先检查什么

| 现象 | 排查方法 |
|---|---|
| 找不到 Win32 或 v143 | 确认打开了指定解决方案，检查 VS 安装器中的 x86 工具和 SDK |
| 缺少 `MSVCR100.dll`、`MSVCR110.dll`、`MSVCR120.dll`、`MSVCP140.dll` 或 `VCRUNTIME140.dll` | 对照[运行库表](#win-runtime)修复相应年份的 x86 组件，再尝试启动 |
| 缺少 `ucrtbased.dll` 或 `VCRUNTIME140D.dll` | 试玩时换用完整候选包，开发时通过脚本启动。不要从不明站点下载单个 DLL |
| 继续游戏不可用 | 检查是否已有地图检查点。坏档先备份，避免直接新开局 |
| 打出攻击牌显示 0 | 展开日志，区分全格挡、随机追加为 0 和状态修正。见[伤害算例](项目设计与实现报告.md#rules) |
| 搜不到房间 | 房主须正在等待加入。附近发现使用 UDP 17854，部分热点会限制广播。可改用手动地址。手动成功只证明连接可用 |
| 输入地址后无法入房 | 核对房主当前网卡与 TCP 17853，检查客户端隔离及专用网络中游戏的通信权限 |
| 地图不能点或不能用药 | 看是否为客端、是否处在等待确认或重连状态。先关闭背包，队友背包只读。单场战斗没有地图背包 |
| 单机或联机提示 `cards.json: cannot open file` | 0.6 在部分 Windows 中文路径下无法读取配置。把包含程序、DLL 与 `Resources` 的整个目录复制到 `D:\STSPlay` 等全英文路径。再检查四份数据、四份 Schema 和 `PROJECTSTS_CONTENT_DIR` 指向的目录 |
| Android 更新失败或打不开 | 先查 CPU 架构、系统版本和签名。原地更新失败请保留旧版及存档 |
| 手动准备引擎后仍在使用别的目录 | 对照 `Get-Item .\cocos2d -Force` 的 Target、引擎环境变量与命令行参数 |
| 出牌后弃牌数增加 | 普通牌结算后入弃牌堆，洗牌时可抽回。已打出的能力牌本场进入消耗堆 |
