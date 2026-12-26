# 双人战斗玩家状态布局 · 验收记录与 AI 使用报告

2026-12-26 · M2-W3 · Refs [#21](https://github.com/CNnx686/projectSTS/issues/21) · [本分支 PR](https://github.com/CNnx686/projectSTS/pulls?q=is%3Apr+head%3Afix%2F21-coop-player-status-layout) · [台账](usage-log/issue-21-coop-player-status.md)

[修前 main](https://github.com/CNnx686/projectSTS/commit/fccf8d9fb1bb8a980b7c94054ba166b26987b44f) → [修复代码 51bbfcf](https://github.com/CNnx686/projectSTS/commit/51bbfcfeaf52067d621102827291f9e4659e3ae3)。本分支随后只补充截图和文档，PR 正文记录完整 HEAD。按测试转交的实机反馈处理表现层缺陷，保留 #21 的[物理双机终验要求](https://github.com/CNnx686/projectSTS/issues/21#issuecomment-7626950833)。

## 复现与修复

双人战斗上方为战士·哈耶克，下方为赌徒·莱恩利。第一回合打出「战意」，预期「力量 1」和两名玩家的姓名、血条、护盾、状态及底栏均可独立辨认。修前「力量 1」与下方姓名重叠，两人都有状态时下方状态框还会侵入能量和牌堆计数。

- 原布局的两个视图原点相距 113。姓名标签以中心为锚点，顶部在原点上方 68，状态框底部在原点下方 63，合计 131，超出 18。
- `BattleScene` 把身份提示对齐到回合标题，玩家原点改为屏幕中心上方 216、70。两个视图各占上下 68，原点相距 146。底栏、手牌与敌人坐标不动。本机仍在上方。原先被敌人挡住的「队友已倒下」移到身份旁，本地倒下的灰色遮罩保留，旁观提示避开敌人。
- `CombatantView::Layout::CoopPlayer` 为两名玩家分别安排姓名、血条、生命值、双盾和 240×36 的状态区。沿用排序和中文名，第三项前换行。第一版只调整外层间距，在七位数压力图中出现名称与数值断行，现按完整状态换行。单机和敌方继续用标准布局。战斗规则、协议、存档、正式数据和工程均未改。

## 实际渲染与交互

临时驱动在独立 Win32 桌面和临时用户目录运行，以 Cocos2d-x 的 `utils::captureScreen` 取帧。修前替换回基线的 BattleScene、CombatantView 和 EnemyView 对象，修后用最终 Debug 应用对象，将入口对象换为调度驱动，保留正式场景和控件。驱动未进复测包。修前 22 帧、修后 42 帧，表中为可点开的代表截图。窗口使用 1280×720 的 `SHOW_ALL` 设计分辨率，800×600 下有效内容 800×450，上下各留 75。两个方向的窗口缩放都重新取帧。

| 案例 | 1280×720 | 800×600 |
| --- | --- | --- |
| 修前双人，真实战意 | [对照](issue-21-coop-player-status/before-1280.png) | [对照](issue-21-coop-player-status/before-800.png) |
| 修后双人，真实战意 | [力量 1](issue-21-coop-player-status/spirit-1280.png) | [力量 1](issue-21-coop-player-status/spirit-800.png) |
| 两人双盾和四状态，注入 | [常规层数](issue-21-coop-player-status/full-1280.png) | [常规层数](issue-21-coop-player-status/full-800.png) |
| 两人双盾和四状态均为 1,000,000，注入 | [长数字](issue-21-coop-player-status/wide-1280.png) | [长数字](issue-21-coop-player-status/wide-800.png) |
| 单机正常开场 | [开场](issue-21-coop-player-status/solo-1280.png) | [开场](issue-21-coop-player-status/solo-800.png) |
| 单机真实战意和防御 | [力量与临时盾](issue-21-coop-player-status/solo-state-1280.png) | [力量与临时盾](issue-21-coop-player-status/solo-state-800.png) |

1. 单机用正式牌组、种子 4，点击「战意」「防御」得到力量 1、临时盾 5。比较修前后 RGB，排除战斗日志右侧会随时间淡出的滚动条，开场及出牌后画面一致。
2. 双人用同一进程内两个真实 TCP 回环会话、种子 7、正式牌组与骷髅法师。房主视角经控件点击第一回合「战意」，双方快照同步力量 1、手牌 5 → 4，日志显示打出「战意」和力量 +1。再点「打击」[选敌](issue-21-coop-player-status/target-800.png)，能量 3 → 2，敌人 44 → 30，手牌 4 → 3。收起再展开日志通过。[客机视角](issue-21-coop-player-status/guest-800.png)验证角色顺序反转，图中盾和状态来自注入。
3. 仅在隔离驱动向场景投递快照副本，覆盖两名玩家各有临时盾、持久盾、中毒、力量、脆弱、虚弱，含负力量、长数字、[本地倒下灰化](issue-21-coop-player-status/observer-800.png)与[队友倒下](issue-21-coop-player-status/ally-down-800.png)。这些用例验证显示，不证明实际战斗能达到该组合。修前与修后同场景的战意、双盾和长数字截图除左列及滚动条外逐像素一致。

## 间距

临时断言读取标签世界坐标与尺寸，血条按绘图端点换算，逐对检查姓名、血条、生命值、双盾、状态、回合及身份提示、能量、牌堆、敌方区域。正数为净距，负数表示相交。表中前两列用设计单位，最后一列为缩放后的包围框净距。

| 边界 | 修前 | 修后 | 修后 800×600 像素 |
| --- | ---: | ---: | ---: |
| 上方状态 → 下方姓名 | -18 | 10 | 6.25 |
| 下方状态 → 能量 | -7 | 9 | 5.625 |
| 下方状态 → 抽牌、弃牌、消耗 | -3.5 | 12.5 | 7.8125 |
| 身份 → 上方姓名 | 28 | 13 | 8.125 |

修后双人所查包围框的最小间距为盾到状态框的 3 个设计单位，窄窗为 1.875 像素。另扫描房主双盾四状态原图，左列任一 RGB 通道大于 86 视为前景。两处主要边界在 1280×720 各有 19 行空白，在 800×600 各有 12 行空白。两行状态文字之间分别有 6、3 行空白。字体和系统缩放变化仍需在目标机复核。

## 构建与分发复测

D 盘隔离目录使用 Cocos2d-x 3.17.2。比对上次验证清单的 5,338 个引擎输入文件以及每个配置的 41 个库和 DLL。VS 2022 Community v143、SDK 10.0.26100.0、Win32、C++17、UTF-8。复用引擎，先从没有应用目标文件的目录编译 29 个应用单元，最终改动后增量编译 BattleScene、CombatantView、EnemyView 并重新链接。用以下参数分别运行 Debug 和 Release，`SolutionDir` 为隔离工程的绝对目录。

```bat
MSBuild.exe proj.win32\projectSTS.vcxproj /t:Build /p:SolutionDir=%APP_SOLUTION_DIR% /p:BuildProjectReferences=false /p:Configuration=%CFG% /p:Platform=Win32 /p:PlatformToolset=v143 /p:WindowsTargetPlatformVersion=10.0.26100.0 /p:CL_MPCount=3 /m:1 /nr:false
```

两次配置首次构建退出码均为 0，Debug 23 条警告，Release 22 条警告。最终增量结果如下，`git diff --check` 通过。

| 配置 | 编译退出码 | 诊断 | 实机启停 |
| --- | ---: | --- | --- |
| Debug Win32 | 0 | 0 错误，1 条既有 LNK4075，SAFESEH 使编辑并继续失效 | 临时提供 Debug CRT，正常退出 0 |
| Release Win32 | 0 | 0 错误，0 警告 | 下述复测候选正常退出 0 |

- Release 候选程序 SHA-256 为 `8f3a9bbd7a75474d791f926a19fabc8aaf3ca8a133274a5ca3f09364fcb66e21`，复测 ZIP 为 `444b61d0862b7fb4f8a7e8f22d3ece6bd21307b54e2c845d76206255ca766a2a`。22 个资源逐字节比对通过，未提交程序、构建产物和用户档。
- 引擎自带的 `uv.dll` 引用调试运行库。仅在独立复测目录中换用已核验的官方 libuv v1.23.1 源码构建的 x86 Release 产物，附许可证，SHA-256 为 `01f55d8c9b08c416b79b3bb02a1da1ac262d01556672939f76db5f1b329e6698`。263 个导出名称和序号匹配。16 个 PE 无 Debug CRT 依赖。候选在仅系统 PATH 上启动，四次窗口响应正常，`WM_CLOSE` 退出 0，无遗留窗口或存档。启停测试禁用音频输出，桌面截图为空白，渲染证据单独取自引擎。
- 仍依赖正式 x86 运行库，包括 MSVCR100/110/120。未在无 VS 第二机验证，未做人工 F5、音视频验收、物理双机联机或 #21 其余全流程验收。本机回环与注入不代替双机。请测试用同版包在两台设备上从创建和加入、选角准备走到双方出牌与共同结算，保留两端日志和截图。

## AI 使用与人工复核

Codex 依据测试反馈、项目约定和现有源码定位问题，编写布局修复及隔离验证驱动，比较截图、整理构建和验证记录。采用范围限于三个 UI 文件、这些截图和 AI 留痕。临时驱动首次链接遇到私有方法符号差异，仅在测试链接命令中处理，未放宽正式类权限。未提交原始桌面截图、凭据、机器身份或私人资料。尚无人工修正或独立批准，待非作者复核本次差异及界面效果。
