# AI 使用报告 · Issue #6

- 关联：[Issue #6](https://github.com/CNnx686/projectSTS/issues/6) · `feat/6-adventure-ui`。
- 工具和采用范围：Codex 用于实现选角色、地图、奖励与场景连接，复用 Issue #5 的战斗、卡面，登记新增冒险源文件与头文件。
- 接口基线：后端 [PR #8](https://github.com/CNnx686/projectSTS/pull/8) 和 [PR #9](https://github.com/CNnx686/projectSTS/pull/9)。地图图形、战斗/奖励跳转和交互状态位于前端，进度、奖励和牌组由后端处理。
- 核对与待复核：已对照后端 `phase`、固定的节点编号、奖励 `Offer.id` 和 Issue #6 的可达占位节点约定。验收需覆盖同一 offer 的选牌、跳过、空候选和连点，宝箱/休息点关闭弹窗后的原进度，以及战斗初始化失败后的重试。
- 后续联调：真实 A 内核、B 正式 JSON、存档和联机。AI 对话保留在 Orca，人工审查待 PR。
