# AI 使用报告及待复核记录 · Issue #20 模块 B 正式内容系统

2026-12-21 · [Issue #20](https://github.com/CNnx686/projectSTS/issues/20) · [PR #34](https://github.com/CNnx686/projectSTS/pull/34) · [AI 使用台账](usage-log/issue-20-part-b-content.md)

## 一、任务范围与基线

- 模块：B（正式 JSON 内容系统）。
- 原始 B 交付提交：`010df998a438ef17332a220ad6b578961aa42f12`，分支 `dev-partB`，基线为 `main@dae250ad5957ad254dad75813d86013bbaa6c206`。
- 本轮 AI 辅助复核范围：`Classes/content/CardLibrary.cpp`、`tests/PartBContentTest.cpp`，并对照 `docs/数据格式.md`、四份 JSON 与四份 Schema。
- 本轮不修改 A 战斗内核规则、C 地图/奖励业务、D 存档/网络业务；不合并 PR，不关闭 Issue。

## 二、AI 使用声明

本轮使用 ChatGPT 辅助：
1. 对照 B 内容格式文档和加载器实现，检查结构校验、语义校验及跨文件引用是否一致；
2. 识别 BOM 处理、效果参数配套、遗物参数配套、随机区间、敌人身份/特殊机制归属、角色牌组归属等校验缺口；
3. 编写加载器校验修改和相应负向测试用例；
4. 整理本报告及 AI 使用台账。

AI 生成或建议的代码不视为自动正确。项目负责人仍需审阅差异，并在项目指定 Windows/MSVC 与原始 SDK 环境中编译、运行测试；涉及 A 战斗内核的规则解释由 A/规则负责人确认。

## 三、本轮代码变更

本轮在 `dev-partB` 上提交以下改动：

- `Classes/content/CardLibrary.cpp`
  - 拒绝 UTF-8 BOM，与《数据格式.md》第 7 节的无 BOM 契约一致；
  - 按效果类型限制可用字段，并检查 `apply_status.status`、`execute_damage.lowHpDamage` 等语义必需字段；
  - 检查随机敌人意图的基础值位于配置区间内；
  - 检查 `random_energy` 必须提供 `min/max` 且不得提供 `value`，其他遗物效果必须提供 `value` 且不得提供 `min/max`；
  - 检查敌人 `kind` 与 `id` 一致，岩甲兽/守门者特殊机制不得配置到其他敌人；
  - 检查正式卡、变体、角色、敌人、遗物 ID 顺序；
  - 检查角色初始牌组不能引用其他角色专属卡，奖励排除项必须引用已知通用卡牌/变体。
- `tests/PartBContentTest.cpp`
  - 新增严格语义契约测试组，覆盖 BOM、效果字段错配、敌人身份不一致、随机区间基础值越界、奖励排除未知卡、角色引用其他角色专属卡、随机能量遗物字段错配；
  - 新增合作战斗集成回归：临时修改 `characters.json` 中莱恩利的 `chainChance/maxChain` 为 0，经过 `CoopBattleHost` 实际出牌验证不发生连锁，确保合作战斗读取角色 JSON 配置，而不是按角色 ID 使用固定连锁参数。

## 四、测试状态与边界

- 原始 B 交付此前记录的 `PartBContentTest` 为 10 组通过；该结果对应本轮严格校验修改之前的代码，不能直接作为本轮修改后的回归结果。
- 2026-12-21，项目负责人确认最新提交 `91f393beabf84d7f433969bd0327ce9f55b8e05f` 的复测通过，包含新增合作战斗 JSON 连锁配置回归；`PartBContentTest` 当前为 12 组，按负责人反馈标记为 **PASS**。本对话未收到原始构建日志/测试输出文件，因此此处属于负责人确认记录，不能替代可复核的日志附件。
- 合并前必须在 Windows/MSVC、原始 Cocos2d-x SDK 环境重新构建并运行完整 `PartBContentTest`；同时检查 Debug/Release Win32 工程构建和 F5 正式 JSON 加载。
- 先前 Linux 测试使用过隔离 SDK 副本中的 RapidJSON 兼容处理，不替代原始 SDK/MSVC 验收。
- Windows Debug/Release、F5 正式 JSON 加载、单机流程、双进程 TCP 和物理双机联机已由项目负责人于 2026-12-20 确认通过；相关原始日志/截图仍应尽可能附在最终验收材料中。

## 五、人工复核清单

- [ ] 审阅 `CardLibrary.cpp` 的全部差异，确认 C++17/MSVC 兼容。
- [x] 项目负责人确认在最新提交 `91f393beabf84d7f433969bd0327ce9f55b8e05f` 上复测通过；待补充原始 SDK/MSVC 构建日志与测试输出作为可追溯证据。
- [ ] 检查四份 JSON 与 Schema 仍符合《规则说明》v1.28 和《数据格式.md》。
- [ ] 确认 A/C/D 对内容 ID、奖励池和正式 GameData 接口的调用没有回归；特别复测合作战斗是否使用角色 JSON 中的 `chainChance/maxChain`。
- [ ] 将最终测试日志对应到 PR #34 的最新 head SHA。

本报告区分了负责人确认结果与可归档原始日志；未收到的日志不虚构、不代填。
