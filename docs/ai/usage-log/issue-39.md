# AI 使用台账 · #39 选角与战斗

| 日期 | 关联任务 | 工具与采用范围 | 验证与人工复核 |
| --- | --- | --- | --- |
| 2026-12-26 | M3-W4 · [#39](https://github.com/CNnx686/projectSTS/issues/39) · [PR #45](https://github.com/CNnx686/projectSTS/pull/45) | Codex 辅助修改选角、战斗控件、按快照播放反馈和输入校验，沿用 #43 素材。编写独立验证探针并整理[报告与证据](../issue-39.md) | Win32 Debug/Release 各 30/30 编链、50/50 资源，MSVC 与 GCC 各 95/95，回环互操作 32+32+14。34 组场景及 2 组独立房主更新测试通过。待非作者核验视觉、时序与 CI，未做双机或发布验收。 |
| 2026-12-26 | M3-W4 · [#39](https://github.com/CNnx686/projectSTS/issues/39) · [冻结 PR #45](https://github.com/CNnx686/projectSTS/pull/45) | Codex 在独立本地候选采用背景 B，按追加要求补确认出牌亮光，整理[验证报告](../issue-39.md)。 | Win32 Debug、Release 私有桌面三尺寸共 315 对帧、42 次实出，Release 两组计时 9,540 帧。1280 四敌长帧待复核，未更新 PR 或分发。 |
| 2026-12-26 | M3-W4 · [#39](https://github.com/CNnx686/projectSTS/issues/39) · [冻结 PR #45](https://github.com/CNnx686/projectSTS/pull/45) | Codex 在本地 473e0ad 上继续实现单、双人静态背景缓存，编写探针并整理[缓存验证记录](../issue-39.md)。 | 双配置三尺寸 372 对帧、24 场实出和 3 组故障回退通过。核显独立及同进程交替共 11,340 帧。待非作者复核首次载入、窄窗靴边和长帧，冻结 PR 未动。 |
| 2026-12-26 | M3-W4 · [#39](https://github.com/CNnx686/projectSTS/issues/39) · [PR #45](https://github.com/CNnx686/projectSTS/pull/45) | Codex 从 ca8799a9 的 Git 输入重新编链，运行双工具链与隔离场景探针，整理[截图、命令和证据](../issue-39/cache/README.md)及[AI 报告](../issue-39.md)。本次只补证据。 | 自检两配置各 30/30、资源 50/50、正式启动通过，两链各 95/95，TCP 32+32+14。界面 34+2 组，双配置各 46 张新帧匹配，Debug 三项回退通过。后端独立核对 396 对图与三项回退。首绘变慢，长帧结论不一致。待非作者正式复核，uv.dll 依赖调试 CRT，禁止直接分发。 |
