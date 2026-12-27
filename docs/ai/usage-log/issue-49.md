# AI 使用台账 · Windows 工程规范

| 日期 | 任务 | 工具与采用范围 | 验证与复核 |
| --- | --- | --- | --- |
| 2026-12-27 | [#49](https://github.com/CNnx686/projectSTS/issues/49) · M3-W4 | Codex 归纳启动步骤、编写预检和回归入口、调整工程清单与注释，clang-format 19.1.5 排版。 | MSVC 95/95，Debug 与 Release 编链、启动和资源检查通过。人工 F5、非作者审查、异机分发与最终合并树待验。[完整报告](../issue-49.md) |
| 2026-12-27 | [#49](https://github.com/CNnx686/projectSTS/issues/49) · [本批决定 #51](https://github.com/CNnx686/projectSTS/issues/51) | Codex 按主干现有逻辑解决 14 个文件冲突，复核项目清单与合并树，更新记录。 | `a94ea245` 的 107 份 C++ 文件检查和 95 项回归通过，双配置编链与隔离启动通过。无人工批准，例外仅限本批。[合并复核](../issue-49.md#四项合并复核) |
