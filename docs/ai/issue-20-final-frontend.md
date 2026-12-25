# AI 使用报告与 Win32 复验 · #36 前端

2026-12-25 · M2-W3 · [PR #36](https://github.com/CNnx686/projectSTS/pull/36) · Refs #20 · Refs #21

## 范围和版本

- 负责人 CNnx686。[联调分工和冻结规则](https://github.com/CNnx686/projectSTS/issues/20#issuecomment-8059436346)与[选角、回图的验收标准](https://github.com/CNnx686/projectSTS/issues/21#issuecomment-7642757642)继续适用。按负责人指定，前端独占 PR #36 工作分支，接续[后端报告](issue-20-final-integration.md)。
- `main@80068157f01147b8ff1fd5cce9afb64076c23d1f` → 后端交接 `4dfb2161e682568f0a77c4bf4fe574f4cac8cb42` → `10becd24cfbf12046437755db34cb5330670c68b` → [代码提交 dce2e56](https://github.com/CNnx686/projectSTS/commit/dce2e569865b675fafd3b301f0abb8fdf34b617c)，树 `82218aa41057b975249326c0bd873613ef389caf`。证据按最后一个代码提交归档。其后只有本报告和[台账](usage-log/issue-20-final-frontend.md)。可用 `git diff --exit-code dce2e56 HEAD -- Classes Resources proj.win32 tests run_a_tests.cmd run_b_tests.cmd` 核对。
- Codex 用于读取约定、复现、修改场景、构建、编写临时驱动、核对日志和整理记录。本轮只采用 `Classes/Scenes/` 下的界面和前端会话改动。后端、A/B 目录、正式数据、工程、套件与公共 SDK 均保持不变。未使用真实存档。尚无人工核验或批准，需由非作者独立复查。

## 修改与来源

只读对照 [dev-partB 的增量](https://github.com/CNnx686/projectSTS/compare/64d366cb...f3de36fe)。未整枝合入、重放提交或改动来源分支。

| 来源 | 采用及调整 |
| --- | --- |
| 6f717aa、395d5db | 采纳内容源异常保护与房间空指针拦截。主菜单区分配置加载错误与坏档，选角和大厅共用带详情及返回按钮的错误页，禁止在加载失败时进入房间。保留真实工厂和恢复状态，未生成备用目录。 |
| 85c5a97、e9feea4 | 接纳开局顺序。新会话使用预览的同一份目录，成功启动并建好地图才清正式槽，清理失败留在选角。未沿用直接改选角会话的做法。`Director::replaceScene` 为排队操作，清槽在地图构造成功之后、排队之前。未增加崩溃恢复事务。 |
| ba4d6e9、443af21、bca91e8 | 保留战斗输入缺失、节点创建抛异常时的重试。清理部分宝箱遮罩，沿用已经进入的节点阶段。场景工厂空返回与异常均走可重试反馈，联机战斗创建失败走已有离房返回路径。未移植测试脚本和他人的 AI 台账。 |
| #21 选角与奖励 | 哈耶克用实际牌组中的 `battle_spirit → break_guard → heavy_slash`，莱恩利用 `light_strike → spark`。缺牌或费用不足时只列实际样例。名费、生命、牌数、遗物和技能连锁取自目录。用分行标签与条件顺序取代可能残留旧概率的说明。奖励提交锁持续生效，另设切图锁，失败只释放切图锁。 |

## 隔离构建与回归

本机证据根目录为 `D:\sts36-fe-ec9f`，以下相对路径均从该目录起算。首轮 Windows `tar.exe` 跳过中文文件，改用 Python `tarfile` 读取 `git archive --format=tar` 后核对全部 165 个 Git 对象（按 `.gitattributes` 还原文本换行）。首轮 `10becd2` Debug Rebuild 退出 1，250 警告，11 条错误，涉及奖励按钮声明和 MSVC 嵌套回调的 const 捕获。`dce2e56` 补 `ui/UIButton.h`，改为按值捕获会话，随后从新的 `final-code.tar` 导出并重验。`Debug-10becd2/` 保存首次失败，`final-code.txt`、`final-source.tsv` 保存修正后提交、路径、哈希与 Git 对象。

原件为 D 盘 `projectSTS-dependencies\cocos2d-x-cocos2d-x-3.17.2`。`robocopy /E /COPY:DAT /DCOPY:T /XJ` 到 `tree\cocos2d` 共 6,004 文件。重建会改写副本的 `.obj`，首轮按所有文件比对在 `Animation.obj` 处遇到这个差异。排除 `Debug.win32` 和 `Release.win32` 下 666 个已有构建输出后，5,338 个输入 SHA-256 全部一致。见 `engine-copy.log`、`sdk-inputs.tsv`、`sdk-output-exclusions.txt`。

VS 2022 Community x86，v143，SDK 10.0.26100.0，`final.ps1` 在 `tree` 下依次以 `Debug`、`Release` 执行，附加 `/flp` 诊断、警告和错误日志。

```bat
MSBuild.exe proj.win32\projectSTS.sln /t:Rebuild /p:Configuration=%CFG% /p:Platform=Win32 /p:PlatformToolset=v143 /p:WindowsTargetPlatformVersion=10.0.26100.0 /p:CL_MPCount=3 /m:1 /nr:false
MSBuild.exe proj.win32\projectSTS.vcxproj /p:SolutionDir=D:\sts36-fe-ec9f\tree\proj.win32\ /p:Configuration=%CFG% /p:Platform=Win32 /p:PlatformToolset=v143 /p:WindowsTargetPlatformVersion=10.0.26100.0 -getProperty:PlatformToolset,WindowsTargetPlatformVersion,LocalDebuggerWorkingDirectory,OutDir
```

### 构建结果

| Win32 配置 | 退出码 / 警告 / 错误 | 用时 | EXE 字节数与 SHA-256 |
| --- | --- | --- | --- |
| Debug | 0 / 251 / 0 | 604 秒 | 2,565,120 · `e568f1c59fe156a4478031d2b76c2a98e2813156cd95a1e32985e3e93250c2d3` |
| Release | 0 / 2279 / 0 | 693 秒 | 689,664 · `551428faee9c66ac2ad480da44ddf21f46d44e6a5d72e2f8310f036e9be850c5` |

两配置 `Classes` 自有源码 0 警告。Release 含 2,128 条 SDK C4251、Spine `PathConstraint.c` 的 C4723 潜在除零及既有库链接警告。Debug 含 130 条缺第三方 PDB 的 LNK4099。按 MSBuild 汇总计数，模板诊断续行不重复计算。分别见 `Debug/`、`Release/` 下的 `build.txt`、`console.txt`、`warnings.log`、`errors.log` 和 `msbuild.log`。

`python package.py Debug` 与 `python package.py Release` 核验工程及 filters 各 29 项编译源、42 项头文件，所有 29 条应用编译命令均含 `/utf-8` 和 C++17。#35 的 `LocalDebuggerWorkingDirectory` 和 `OutDir` 分别解析到 `tree/proj.win32/Debug.win32/`、`tree/proj.win32/Release.win32/`。各输出目录含 `projectSTS.exe` 及相邻 `Resources/`。其中 cards、characters、enemies、relics 的 JSON 和各自 Schema 均与构建输入逐字节相同，两配置共 16/16。逐项路径和哈希见 `checks.txt`、`package.csv`、`CL.command.txt`、`cwd.json`。构建后 `verify-final.txt` 复核 5,338 对 SDK 输入与 165 个源树文件，差异 0。

### 无引擎测试

[上轮的 MSVC 命令与输入清单](issue-20-final-integration.md)继续适用。本次 `regression/test.cmd` 调用 `vcvars32.bat`、`run_a_tests.cmd`、`run_b_tests.cmd`，`cl /nologo /std:c++17 /EHsc /utf-8 /W4 /UNDEBUG /IClasses /Icocos2d\external` 编译共用对象，分别链接独立桥接、C/D 和 `Ws2_32.lib`。指定 `PROJECTSTS_CONTENT_DIR` 指向 `tree\Resources`。编译使用首轮归档，后续仅改两个未参与无引擎套件的场景文件。修正后执行 `python regression/replay.py dce2e56`，以空目录复跑同一批二进制。

| 日志（regression/） | 初次 | dce2e56 复跑 |
| --- | --- | --- |
| A.log | 19/19 | 19/19 |
| B.log | 16/16 | 16/16 |
| CD.log | 48/48 | 48/48 |
| Stage.log | 7/7 | 7/7 |

四套均退出 0。共用对象和测试编译日志出现 22 条 SDK C4996。`results.txt` 与 `replay-dce2e56.log` 列出退出码，后者包含 22 个测试程序的 SHA-256。GCC 结果沿用后端报告，本轮没有重新运行。

## 场景、存档与双进程

`ui/` 是独立桌面的临时验证目录。`stage.py` 复制本次 Debug 的原装 DLL、导入库和资源。`Driver.cpp` 替换 AppDelegate 入口，`ui/inputs.tsv` 记录其余对象的 SHA-256。`client-probe.exe` 复用正式场景对象，设置独立 FileUtils 可写目录和静音，通过 Cocos 触控与 `captureScreen` 取证。`fault-probe.exe` 另编三个临时场景副本，在开局前、地图工厂、首次开战后注入故障，统计建图及奖励写档调用。未改后端实现。测试入口通过临时头文件观察状态和重复调用回调。初次链接时 MSVC 区分公有和私有方法符号，已在测试头中保留原方法访问级别并加转调。正式项目无测试开关。

在 `ui` 目录执行 `python cases.py`、`python partial-launch.py bin partial`、`python extra-launch.py bin custom`、`python extra-launch.py bin remove`、`python verify.py`。`ui/verify.log` 验证了 17 份最终场景进程日志和 64 张非单色截图。下表路径相对 `ui/bin/`，各目录的 `test.log` 记录输入、断言和截图。联机进程结束后按测试名、角色和时间归档，日志内保留移动前的 `host/` 和 `guest/` 路径。

| 场景与条件 | 结果和本机证据 |
| --- | --- |
| 默认和窄窗口 | `preview/preview.png`、`narrow/narrow.png`。1280×720 和 800×600，战意 0 费 → 破防 0 费 → 重斩 2 费，标题含抽牌前提。生命、张数、老练手套、星空扑克牌和技能自动判定连锁 60%、最多追加 3 次均完整可见。 |
| 修改 JSON 的隔离目录 | `zero/zero.png` 只将概率和上限置零，旧描述未改，界面显示技能无连锁。`fraction/fraction.png` 显示 0.4%、上限 1 和重斩改 3 费。`partial/partial.png` 从战士牌组移除破防，显示实际打击、防御和战意，无三张连招承诺。初版驱动错误要求降级后仍展示重斩，改为断言牌组中前三个不同 ID 后复跑通过。 |
| 缺 Schema | 显式目录去掉 `cards.schema.json`，主菜单禁用继续并提示内容错误。选角和大厅给出文件详情，可回主菜单退出。旧槽字节保持，空房间目录遭拒。见 `broken/01-main.png` 至 `03-lobby.png`。 |
| 新局失败 | 独立槽含尾随空白，185 字节。实传无效角色，注入开局异常、建图空返回、建图异常，另用 `CreateFileA` 的 `FILE_SHARE_READ` 实际阻止删除。5 次均解锁，`fc.exe /b` 退出 0，SHA-256 均为 `703e43d4ce0d7b2058f82c2c57b275b520be31b689a7667b4397657137145311`。新会话均恢复节点 21、生命 54、10 张牌、defend 次数 2。`mapfail/01-null.png` 至 `03-locked.png`。 |
| 正常清槽、节点重试和继续 | 解除占用后正常清槽，重复开局只排队一次。开战后模拟场景故障，重试同一节点，连续结束回合首次落败，回主菜单无旧档。`mapfail/04-retry-node.png`、`05-lost.png`。继续游戏建图空返回或抛异常后仍可重试，两次 `fc /b` 均退出 0，重试恢复原节点。`continue/02-continue.png`。 |
| 奖励一次提交 | 种子 42，注入首战胜利，真实 `RunState` 和 `SaveManager`。选牌按空返回、异常、成功，跳过按异常、空返回、成功。各交替重复点击奖励与跳过 4 轮，排队后同帧再调用回图两次。各仅建图 3 次、成功排队 1 次、写档 1 次。奖励计数、字节和修改时间在重试时不变。`pick/`、`skip/` 的 `01-retry.png` 和 `02-map.png` 显示「已获得「血怒」，牌组 10 → 11 张」或「已跳过奖励，牌组保持 10 张」。 |
| 正式单机 | `solo/` 种子 1878935463。空档开局，领宝箱后回菜单继续，节点 0→1→6→11→16→21→26，选战意、处决、处决，篝火回复，首领前存档，通关回主菜单已清档。`05-restore.png`、`09-boss.png`、`10-result.png`。 |
| 额外控件 | `remove/` 从合成的节点 16 恢复，进入休息并删打击，存档 10→9 张，生命 54 和 defend 次数 2 保留。`custom/` 给卡名追加「改」，误点首领留在起点并显示合法连线，选角、手牌、奖励和回图显示新名。第一次一击结束，未能点开日志。新局触控展开详情，`04-detail.png` 显示打击 6 加力量 1，手套翻倍为 14。 |
| 双进程 TCP | 在 `127.0.0.1:17853`，用 `EditBox::setText` 填 IP，触控建房、加入、选角、准备、出牌、胜利回厅。`coop-host-064312/` 与 `coop-guest-064312/` 种子 3446008743，双方耗能 3→2、5→4，结算日志 60 条相同。第二战客端主动离开，房主返回菜单。 |
| 真实墙钟超时 | `timeout-host-064325/` 与 `timeout-guest-064325/` 种子 730837234，双方耗能 3→2、4→3，胜利结算日志 94 条相同。第二战只暂停客端轮询，实测暂停 7,188 ms，房主首次观测到超时遮罩约在暂停后 4,938 ms，见 `07-disconnected.png`。这是从暂停采样点计时，未测最后一个包的到达时刻。未注入时钟。四个进程各自的旧档均逐字节保持。 |

两组 TCP 比对的是结算时按序号完整导出的事件、版本、回合、正文和详情。按帧采样的中间行数会因一帧收到多批而不同。最终两端摘要分别同为 `14512cd0656fa6429951b6e58ef2b4efe995964bb462a529e142b561ef5b0fc9`、`cfb9192507cd83449caf584dc7001443caa70db7bb2cf1cdc642db042055d939`。未逐帧比较每个字段。以上控件验证均未使用前台共享桌面，不能替代人工 F5 与物理双机验收。

## 原样 EXE 与 Release 分发验证

`python smoke/cold.py Debug --dpi`、`Release --dpi`、`Candidate --dpi` 分别以输出目录为 cwd，使用单独 Windows 桌面，事先核对 x86 特殊目录重定向，取消内容目录覆盖，设 `ALSOFT_DRIVERS=null`。未切换共享桌面。Debug 子进程加入本机 VS DebugCRT 和 SDK UCRT 搜索路径。Release 原装与候选进程 PATH 均只留系统目录。

| 包 | 实测 |
| --- | --- |
| 开发 Debug | `Debug/cold.txt` 记录原样程序创建「向尽头」1280×720 窗口、四次 WM_NULL 响应、WM_CLOSE、退出 0。只供开发。 |
| 原装 Release | `Release/cold-stock.txt` 记录建窗前 `0xc0000135`。仅子进程附加两项调试库搜索目录后，`Release --dpi --diagnose` 可启动并退出 0，见 `cold-diagnostic.txt`。不分发。 |
| 隔离 `Release-candidate/` | `Release/cold-candidate.txt` 记录原始 Release EXE 同哈希，建窗、四次响应、退出 0，无残留窗口。114 个运行时模块中调试 CRT 为 0。独立桌面的 PrintWindow 和 BitBlt 抓图均单色，未作为首屏画面证据。 |

候选仅在独立目录放置预检已编译的 [官方 libuv v1.23.1](https://dist.libuv.org/dist/v1.23.1/) x86 Release。复核源码包 `097c3b586d7b307bf9f1e776133d092422b81ec3c81668dcf934996459059557`、候选 DLL `01f55d8c9b08c416b79b3bb02a1da1ac262d01556672939f76db5f1b329e6698`，从源码包附同字节 `libuv-LICENSE.txt`。未重编预检候选或另验签名。原装 `uv.dll` 保持 `40cdbc029afb3a4026a1aadbebde6d1e8f97153034d23d8277dd6256e4955a0e`。未改系统、全局 PATH 或分发调试库。

- `Release/checks.txt`、`candidate.tsv` 及两组 imports 和 exports JSON 记录全包 16 个 x86 PE。首次 pefile 解析上限 8,192 截断引擎导出，调至 65,536 并核对导出表规模后重扫。候选直接和延迟导入均无 Debug CRT。实际冷启加载包内 EXE 与 14 个 DLL，未加载的 iconv 也已静态检查。引擎到 websockets 的 13 个导入、websockets 到 uv 的 21 个导入均匹配，uv 263 个导出名称及序号全部一致。
- 独立 `ws/ws-test.exe` 通过 `ws/build.cmd` 的 x86 Release 参数编译、`link.exe` 链接同版引擎，实际执行 `cocos2d::network::WebSocket` 与 Cocos 调度器。临时脚本最初同名遮蔽 link 命令，改用完整程序名。首次继承代理变量连接回环报 `onError 1`。仅从测试进程环境移除代理变量，执行 `python ws/loopback.py`，三轮均 HTTP 101、中文文本及二进制 `0024ff36` 往返、服务端正常关闭 1000、客户端 onClose 状态 3，销毁并退出 0。加载候选包的引擎、websockets 与 uv，无调试 CRT。见 `ws/ws-recheck.log`、`ws/loopback.log`、`loopback-2.log`、`loopback-3.log`。未验证外网、TLS 或代理部署。
- `PR36-evidence.zip` 为本机截图、检查日志和临时测试脚本集合。完整诊断日志和构建产物留在证据根目录。未向仓库上传二进制或存档。

## 交审与待验

建议只将候选包交给第二机验证。开发机仍有 x86 MSVCR100、110、120、MSVCP140、VCRUNTIME140 及 UCRT。需在无 VS 第二机确认正式运行库、图形与音频环境、双击启退、WebSocket 和同版双机局域网实战，保留双端记录。真实 VS F5、人工可见首屏及 5 秒超时交互、死亡旁观灰化等人工体验仍待验。原装包禁止作为分发候选。请非作者核对最新提交差异、异常和存档保护，再按仓库规则评审。未合并、发布或关闭 Issue。
