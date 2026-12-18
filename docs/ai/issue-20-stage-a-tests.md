# AI 使用报告及独立验收记录 · Issue #20 阶段 A 测试（A1–A8）

2026-12-17 · [Issue #20](https://github.com/CNnx686/projectSTS/issues/20) · [Issue #21](https://github.com/CNnx686/projectSTS/issues/21) · [台账](usage-log/issue-20-stage-a-tests.md)

## 范围、AI 使用声明与分支纯净核查

- 本 PR 严格使用 **`Refs #20`** 与 **`Refs #21`**（不使用 `Closes`）。分支为 `test/20-stage-a-tests`，已变基至合入 PR #31 后的最新主线 `origin/main`（`6d6de1fab32a29a603e222af052aa03cd88c8495`）。
- 被测前端提交 `origin/feat/20-frontend-a-bridge`（PR #31，完整 SHA `91cd3480b94830295ffd91070331427661cba05d`）的文件树为 `347720aa248d22c72cc0650d7bc24f2c6adced25`，与最新 `origin/main`（`6d6de1fab32a29a603e222af052aa03cd88c8495`）的文件树 `347720aa248d22c72cc0650d7bc24f2c6adced25` 逐字节完全一致。
- AI 工具与用途：使用 Antigravity 辅助编写与强化 `tests/test_stage_a_bridge.cpp`（A1–A7 定向回归测试）与 `tests/test_main.cpp` 注册入口，执行 GCC 16.2.0 / MSVC x86 `/utf-8` 独立编译运行、6 项隔离副本负向变异对照、审核员 A7 双工具链重放脚本核验、`A8` `Debug Win32` 原样工程全量构建与隔离冷启/退出验收、PR #31 代码审查及本报告撰写。全程使用本机工具链，未提交任何存档、构建产物或凭据。
- 文件归属与隔离：本测试分支仅包含 `tests/test_main.cpp`、`tests/test_stage_a_bridge.cpp`、`docs/ai/issue-20-stage-a-tests.md` 与 `docs/ai/usage-log/issue-20-stage-a-tests.md`，未修改 A 内核、后端 C/D 实现、前端 UI 或任何他人文件。未放宽任何测试断言。

## PR #31（`91cd3480`）改动文件归属与工程登记核查

- 相对 `da1992d89fc7d524e5d167df760ae19419e9768c`，PR #31 仅修改 `Classes/Scenes/AdventureSession.h`、`Classes/Scenes/BattleScene.{h,cpp}`、`Classes/Scenes/LobbyScene.cpp`、`Classes/Views/BattleLogView.cpp`、`Classes/Views/CombatantView.{h,cpp}`、`Classes/Views/EnemyView.cpp`、`proj.win32/projectSTS.vcxproj{,.filters}`，并新增独占 AI 文档 `docs/ai/issue-20-frontend.md` 与 `docs/ai/usage-log/issue-20-frontend.md`；零触碰 A 内核、后端 C/D 与 `tests/`。
- 全量交叉核对 `Classes/` 下所有头文件与源文件，均已成对登记在 `proj.win32/projectSTS.vcxproj` 与 `proj.win32/projectSTS.vcxproj.filters` 中，无遗漏。

## 纯 C++ 三组全量套件实测（A1–A7 + 原有回归）

在最新 `origin/main@6d6de1f`（树哈希 `347720aa248d22c72cc0650d7bc24f2c6adced25`）+ 本分支 `tests/test_main.cpp` 与 `tests/test_stage_a_bridge.cpp` 上，使用 Windows 本机 **GCC 16.2.0 (MSYS2 UCRT64)** 与 **VS 2022 Community v143 x86 (`/utf-8`)** 独立运行全部 3 组套件（保持 `-UNDEBUG` / `/UNDEBUG`）：

| 测试套件 | GCC 16.2.0 (`-std=c++17`) | MSVC x86 `/utf-8` (`/std:c++17 /W4`) |
| --- | --- | --- |
| A 内核独立 19 项 | **19/19 PASS**，0 失败，退出码 0 | `run_a_tests.cmd` **19/19 PASS**，0 失败，退出码 0 |
| `cd_tests`（既有 C/D 38 项 + 阶段 A 定向 `A1–A7` 7 项） | **45/45 PASS**，`-Wall -Wextra -Wpedantic` **0 告警**，退出码 0 | **45/45 PASS**，**0 项目告警**（仅 11 条 Cocos2d-x SDK RapidJSON C4996），退出码 0 |
| 后端 `tests/StageABridgeTest.cpp` | **7/7 PASS**，`-Wall -Wextra -Wpedantic` **0 告警**，退出码 0 | **7/7 PASS**，**0 项目告警**（仅 11 条 SDK RapidJSON C4996），退出码 0 |

### 定向用例 A1–A7 覆盖范围（含评审修订强化项）

- **A1**：`corrosion/+6` 联机腐蚀意图、正值 `block_loss` 与有符号 `strength` 同步。
- **A2**：`damage.absorbed` 不重扣盾、多段伤害、中毒绕盾与事件游标递增。修订后对种子 `2002` 第 6/7 版按目标、精确事件次数（`dmgCount == 1`、`blockLossCount == 1`）与血差/盾差校验，防止同目标重复发射伤害；对种子 `2003` 第 4 版双击按目标、逐段顺序（`block_loss(4) -> damage(0, absorbed=4) -> block_loss(1) -> damage(3, absorbed=1)`）、精确次数（`== 2`）与血差/盾差断言，防止省略扣盾事件。
- **A3**：合作胜利后倒下队友 `max(1, maxHp/2)` 复活、仅追加单条 `revive` 事件，以及死亡/结算敌人 `Unknown` 意图保护。
- **A4**：保留合法空 `gap`（`["99","2","0","1"]`）与同次 `poll()` 空 `gap` + 后续普通增量批保序用例，以及 `EventList.gap` 向后兼容；修订后在真实 TCP `CoopSession` 双端回环上通过双 `lainly` + `iron_wall` + 4 敌 16 段攻触发**真实 >200 条窗口溢出（`gap == true` 且携带完整非空 200 条窗口事件）**，逐项核对双端事件一致、含真实 `damage`/`block_loss`/第 2 回合 `turn` 事件且与快照一致，并紧接执行正常动作验证恢复 `gap == false` 正常增量；同时对 `CoopNetworkBridge` 直调溢出断言非空 200 条有序事件。
- **A5**：对端离开（断线）、`5000ms` 心跳超时与房主主动 `leave()` 三条路径均保留既有最后 `published` 快照及隔离工作目录 `save_slot1.json` 逐字节不变断言；修订后在**对端离开**与 **`5000ms` 超时**两条路径后均**复用同一个原房主 `CoopSession` 对象**重新建房、接入对端、选角准备并成功开新战，断言获得新 `battleId`（`newBattleId != oldBattleId`），切实验证断线/超时路径已执行 `abandonBattle`。
- **A6**：协议超长载荷（`> 1 MiB`）、`detail > 256` 截断、`EventList` 条数超 256 与非力量负伤害拒绝、畸形遭遇配置拒绝，以及 `CoopSession` 入口对**组合非法帧（携带 4097 个空字段、超 `maxFields=4096` 的畸形 `Msg::Hello`）**的断线拒收（准确限定证明范围：该小节在 `CoopSession` 边界观察组合非法输入被拒，不单独隔离证明字段数量上限单一条件）。
- **A7**：`DefaultContentSource` 完整目录校验（`defend=5` / `lainly_defend=4`、21 张可查卡牌、5 遗物、4 规则敌人）、1/2 参 `startBattle` 重载；修订后新增通过 `sts::makeBattleGameData()` 公开 `sts::GameData` 接口分别以**哈耶克**与**莱恩利**（跨 STL 确定性不连锁种子 `30u`）实际开战并打出 `defend`（精确 `+5` 护盾）、`strike`（老练手套首攻实扣 `12` 血）、`lainly_defend`（精确单次 `+4` 护盾、0 次 `ChainCast`）、`light_strike`（实扣 `2–4` 血），并在每次动作及 `RunState` 全程回合循环中严格断言 `eventsAfter` 返回非空事件列表、序号严格单调递增落在 `(prevCursor, nextCursor]`，且 `CardPlayed`/`Block`/`Damage` 事件数值与 `battleView()` 快照前后变化完全一致。

### 6 项负向变异对照实测（全部在 `%TEMP%` 隔离副本执行，业务源码零改动）

| 变异编号 | 注入缺陷（仅限临时副本） | 执行命令（MSVC x86 `/utf-8`） | 退出码 | 捕获结果与关键失败断言 |
| --- | --- | --- | --- | --- |
| `MUT1` (`A7-Mock`) | `makeBattleGameData()` 回退返回 `makeMock()` | `cd_tests_mut1.exe --filter A7` | `1` | `[FAIL] A7`：`lainly_defend` 计数 `0 != 3`、`card("lainly_defend")` 为 `false`、`hpLost` `6 != 12`、`beginBattle` 返回 `BadCard` |
| `MUT2` (`A7-空事件`) | `BattleGameData::eventsAfter` 保留游标但丢弃 `events` | `cd_tests_mut2.exe --filter A7` | `1` | `[FAIL] A7`：`CHECK_FALSE(batch.events.empty())` 失败，`cardPlayedCount`/`blockEventCount`/`blockGainSum`/`atkCardCount`/`dmgEventCount` 均为 `0` |
| `MUT3` (`A2-重复伤害`) | 种子 2002 第 7 版同目标重复发射 `damage(9, absorbed=3)` | `cd_tests_mut3.exe --filter A2` | `1` | `[FAIL] A2`：`CHECK_EQ(dmgCount, 1)` 实际 `2`；`CHECK_EQ(dmgSum, 9)` 实际 `18` |
| `MUT4` (`A2-省略双击扣盾`) | 种子 2003 第 4 版省略 `double_hit` 的 `4`/`1` 两次 `block_loss` | `cd_tests_mut4.exe --filter A2` | `1` | `[FAIL] A2`：`CHECK_EQ(blockLosses.size(), 2)` 实际 `0`；`CHECK_EQ(targetKinds.size(), 4)` 实际 `2` |
| `MUT5` (`A4-溢出清空日志`) | `CoopNetworkBridge::eventsAfter` 在 `core.gap==true` 时清空 `events` | `cd_tests_mut5.exe --filter A4` | `1` | `[FAIL] A4`：真实 TCP 溢出 `hOv/gOv->events.size()` 实际 `0 != 200`，直调溢出 `staleBatch.events.size()` 实际 `0 != 200` |
| `MUT6` (`A5-漏调abandonBattle`) | `CoopSession::Impl::close()` 跳过 `bridge.abandonBattle(activeBattle)` | `cd_tests_mut6.exe --filter A5` | `1` | `[FAIL] A5`：对端离开后复用原房主 `startBattle(5006u)` 与 5000ms 超时后复用原房主 `startBattle(5005u)` 均返回 `WrongPhase (enum 2)` 而非 `Ok (enum 0)` |

### 审核员 A7 重放脚本双工具链核验

- 使用 `%TEMP%\sts32-review-de151b1a162d` 下的 `replay-ms.cmd`（MSVC x86 `/utf-8`）与 `replay.py --toolchain gcc`（GCC 16.2.0）对当前测试提交执行隔离导出重放，验证干净版通过且 `mock`、`no-events` 两项变异均被 `A7` 捕获，双工具链退出码均为 `0`（精确命令、提交 SHA 与退出码见 PR #32 正文及本次提交验证记录）。

### 默认 CP936 编译限制单列核验

- 去掉 `/utf-8` 在默认 ACP 936 下单独编译 `tests/BattleTest.cpp`、`tests/test_stage_a_bridge.cpp` 与 `tests/StageABridgeTest.cpp`，三者均以退出码 2 失败，首个错误均一致指向无 BOM UTF-8 上游 A 头文件：`Classes/Power.h(25): error C2001`、`Classes/Power.h(34): error C2001` 及后续级联错误，确认默认 CP936 限制仍仅源于上游无 BOM UTF-8 A 头文件（正式 Win32 工程已启用 `/utf-8`）。

## A8：原样客户端 `Debug Win32` 全量构建与隔离冷启/退出实测

- 导出原样 PR #31（与 `main@6d6de1f` 同树 `347720aa`）至纯 ASCII 临时目录，通过 `cmd /c mklink /J` 联接 `D:\projectSTS-dependencies\cocos2d-x-cocos2d-x-3.17.2`，在 VS 2022 `VsDevCmd.bat -no_logo -arch=x86` 下执行：
  ```cmd
  msbuild "<temp>\pr31_src\proj.win32\projectSTS.sln" /p:Configuration=Debug /p:Platform=Win32 /p:PlatformToolset=v143 /p:WindowsTargetPlatformVersion=10.0.26100.0 /m /v:minimal /nologo
  ```
- **构建结果**：退出码 `0`，**0 错误**；`projectSTS.vcxproj` 项目自有源码 **0 告警**（仅有 SDK RapidJSON C4996 及 1 条 `GameAudio.obj : warning LNK4075`）。生成 `proj.win32\Debug.win32\projectSTS.exe` 大小 **2,296,832 字节**（SHA-256：`97CB02C89466A4E5792F9BD9BE390A4BAF4F698E449853B1A5D5CDB63210D5B2`）。
- **隔离冷启动与退出实测**：子进程注入本机 VS 2022 x86 `Microsoft.VC143.DebugCRT` 与 Windows SDK `10.0.26100.0\x86\ucrt` 及隔离空 `LOCALAPPDATA`，冷启动 `projectSTS.exe`（PID `100384`）：
  - OpenGL 4.6 / Cocos2d-x 3.17.2 初始化正常；
  - 存活 3 秒后仍运行（`Alive after 3s: True`），有效主窗口句柄 `28186178`，窗口标题准确为 `向尽头`；
  - 发送 `WM_CLOSE`（`CloseMainWindow()` 返回 `True`），5 秒内干净退出，**退出码 `0`**，系统残留 `projectSTS` 进程数 `0`，隔离目录无脏文件残留。
- 测试完成后已先使用 `cmd /c rmdir` 安全解除 `cocos2d` 目录联接并清理临时目录，确认 `D:\projectSTS-dependencies\cocos2d-x-cocos2d-x-3.17.2` 完好无损。

## PR #31 四项重点代码深度核查结论

1. **`BattleScene` 对 `notice.snapshot` 与 `gap` 边界处理（通过）**：
   - `CoopBattleData::accept` 严格校验 `notice.snapshot` 非空且 `battleId`/`revision` 一致、版本单调递增且拒绝终局后更新；当 `notice.gap` 或跨版本时清空缓存并自增 `reloadCursor = ++sequence`，保证即使空窗口也能推进游标并触发 `batch.gap = true`。
   - `BattleScene::applyNotice` 取消延迟重绘并同步执行 `render()` -> `consumeEvents()`，同次 `poll()` 或开局 `initialNotices` 中的空 `gap` 批与后续普通增量批逐批消费，不乱序不丢状态。
   - `batch.gap` 或 `newBattle` 时清空 `effects_`、重置目标选择、重载日志（并取消 `"battle-log-detail"`）且跳过 `showHit` 旧受击动画重播。
2. **`damage.absorbed` 防重扣盾（通过）**：
   - 已移除旧逻辑中对 `source.absorbed > 0` 追加 `Kind::Block` 的重复发射；`source.absorbed` 仅拼接到 `Damage.detail` 说明文本供日志展开查看，扣盾事件仅由 `block_loss` 消费一次，护盾数值完全取自 `notice.snapshot`，`showHit` 仅在真实生命伤害 `value > 0` 时飘字。
3. **`AdventureSession` 切 `makeBattleGameData()` 及冒险闭环衔接（通过）**：
   - `AdventureSession.h` 与 `LobbyScene.cpp` 均已切换至 `sts::makeBattleGameData()`，大厅房主改用 1 参 `startBattle(seed)`，所有场景中已无 `makeMock()` 调用；F2–F5 样例热键与提示条受 `dynamic_cast<sts::MockGameData*>` 保护，真实入口完全关闭。奖励、结算、首领前存档、读档继续与终局清档链路完整。
4. **处决（Execute）实际扣血及事件/遗物/能力映射（通过，附 2 条非阻断观察项）**：
   - `DefaultContentSource` 与 `Battle.h` 正确实现 `execute`（`EffectKind::ExecuteDamage`，24 / 严格 `< 30%` 时 36），经 `formulaDamage` -> `dealUnitDamage` 仅将实际扣除生命值 `hp - target.getHp()` 写入 `EventKind::Damage.value` 并在 `detail` 保留完整扣盾前公式。
   - `EnemyView` 同时兼容单机 `block/-N` 与联机 `corrosion/+N`（均显示 `腐蚀 · 护盾 −N`）；`CoopBattleData::append` 正确将正值 `block_loss` 映射为负 `Kind::Block`、将 `revive` 映射为绿色 `Kind::Heal`，并通过 `relicName` 与别名映射覆盖 `embers`/`relic_ember`（余烬）、`poison_coating`/`relic_poison`（淬毒）、`blades`/`thousand_blades`（千刃）与 `chain_enhance`/`chain_boost`（连锁强化），`BattleLogView` 正确着色并支持详情展开。
   - *非阻断观察项*：（1）单机 `BattleScene::consumeEvents` 的 `PowerTriggered` 直接查 `data_->card(event.detail)`，未复用联机侧的 `blades`/`chain_enhance` 别名回退——阶段 A 使用规范 ID 无影响，后续 B 接 JSON 时若使用别名建议保持一致；（2）`CoopBattleData::eventsAfter` 未对 `cursor > sequence` 的异常倒退游标特判（当前 UI 单调游标下不可达）。

## 明确未验证项

以下四项未在本次自动化/本机验收范围内完成，需后续专项验收：
- **前台首屏目视**（未做人工视觉巡检与手工点按界面）；
- **真实超时交互**（客户端 UI 未等待真实 5000ms 断线超时交互）；
- **B 正式数据**（B 模块正式 JSON 外部数据接入联调）；
- **物理双机**（两台物理设备跨机局域网联机终验）。
