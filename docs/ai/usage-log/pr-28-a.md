# AI 使用台账 · PR #28 · snow0618zz

[个人声明](../pr-28-a.md) · [PR #28](https://github.com/CNnx686/projectSTS/pull/28) · [Issue #20](https://github.com/CNnx686/projectSTS/issues/20)

## 记录依据

| 日期 | 工具及任务 | 核对材料 |
| --- | --- | --- |
| 2026-12-08 至 12-15 | ChatGPT 辅助理解 v1.28、实现 A 模块、编写测试与排查联调问题 | 开发对话、各阶段源文件、本人提供的 Git 记录及本地测试输出 |
| 2026-12-19 | ChatGPT / Codex 辅助按组长 W3 交接补录本台账、个人声明和联调说明，编写独立核对程序 | `dae250ad` 源码导出包、13 条提交及 Linux GCC 14.2 的复核记录 |

以下按 `git log --reverse --oneline -13 5fd9f4d` 的顺序整理。哈希和标题来自提交记录。涉及的工作按开发过程归纳，可能跨多次迭代。测试文件按主题索引，逐次文件差异以 `git show <提交号>` 为准。

## 原始提交清单

| 序号 | 提交与原始标题 | AI 参与及对应模块 | 核对点 |
| --- | --- | --- | --- |
| 01 | `27fe788` · feat(core): implement basic battle engine | 生成和讲解 Card、Combatant、Deck、Battle 基础代码，辅助编写用例与演示 | 扣盾先后、状态衰减、手牌实例、回合和胜负 |
| 02 | `e7d90ce` · Merge remote-tracking branch 'origin/main' into feat/a-battle-core | 同步组内接口，合并操作单列。从主干引入的实现归原作者 | 对照 `GameData.h` 和分支状态 |
| 03 | `db8bb4e` · feat(adapter): implement battle GameData adapter | 生成单机适配器与测试，解释 `std::optional` 和实例编号 | 同局重试、过期版本、能量不足不改变视图 |
| 04 | `22e54c8` · feat(core): implement power system and battle hooks | 设计能力基类、派生类与钩子，修改回合结算 | 能力牌消耗，区分出牌与回合触发 |
| 05 | `72870f8` · feat(core): implement relic system | 辅助实现遗物效果、装备检查及测试 | 手套首击、铁壁触发时机、不同玩家独立持有 |
| 06 | `3b44c20` · feat(core): implement random damage and chain casting | 生成随机伤害与连锁代码及固定种子测试 | 只付一次费用，最多额外结算三次，各次独立掷值 |
| 07 | `9d2c23b` · feat(core): implement special card effects | 修改卡牌效果和结算，补充处决、连锁强化等测试 | 生命恰好 30% 用 24，严格低于 30% 用 36 |
| 08 | `7306750` · feat(core): implement special enemies and boss mechanics | 生成规则敌人意图与特殊阶段测试 | 遁地、战吼上限、首领眩晕与阶段切换 |
| 09 | `1fb9706` · feat(core): implement battle event log and cursor API | 生成事件记录、游标、窗口读取与适配测试 | 伤害记录实际失血，窗口最多 200 条，检查重复读取 |
| 10 | `7637d65` · feat(core): implement authoritative coop battle host | 编写房主结算封装与测试 | 回合归属、版本、双方独立状态与结算 |
| 11 | `3d5da7b` · fix(coop): align host with network unit IDs | 对照 `CoopSession.h` 校对映射 | 联机玩家 0 和 1，敌人为 2+i |
| 12 | `32e1109` · feat(coop): add network bridge and align integration contracts | 生成和修改联机桥接代码、测试与交接说明 | 快照、固定意图、扣盾、腐蚀、复活和退出战斗 |
| 13 | `5fd9f4d` · test(core): add MSVC regression test runner | 生成 `run_a_tests.cmd`，汇总各程序编译与退出状态 | 本人提供的 MSVC 输出显示 19 个程序全部通过 |

## 原交付的 19 个测试程序及演示

下列文件均在 `tests/`，括号中的数字按独立测试程序计数。

- 基础对象（4）　`CardInstanceTest.cpp`、`CombatantInitTest.cpp`、`CombatantTest.cpp`、`DeckTest.cpp`。
- 战斗流程（6）　`BattleInterfaceTest.cpp`、`BattleTest.cpp`、`BattleEffectTest.cpp`、`BattleTurnTest.cpp`、`BattleEnemyTest.cpp`、`BattleOutcomeTest.cpp`。
- 规则与事件（6）　`BattlePowerTest.cpp`、`BattleRelicTest.cpp`、`BattleChainTest.cpp`、`BattleSpecialCardTest.cpp`、`BattleSpecialEnemyTest.cpp`、`BattleEventTest.cpp`。
- 单机与联机适配（3）　`BattleGameDataTest.cpp`、`CoopBattleHostTest.cpp`、`CoopNetworkBridgeTest.cpp`。
- 另有 `BattleDemo.cpp` 用于控制台演示。

## 对话定位与验证记录

| 可在对话中搜索的原文或附件名 | 对应工作 |
| --- | --- |
| “你把修改后的测试代码重新整个完整发给我再测试”及 `CombatantTest.cpp` | 完整测试代码的生成、恢复和复测 |
| “在哪呢 没找到”与 `playCard()` | 定位出牌入口，区分按实例和按手牌下标调用 |
| “目录里还没有adapters”及 `GameData.h` | 对齐远端目录和共享接口 |
| `BattleGameData.h`、`BattleGameDataTest.cpp` | 单机适配测试与输出 `All adapter tests passed!` |
| `BattleChainTest.cpp`、`BattleEventTest.cpp` | 随机、连锁和事件窗口测试 |
| `step42b_coop_bridge.zip`、`coop-integration-notes.md` | 联机桥接与模块边界 |
| `run_a_tests.cmd`、`TOTAL:   19` | 批量编译运行和分支交付 |

原始对话另随课程材料提交。本表用于定位对话和归纳用途。审核代修 `47cd794` 及后续 C+D 集成均在本次 13 条记录范围之外。
