# A 战斗内核与单机、联机接口 · W3 联调说明

2026-12-19 · 基线 [main@dae250ad](https://github.com/CNnx686/projectSTS/commit/dae250ad5957ad254dad75813d86013bbaa6c206) · [#20](https://github.com/CNnx686/projectSTS/issues/20) · [#21](https://github.com/CNnx686/projectSTS/issues/21)

本文更新原 42B 预联调说明。PR #28–#29、#31–#32 已完成阶段 A 接入。这份说明记录该基线和 A 侧建议。三条规则的最终决定由小组确认。

2026-12-27 更新 · [#58](https://github.com/CNnx686/projectSTS/issues/58) 采用 [v1.30 §4.1](规则说明.md) 的 R-2 修订。保留两段独立结算，负力量下仅轻击和星火的固定段在过盾前保底 1 点。房主负责保底和扣盾，访客按同步结果显示。原有事件字段和存档格式不变，旧房主仍按旧规则计算。下表记录早期基线。

## 终验前要确认的三条规则

| 项目 | `dae250ad` 的实际行为 | A 侧建议 |
| --- | --- | --- |
| R-1 · 铁壁遗物 | `onBattleStart` 先加 6 临时盾。每人进入自己的首个子回合时，`startPlayerTurn` 清掉该盾，敌人行动时用不上 | 建议另开 `type:change`，允许每位持有者保留这 6 点开局盾，到自己的第 2 个子回合清零余量。全组确认前维持主干。先修订规则 §1.2、§4.3、§7、T26 和 §16，再改代码与测试 |
| R-2 · 赌命、轻击、星火 | 依次执行 `Damage`、`DamageRandom`。若目标仍存活，两段分别计算力量、虚弱、脆弱、倍率和向下取整，并分别过盾 | 建议保留两段。若第一段击杀目标，跳过第二段。星火每次连锁重新结算。B 保留效果顺序，C+D 沿用逐段日志 |
| R-3 · 两张防御 | 哈耶克 `defend` 每次结算加 5 盾，莱恩利 `lainly_defend` 每次加 4 盾，可连锁 | 建议沿用独立 ID，初始牌组和奖励池均区分。B 继续使用现有数据，A 无须按角色硬编码数值 |

铁壁遗物和同名技能牌分属不同目录。技能牌 `iron_wall` 仍为 2 费、12 临时盾。遗物接受 `iron_wall` 和 `relic_iron_wall` 两个别名，同一玩家不能重复装备。

**两段结算会改变数值。** 例如轻击基础为 2，附加值掷出 1，玩家有 1 点力量，无护盾和其他修正。现状为 `(2 + 1) + (1 + 1) = 5`。如果将两段合并后只加一次力量，结果为 `2 + 1 + 1 = 4`。现状下即使附加值掷出 0，该段也进入伤害公式。

## 已接入的调用路径

- 单机 `AdventureSession` 调用 `sts::makeBattleGameData()`，由 `BattleGameData` 负责版本、实例、战斗视图和结果。`Target::Self` 可用 `std::nullopt` 或本玩家 ID。普通单机敌人 ID 从 1 开始。
- 联机 `CoopSession` 验证房间和行动者，由房主的 `CoopNetworkBridge` 调用 `CoopBattleHost`。`startBattle(seed)` 选择规则遭遇，带 `CoopEncounter` 的重载供固定意图测试使用。操作使用 `battleId`、`revision`，出牌还需 `instance` 和目标。玩家 ID 为 0、1，敌人 ID 为 `2+i`，包含已死亡敌人的原位置。
- 开战时重置游标。整批快照与事件成功入队后才推进 `published` 和 `nextCursor`。发生 `gap` 时，前端使用该批 `notice.snapshot`，清空旧日志并重载保留窗口，即使事件列表为空也要刷新。重载时跳过历史动画。
- 联机 `block_loss` 是正值，`damage.absorbed` 仅表示已吸收的伤害。界面按快照显示盾值，避免再次扣减。`Damage.value` 记录实际失血。腐蚀意图联机为 `corrosion/+6`，单机为 `block/-6`。死亡或结算后的联机意图为 `Unknown`，胜利快照体现队友复活并附 `revive` 事件。
- 被动断线或 5 秒超时后保留最后发布的快照，不发胜利奖励。主动离房清空本端快照。三条路径均放弃活动战斗并保持单机存档 `save_slot1.json` 内容和写入时间不变。

## B 侧接入边界

现用 `DefaultContentSource` 是静态实现。正式数据接入沿用 `sts::BattleContentSource` 的 `characters`、`card`、`coreCard`、`rewardPools`、`encounter` 和 `relicName`。`card` 提供显示信息，`coreCard` 提供结算效果。两者的 ID、费用、类型和目标必须一致。

- 角色 `hayek`、`lainly` 基础能量均为 3，分别为 80、65 生命。初始遗物分别为 `veteran_gloves`、`star_poker`。其余遗物为 `iron_wall`、`poison_coating`、`embers`。
- 20 种设计对应 21 个卡牌 ID。莱恩利的通用池排除 `strike` 和战士版 `defend`。处决单次择一使用基础值 24 或 36，严格低于 30% 才强化。
- 敌人提供单机生命。联机由内核计算 `ceil(HP × 1.8)`，无需在数据源提前放大。角色、敌人和卡牌名按交接约定使用非空 UTF-8 字符串，最多 256 字节。B 在数据入口校验并说明缺失或损坏数据的处理方式。

## 验证范围

- 本次按 `run_a_tests.cmd` 清单，在 Linux 上使用 GCC 14.2、C++17、启用断言，原版 19 个测试程序全部通过。另用静态内容源核对三条规则。开局 80 血、仅带铁壁遗物、首领首击 10 点时，原版实测余 70 血。
- Windows 团队结果见 [阶段 A 验收记录](ai/issue-20-stage-a-tests.md)。本次没有重跑 Windows 工程和依赖 WinSock 的两组集成套件。
- 按 W3 交接，正式 JSON 全量联调、前台可见操作、真实 5 秒超时交互和两台物理 Windows 设备的局域网实战仍待验证。
