# AI 使用报告 · Issue #6

- 关联：[Issue #6](https://github.com/CNnx686/projectSTS/issues/6) · `feat/6-adventure-ui`。
- 工具和采用范围：Codex 用于实现选角色、地图、奖励与场景连接，复用 Issue #5 的战斗、卡面，登记新增冒险源文件与头文件。
- 接口基线：后端 [PR #8](https://github.com/CNnx686/projectSTS/pull/8) 和 [PR #9](https://github.com/CNnx686/projectSTS/pull/9)。地图图形、战斗/奖励跳转和交互状态位于前端，进度、奖励和牌组由后端处理。
- 验证：前端代码 `e172446`、后端 `f6f92ea` 和 `78f7e8d` 的集成版通过 `Debug|Win32` 构建。实际 Cocos2d-x 渲染探针走通选角、地图、打开并关闭宝箱占位、模拟战斗、奖励跳过、回到推进后的地图。占位弹窗前后地图画面像素一致。纯逻辑联编验证两名角色、战斗初始化重试、战斗旧动作拒绝、选牌、跳过和重复领取拦截。
- 待复核：Win32 交互矩阵、休息点和空候选的实际点验、有档及原生退出场景。渲染探针采集了预期画面，探针的自动退出未验证通过。
- 后续联调：真实 A 内核、B 正式 JSON、存档和联机。AI 对话保留在 Orca，人工审查待 PR。
