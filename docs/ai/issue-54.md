# AI 使用报告 · 双端胜负演出及游戏音效

2026-12-27 · [变更 #54](https://github.com/CNnx686/projectSTS/issues/54) · M4 · [按分支查看交付 PR](https://github.com/CNnx686/projectSTS/pulls?q=is%3Apr+head%3Afeat%2F54-ending-audio) · [台账](usage-log/issue-54.md)

负责人确认将已有双结局声音和角色动作接入电脑与 Android 试玩版。分支从 main 的 6aed371 起建，快进到 [Android PR #53](https://github.com/CNnx686/projectSTS/pull/53) 的 251ad5d，再在应用提交 7d20582 上完成本批。PR 先以 Android 工作分支为基线，以便单独审查。合入主干前需核对 #53 的最终代码与签名环境，重新验包。

## 工具与采用范围

- Codex 接入游戏表现、构建工程、预览、校验及文档，沿用项目的 OpenAI Sound 原创音源与混音，FFmpeg 转为 44.1 kHz 单声道 MP3。将项目的 Canvas 动作稿导出为四张透明图集。新增素材说明随包保存于 [ENDING_CREDITS.md](../../Resources/credits/ENDING_CREDITS.md)。
- 设置预览和正式结算共用 Finale 与 EndingPose。图集由 36 个 320×320 格组成，按经过时间推进。预览没有战果回调，无法清档。结算缺图时退回角色立绘。普通胜利约 2.5 秒后继续，首领胜利及单人失败进入完整结算。合作中区分个人倒下与队伍失败。
- 主菜单、地图、篝火与战斗的循环音由同一调度器过渡。短音允许跨场景收尾，重复的结局声交替淡出。出牌按已确认事件中的稳定键匹配，旧事件和缺口沿用原批次逻辑，未知牌用通用击打。没有修改规则、协议或存档结构。回退可在工作分支撤销本批代码资源提交并重建。安装旧版 APK 受版本码限制，勿卸载清档。
- 人工确认涵盖接入需求和此前 Android 试玩反馈。本次实现、取证和画面抽查由 Agent 完成，未代填本版的用户试听、真机或分发批准。

## 实测

1. VS 2022 v143、Win32 Release、Cocos2d-x 3.17.2。复用同版引擎库，编译应用并对关键场景二次重编链接。运行 run_tests.cmd，MSVC 四组分别 19、16、48、12，合计 95 项通过。tools/check_source.py 配 VS clang-format 检查 110 个 C++ 文件，零错误。
2. tools/package_release.py 使用已核对的正式运行时 libuv 和许可证制包，再执行 --verify-only。源码、Win32 输出与候选 114 份资源一致，候选 131 文件通过检查，无调试 CRT，压缩包 CRC 通过。
3. 隔离 Win32 测试入口逐次进入四个预览及四个模拟结算，八组都记录到第 0 至 35 格，抽查了 Cocos 帧缓冲截图。模拟结算使用固定战果，未走完八场实战。测试入口及日志代码没有装入交付程序。
4. 对正式候选程序在隔离桌面启动、点击、返回、退出。首次按 1280 设计坐标发消息只录到菜单声，改为实测客户区 853×480 后用 OpenAL 文件输出与原音前 3 秒交叉相关。7.48、22.69 秒匹配胜利，16.14、31.37 秒匹配失败，返回菜单声恢复，进程退出 0，无新增存档。未改变系统音量。
5. ARM64 Debug 用 JDK 21、NDK 27.3.13750724、CMake 3.22.1，复用 #53 同版引擎静态库，从本工程生成的 Ninja 规则编译链接应用。首次包装命令把 javac 弃用提示按 PowerShell 错误处理，按进程退出码离线重跑 Gradle 8.13 :app:assembleDebug 成功。apksigner、zipalign -c -P 16 4 和 proj.android/check_apk.py 通过。113 项有效资产一致，略去空 .gitkeep。与旧 0.1-dev 包名、证书相同，版本码 1 升至 2。
6. 两包的 62 个 MP3 和 4 张图集逐字节一致。逐音解码非静音，APK 内 MP3 未压缩，21 个正式牌键各有对应文件，144 个图格均非空。未逐技能人工听测。

## 试玩包 SHA-256

- ProjectSTS-Win32-54.zip `20d367154118e72f74dc22fee9a4f99c9397894b7bb58c90c53cbca9c942801f`
- ProjectSTS-Android-arm64-54.apk `4cff9ba11cc65857f2f64411dbdfa9356e9d0dd64783dc31cac8cb73cd686bd7`

## 待验

未连接 ARM64 手机。仍须验证真机覆盖安装和存档、音画同步、音量、锁屏与音频恢复、移动端内存压力、跨设备合作倒下与复活。Win32 未做无开发工具第二机或物理扬声器试听。调试签名 APK 仅供试玩，未发布到商店。
