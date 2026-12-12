# AI 使用报告 · Issue #17

- 关联 [Issue #17](https://github.com/CNnx686/projectSTS/issues/17)，分支 feat/17-adventure-ui。联编基线 [PR #22](https://github.com/CNnx686/projectSTS/pull/22)，df6e7e5，已同步 main 6ca38ab。
- Codex 用于实现可达路线引导、选角信息和操作状态、奖励反馈、篝火、宝箱、继续游戏和节点写档。客户端沿用现有 Cocos2d-x 控件，直接调用后端的存档和节点接口。
- 选角设计使用 ImageGen 生成评审概念图。客户端使用文字和路线控件，概念肖像留在评审原型中。
- VS 2022 v143、Windows SDK 10.0.26100.0 使用 Debug|Win32 重新构建通过，0 个错误、12 条警告。链接器和引擎附带的 RapidJSON 产生警告。计划执行的 Cocos2d-x 自动交互探针已编译，隐藏窗口运行超时，尚未取得交互证据。
- 待 Win32 验收选角与键盘、起点点击首领后当前节点不变、选牌与跳过的两条反馈、篝火回血和五张牌下限、领遗物、退出续玩、坏档和写入失败重试。AI 对话归档于 Orca，人工验收记录待补。
