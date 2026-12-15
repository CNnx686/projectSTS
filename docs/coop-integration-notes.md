# A → D 联机接口交接（42B 预联调）

本补丁只修改 A 的头文件与测试，不改 D 的 CoopSession.cpp、NetProtocol.h、GameData.h，也不替换 AdventureSession 的 makeMock()。

## 接入方法（由 D 在联调分支完成）

1. D 持有 `sts::CoopNetworkBridge`，构造时传入共享的 `std::shared_ptr<const sts::BattleContentSource>`。该内容源需要 B 提供 `characters/card/coreCard/rewardPools/encounter/relicName`；仅有 `GameData::card()` 的展示字段无法恢复完整结算效果。
2. `Impl::start` 保留房主、准备、连接、角色等校验与 `newBattleId()`；构建 `CoopBattleInput`，填 battleId、characterIds、seed；调用 `bridge.start(in, config)`（使用 D 固定意图配置），或者 `bridge.start(in)`（使用内容源的规则敌人；推荐正式遭遇使用后者）。成功后取 `*bridge.snapshot()`，然后走原来的发布流程。
3. `Impl::act` 保留连接身份和房间阶段验证。PlayCard 调 `bridge.playCard(slot,id,rev,instance,target)`，EndTurn 调 `bridge.endTurn(slot,id,rev)`；只有返回 Ok 才刷新快照并发布，不再自行 `++state->revision`，不再运行旧的 `play/end/resolveCard/enemyTurn`。
4. 每次成功开战时重置日志 cursor=0。`bridge.eventsAfter(battleId,cursor)` 返回 `core` 与 `events`。把 `events` 用原 EventList 路径发送；只有成功发布整个 batch 后更新 cursor=`core.nextCursor`。`core.gap` 为 true 时，旧协议没有 gap 字段，需由 D 明确采用快照重载策略或扩展协议，不应伪装成完整增量。
5. `Impl::publish` 不再读取临时 `piles` 覆盖快照计数，保留原 StartBattle/Snapshot/EventList/BattleEnd/Room 发送顺序。断线或离房，若仍有活动战斗，调用 `bridge.abandonBattle(id)`。继续保留旧 published 快照用于断线展示，不发胜利奖励。

## 兼容约定与待确认项

- 玩家 0/1，敌人 2+i；死亡或结算后的敌人提供 Unknown 意图（序列化需要 optional 有值）。腐蚀输出 `status=corrosion, stacks=6`；结算快照胜利时按 D 旧约定显示复活后的 HP，并发 revive 事件，内核现场仍保留死亡状态。
- 敌人生命按 D 当前实现向上取整；角色支持 lainly/lyanli，遗物及连锁强化支持旧 ID 别名。重复遗物别名不会双重装备。角色与卡牌 ID 最终以 B 字典为准。
- 事件桥接保留原始 core 日志；wire 只允许 strength debuff 为负数。负护盾使用 block_loss 正值；伤害还附带相邻扣盾的 absorbed，UI 不应再次将 absorbed 计为额外扣盾。过长 detail 用短说明代替。旧 wire 不含完整 sequence、before/after、gap，新增事件名称及精确动画处理仍需 D/C 确认。只有逐操作读取 cursor 才能可靠合计相邻扣盾；遇到 gap 不保证完整吸收量。
- A 现阶段基础能量限定3，能力保存在对象容器而不是 Unit.statuses，正式 UI 若显示持续能力需另约定。铁壁首回合是否保留、随机伤害合并或分段、莱恩利防御4/5点，需规则负责人和 B 统一；此次不改动这些规则。D 旧代码首回合保留铁壁且随机伤害合并结算，A 当前采用旧课程实现。
- 旧 wire 对字段长度、数值及事件数量有上限；测试覆盖规则正常值，极端自定义数据、实际 TCP 字节编码、超大数值与断线回滚尚未验收。

## 已验证

独立 g++ C++17：新增桥接测试4组、房主7组、单机适配器13组通过，另12个原有 Battle 测试程序通过。将用户提供的 D `pack/unpack` 函数原样复制到临时测试中，验证腐蚀/结算快照往返解析通过。依赖 GameData、CoopSession 数据结构、Combatant、Deck 在测试环境中根据已提供代码重建。尚未在组员 Windows 机器上编译实际 CoopSession.cpp 或运行 TCP 联机。
