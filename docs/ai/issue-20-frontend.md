# AI 使用报告与实测记录 · #20 阶段 A 前端

2026-12-17 · [Issue #20](https://github.com/CNnx686/projectSTS/issues/20) · [冻结评论](https://github.com/CNnx686/projectSTS/issues/20#issuecomment-7793295360) · [本分支 PR](https://github.com/CNnx686/projectSTS/pulls?q=is%3Apr+head%3Afeat%2F20-frontend-a-bridge) · [台账](usage-log/issue-20-frontend.md)

CNnx686 负责本项，归属 M2-W3。分支 `feat/20-frontend-a-bridge` 从 #29 合入后的 `da1992d89fc7d524e5d167df760ae19419e9768c` 创建，使用 Refs #20。[代码和工程提交](https://github.com/CNnx686/projectSTS/commit/812e360d2877afdc5c9a95d9bf571d47c16fab9b) 对应构建树 `cf95cd22dd3d93fa0e95622ae474fe44e46feb09`。后续只补这份记录和台账。

## AI 用途与人工复核

Codex 读取仓库、接口和冻结评论，生成并采用场景接入、事件转换、意图显示、工程登记及验证记录。临时控件驱动、定向测试和证据整理脚本在独立目录运行。未提交用户存档、编译产物或凭据。未改 A 内核、D 会话与协议、存档实现或内容规则。

本次由 Codex 检查真实字段、日志、截图和差异。测试驱动曾误选类型同名的卡牌并早于按钮启用时点击目标，改为按牌名标签定位、等待控件启用后重跑。淬毒用带中毒效果的毒刃触发。没有代替非作者作出人工批准。请评审人复核事件窗口替换、断线与结算、读档、文件归属及下面的证据。

## 接入与验证

单机在构造 RunState 前调用 `sts::makeBattleGameData()`。大厅持有独立真实目录，房主通过 `startBattle(seed)` 开战。使用 DefaultContentSource 的 20 个设计、两名角色、5 件遗物和四种敌人。角色防御变体使可查 ID 共 21 个。真实入口没有样例提示，发送 F2 至 F5 后未改变战斗版本、能量、盾或战斗结果。

| 场景 | 实测与边界 | 证据包内位置 |
| --- | --- | --- |
| 单机原始存档 | 空槽新游戏，选角后以哈耶克开局，种子 716567701。路线 0→1→6→11→16→21→26。领宝箱后返回菜单，用「继续游戏」读回原档。经三场战斗与奖励、篝火回复、首领战通关。结算清除自有存档。 | `proof/natural/solo/` |
| 坏档、奖励上限 | 坏档显示损坏并禁用继续，原字节保留。另开新局，在宝箱存档中将 defend、strike 的 rewardAppearCount 设为 2，走真实菜单读档和后续奖励，未再抽到这两张。路线 0→4→8→13→18→23→26 通关。 | `proof/final/solo/` |
| 真实处决 | 用默认工厂、无手套的测试牌组打守门者，HP 120→96。默认敌人最多 120 HP，严格低于 30% 时最多剩 35，无法实扣 36。专用 BattleContentSource 只替换为 132 HP 眩晕靶，角色与卡牌仍取自原内容源。真实 BattleGameData、五张处决、无遗物，触控选牌和目标后读得 132→108→84→60→36→0，实扣 24 和 36。 | `proof/execute.log`、`proof/final/execute/` |
| 本机双进程 | 127.0.0.1 端口 17853，房主建房，客端加入，两端选角准备。随机种子 3914679499 生成两只史莱姆，HP 31 和 33。哈耶克打击耗能 3→2，莱恩利星火 5→4。第 13 版房主 defend 显示 5 盾，第 8 版客端 lainly_defend 显示 4 盾。第 23 版胜利回大厅，再次开战无旧日志和动画。客端离开后房主看到断线提示并返回主菜单。双方各自的 181 字节单机档全程保持原样。 | `proof/final/host/`、`proof/final/guest/` |
| 双端比较 | 战斗 3640242167831137718 的 114 条日志按序号、版本、回合、正文和详情逐条相同。两端共同采样的 21 个版本在战斗 ID、回合、敌人 HP 和日志长度上一致。客端未单独采到第 20、21 版画面。 | 两端 `events.txt` 与 `proof/checks.txt` |
| 同次轮询的四批通知 | 测试 TCP 服务端投递指定帧。每条通知使用自己的不可变快照。第 2 版有一处飘字，第 3 版空 gap 重建为 79 HP、8 盾，旧日志和动画清零。第 4 版同一玩家 79→77 HP、8→5 盾，block_loss=3 只记一次，absorbed=3 只入详情，只有一次 −2 飘字。第 5 版仍保留有效增量。重复、错版、跨战、重绘均未再次触发。第 6 版只显示重载窗口。 | `proof/final/wire/test.log`、`01-shield8.png`、`02-shield5.png` |
| 意图、复活与触发 | 真实单机史莱姆第 5 回合为 block/−6，联机为 corrosion/+6。两种输入都显示腐蚀减 6 盾。实测首领重击 18×1 带脆弱 2。死亡和终局不再显示旧攻击。真实单机触发 thousand_blades、千刃触发、relic_poison 和 relic_ember。定向界面覆盖别名、未知事件、倒下旁观及复活 40/80 和一条复活日志。另用真实桥接固定遭遇验证 65 HP 队友胜利复活至 32。 | `proof/source.log`、`proof/final/wire/`、`regression/bridge.log` |

## 构建与复跑

在 `D:\sts-ui20-f560b17f` 独立复制 Cocos2d-x 3.17.2 及依赖。140 个跟踪文件与构建树逐字节一致。两个 XML 各有 28 个 ClCompile、41 个 ClInclude、1 个 ResourceCompile，逐项对应且没有重复。#29 已登记后端 .cpp，只补 10 个 A 头文件。核对登记后中止预编译，以完整工程从头重建。

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\amd64\MSBuild.exe" proj.win32\projectSTS.sln /t:Rebuild /p:Configuration=Debug /p:Platform=Win32 /p:PlatformToolset=v143 /p:WindowsTargetPlatformVersion=10.0.26100.0 /p:CL_MPCount=3 /m:1 /nr:false
```

- 完整方案退出 0，0 错误、240 个警告。librecast 1、libSpine 9、libcocos2d 218、客户端 12（RapidJSON C4996 共 11、LNK4075 共 1）。`cl.txt` 和 `CL.command.1.tlog.txt` 可查实际 `/std:c++17`、`/utf-8`。完整带日志参数的命令见 `build.txt`。诊断日志 `msbuild.log` 只保存在本机。
- 正常产物 `proj.win32\Debug.win32\projectSTS.exe`，2,295,808 字节，SHA-256 为 `6A5F89F69AF4807EDE6E2996B64895F89C230848008D7C8273C54D3FD5642EF5`。
- VS 2022 x86、C++17、/utf-8、/UNDEBUG，运行 `run_a_tests.cmd` 19/19，原 C/D 38/38，`StageABridgeTest.cpp` 通过，含真实 200 条事件缺口、队列失败、断线、复活。N5、N6 以注入时钟验证超时和存档隔离。命令见 `regression/run.cmd`，在基线独立副本和空输出目录运行，套件使用的测试与非 UI 源文件在本提交未变。
- 客户端实测使用独立 Windows 桌面和单独链接的测试入口，复用本次 Rebuild 的场景、视图、会话、内核适配器等对象。测试入口设置 FileUtils 可写目录、应用内静音、驱动 Cocos 触控、读取界面状态及截图。IP 由 EditBox 的 setText 写入。定向通知测试在一次实际 poll 后逐条调用场景通知处理方法，以便检查中间画面状态。双进程测试由客户端正常轮询。系统路径缺少 x86 调试运行库，仅补充测试子进程的 VS DebugCRT 和 SDK UCRT 搜索路径。
- 证据包 `D:\sts-ui20-f560b17f\issue20-ui-evidence.zip` 含 44 张截图、脚本、日志和校验清单。将包内 proof 放在独立构建根目录下，在干净输出目录执行以下命令。准备脚本使用本机 VS 2022 Community 和 SDK 路径。随机遭遇与奖励可能不同。

```powershell
Set-Location proof
python prepare.py final
python launch.py final execute
python launch.py final wire
python launch.py final solo
python launch.py final coop
python natural.py
python summarize.py natural
```

## 待验收

本机双开只覆盖软件回环。两台物理设备同版客户端终验、B 正式 JSON 接入和人工评审仍待完成。未单独对未经测试入口改装的 EXE 手工操作，也未在界面层等待真实网络超时。铁壁首回合清盾、随机伤害分段和两种防御数值沿用当前内核与内容源，最终口径由规则负责人和 A/B 确认。
