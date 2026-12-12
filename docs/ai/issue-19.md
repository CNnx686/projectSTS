# AI 使用报告 · Issue #19

- 关联 [Issue #19](https://github.com/CNnx686/projectSTS/issues/19)，分支 feat/19-coop-ui。联编 [PR #22](https://github.com/CNnx686/projectSTS/pull/22) aa7adc6 与 [PR #23](https://github.com/CNnx686/projectSTS/pull/23) 0f3677a，客户端依赖 [PR #25](https://github.com/CNnx686/projectSTS/pull/25)。
- Codex 用于联机大厅、角色与准备状态、房主快照和事件接入、回合显示、阵亡旁观、结算回大厅和断线返回。项目文件新增联机模块编译项与 Winsock 链接。
- 本机 VS 2022 v143、Windows SDK 10.0.26100.0，Debug|Win32 集成包构建退出 0。存在引擎 RapidJSON 和链接器警告。
- 客户端双开及两台设备实测待完成。验收双端选择同一角色、两端准备、轮流操作、多敌人目标、倒下旁观、断线回菜单和原单机存档保留。样例遭遇沿用史莱姆，真实 A/B 规则与配置归 Issue #20。原对话保留在 Orca。
