# #39 最终应用验证

应用提交 [ca8799a9dc3135d40c1e1124a5efd473b040c3a6](https://github.com/CNnx686/projectSTS/commit/ca8799a9dc3135d40c1e1124a5efd473b040c3a6) · 2026-12-26 · [AI 使用报告](../../issue-39.md) · [台账](../../usage-log/issue-39.md)

## 同相位原帧

A 取自 [cd8901ae](https://github.com/CNnx686/projectSTS/commit/cd8901ae67ef8e92cafe7d5fc2b14a0c03b7fd24) 的 Debug 留档。B 是本轮重新编链后采集的 Debug 原图。B 经过了 [473e0ad1](https://github.com/CNnx686/projectSTS/commit/473e0ad1f34d67d59123351eeae139239b6719b5) 的局部背景与确认出牌短闪，再由 ca8799a9 缓存背景。A 到 B 同时包含两项改动。点击查看原尺寸，保留 SHOW_ALL 黑边。

| 场景 | A | B |
| --- | --- | --- |
| 640×640 双人待机，左灯和 P1 靴边 | [调整前](twins-640-ready-A.png) | [调整后](twins-640-ready-B.png) |
| 800×600 星火三次连锁，行动者只闪一次 | [调整前](rock-800-peak-A.png) | [调整后](rock-800-peak-B.png) |

[800×600 莱恩利衣摆与岩甲兽后腿](rock-800-ready-B.png) · [1280×720 四敌、灯芯与人物外侧暖光](four-1280-ready-B.png) · [插图来源及 SHA-256](images.tsv)

## 本轮自检

- [构建和启动](builds.txt)记录从原始 Git blob 导出的 168 个输入。MSVC v143 14.44.35207，Win32，Windows SDK 10.0.26100.0。核对原样 Cocos2d-x 3.17.2 的 5,338 份 SDK 输入与同配置的 26 个 LIB、15 个 DLL。两个输出目录起初只有对应的 41 个引擎文件。[60 行编链记录](units.tsv)按工程文件、CL 和 LINK 的 tlog 核对源文件、新对象、写入时间与链接器的实读记录。每配置 30/30，Debug 为 /MDd，Release 为 /MD。两次均 0 错误，Debug 有 22 条 C4996 和 1 条 LNK4075，Release 有 22 条 C4996。C4996 来自引擎依赖。
- [资源对应表](resources.tsv)按相对路径列 Git 对象和文件内容 SHA-256。源码与 Debug、Release 两份 xcopy 结果各 50/50，三列相等后只展示一次。8 份 JSON 均能解析，27 张素材均能解码并与 ArtManifest 和署名清单相符。提交证据前再次复算输入、SDK、库、对象、正式 EXE 和复制资源。
- 在独立 Win32 桌面直接启动两个正式 `projectSTS.exe`。从本配置目录加载，检测标题为“向尽头”的 1280×720 GLFW 窗口，发送关闭消息并等待退出码 0。音频用进程内空设备，开发机有调试 CRT。用 `dumpbin /dependents` 查明原装 Release 的 `uv.dll` 依赖 `VCRUNTIME140D.dll` 和 `ucrtbased.dll`，**不能直接分发**。
- [回归结果](regression.txt)和[测试命令及返回码](commands.txt)来自本轮。MSVC x86 /utf-8 和 GCC UCRT64 16.2.0 各 95/95，分别是 A 19、B 16、C/D 48、Stage 12。另取 [fccf8d9f](https://github.com/CNnx686/projectSTS/commit/fccf8d9fb1bb8a980b7c94054ba166b26987b44f) 作为旧端。回环 TCP 覆盖四种编译器配对，每种新旧四排列、种子 0 和 1，另各测 8 组数值边界。同工具链各加 7 组严格读取。共 32 正常、32 边界、14 拒绝，均通过。
- [调试版交互](runs.tsv)使用本轮 29 个 Debug 对象和单独入口。地图工厂返空一例另替换 MapScene。HD 1280×720、SD 800×600 共 34 组、147 张帧，另测两次房主在重绘前提前更新。见[触发与拒绝](actions.txt)、[战意后防御的输入时序](timing.tsv)及[席位净距](spacing.tsv)。同帧、未绘制和旧坐标均不误结算，新布局绘制后的首个有效输入生效一次。真实回环驱动房主及加入方出牌、等待回复、断线重连。大数、特殊意图、死亡旁观、部分 gap 和拒绝边界由快照注入。Stage 与 C/D 单独覆盖同次 poll。
- [图形日志](visual.txt)来自单独链接的 Cocos 探针，每配置使用本轮 28 个原应用对象，替换 main 与 AppDelegate。独立桌面内固定 1/60 秒步进，通过 GLView 事件出牌并在绘制后读回。每配置 640 双人 20 帧、800 岩甲兽 13 帧、1280 四敌 13 帧，含各自第一次绘制。[46 个相位](frames.tsv)每个都核对本轮 Debug、Release 和该提交上一轮两配置留档，共 92 张新帧逐文件 SHA-256 匹配。另测单、双人分别缓存、Y 翻转、清缓存后活动场景持有、释放及按需重建。Debug 移除背景、在探针副本制造片元编译错误、让离屏目标返回空，后两例另替换 BattleScene 对象。缺图用占位，另两例的待机帧都与 A 的原图版本一致，三例仍能出牌。
- 第 0、3、9 帧短闪透明度为 0、219、73，第 12 帧已移除。确认后连锁不叠闪，前冲时可开关战斗日志。空 gap 清掉旧效果，新确认仍能触发。过期、错配、拒绝、单独连锁和 gap 历史出牌不触发，重复通知不重启。

## 复跑方法

使用空的外部目录 `<lab>` 和其下的 `tree`，保留当前仓库不动。在 VS 2022 x86 开发者命令行从仓库根运行。将 `LAB` 设为新目录，Python 3.13 可用，`g++ -v` 确认为 MSYS2 UCRT64。在 `tree\cocos2d` 放置原版 SDK，在 `tree\proj.win32\Debug.win32` 与 `Release.win32` 准备各自已核验的引擎库和 DLL。跳过项目引用只适用于这种缓存已准备好的情况。下面命令按交互式 cmd 写，若保存为批处理，把循环变量的 % 加倍。

```bat
set "REPO=%CD%"
set "APP=ca8799a9dc3135d40c1e1124a5efd473b040c3a6"
mkdir "%LAB%\tree"
git -c core.autocrlf=false -c core.eol=lf archive -o "%LAB%\app.tar" %APP% Classes Resources proj.win32 tests run_a_tests.cmd run_b_tests.cmd run_cd_tests.cmd run_acd_tests.cmd docs/art/assets.md
tar -xf "%LAB%\app.tar" -C "%LAB%\tree"
copy docs\ai\issue-39\cache\suites.txt "%LAB%\suites.py"
copy docs\ai\issue-39\cache\interop.txt "%LAB%\interop.py"
cd /d "%LAB%\tree"
set "COCOS2DX_ROOT=%CD%\cocos2d"
set "PROJECTSTS_CONTENT_DIR=%CD%\Resources"
for %C in (Debug Release) do msbuild proj.win32\projectSTS.vcxproj /t:Rebuild /p:SolutionDir="%CD%\proj.win32\\" /p:Configuration=%C /p:Platform=Win32 /p:PlatformToolset=v143 /p:WindowsTargetPlatformVersion=10.0.26100.0 /p:BuildProjectReferences=false /p:CL_MPCount=2 /m:1 /nr:false
for %T in (ms gcc) do python -B -X utf8 ..\suites.py %T
for %T in (ms gcc) do python -B -X utf8 ..\suites.py %T stage
python -B -X utf8 ..\interop.py "%REPO%"
```

[套件入口](suites.txt)从本树的脚本提取 A 列表和 C/D 公共单元。MSVC 先调用项目原有三份测试脚本。GCC 的 Stage 复用同轮同链 11 个公共对象。[互操作入口](interop.txt)保留本轮配对与断言，便于独立复跑时从源码重编新旧四个对端。本轮新端链接对应工具链刚编好的 6 个公共对象。可用 `git rev-parse %APP%:Resources/相对路径` 和 `certutil -hashfile 文件 SHA256` 对照资源表。测试应检查每条返回码，勿把循环结束当作全部通过。

内部交接目录 （Orca 104 本轮记录） 保存完整编译日志、私有桌面启动器、探针源码及全部新帧。程序和大批截图留在本机。可在该目录使用新标签执行 `python -B -X utf8 replay.py Review01 stage Release 640 twins`、`python -B -X utf8 replay.py Review02 ui timeFirst 800`、`python -B -X utf8 replay.py Review03 stage Debug 800 shader`。图形重放需要相同开发机环境。评审可在原程序按上述场景核查，自动探针未验证物理鼠标、双机或异地环境。

[AI 报告](../../issue-39.md)另列先前同一应用的核显计时和后端独立复核。此轮没有重新测帧时或做通用性能承诺。
