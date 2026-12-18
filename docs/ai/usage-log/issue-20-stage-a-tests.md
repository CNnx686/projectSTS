# AI 使用台账 · Issue #20 阶段 A 测试

| 日期 | 关联任务 | 工具与用途 | 验证及人工复核 |
| --- | --- | --- | --- |
| 2026-12-17 | [#20](https://github.com/CNnx686/projectSTS/issues/20) · [#21](https://github.com/CNnx686/projectSTS/issues/21) · `test/20-stage-a-tests` | Antigravity 辅助编写与强化阶段 A 定向回归测试（A1–A7）、执行 GCC 16.2.0 / MSVC x86 `/utf-8` 全量单测与 6 项负向变异对照、审核员 A7 重放脚本双工具链核验、`A8` `Debug Win32` 构建与冷启退出验收、PR #31 代码审查及验证报告 | 在 `origin/main@6d6de1f` 同树（`347720aa`）上实测通过：GCC 与 MSVC `/utf-8` 均达 A 19/19、`cd_tests` 45/45（含强化后 A2/A4/A5/A7 与校准后 A6，0 项目告警）、`StageABridgeTest` 7/7；6 项负向变异对照（A7-Mock、A7-空事件、A2-重复伤害、A2-省略双击扣盾、A4-溢出清空日志、A5-漏调 abandonBattle）均退出码 1 精准 `[FAIL]`；审核员 `replay-ms.cmd` 与 `replay.py --toolchain gcc` 双工具链退出码 0；A8 `Debug Win32` 0 错误、`projectSTS.exe` 隔离冷启 3 秒并 `WM_CLOSE` 退出码 0；CP936 仍仅因上游无 BOM UTF-8 A 头文件失败。前台首屏目视、真实超时交互、B 正式数据及物理双机待后续终验。见 [AI 使用报告](../issue-20-stage-a-tests.md)。 |
