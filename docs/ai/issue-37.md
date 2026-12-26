# #37 敌人内容 ID 与候选包校验 · AI 使用报告

2026-12-26 · [Issue #37](https://github.com/CNnx686/projectSTS/issues/37) · [关联 PR](https://github.com/CNnx686/projectSTS/pulls?q=is%3Apr+head%3Afeat%2F37-enemy-content-id-and-packaging) · [台账](usage-log/issue-37.md) · [查询契约、协议决策及复跑步骤](../issue-37-enemy-content-id.md)

## 使用范围与边界

负责人 CNnx686，M3-W4。按协调者与前端确认的接口分工，单机查当前 GameData，联机查本批通知快照，重绘查当前渲染快照。#38 提供清单、素材和占位回退。[基线](https://github.com/CNnx686/projectSTS/commit/fccf8d9fb1bb8a980b7c94054ba166b26987b44f) 之上仅新增可选内容元数据和只读查询。四份 JSON 及四份 Schema 的 SHA-256 逐项与基线相同，未改内核规则、加载器、UI、存档或 SDK。

使用 Codex 阅读现有实现、比对旧协议的解析边界、编写[适配器与联机代码、桥接测试](https://github.com/CNnx686/projectSTS/commit/ab7d467d8372b5506f300b6e412f51e115debd91)、独立互操作驱动和打包校验，执行本地构建及测试并整理结果。测试生成的单像素夹具仅用于验证文件处理，不进入资源库。没有生成游戏素材或引入第三方游戏资源。

## 回归结果

Windows，C++17，禁用 NDEBUG。两套工具链均直接使用 D 盘原样 Cocos2d-x 3.17.2 的 `external/json`，`document.h` SHA-256 为 `5fd0820ac166aa9cd3e2b05de253b7520f6218e20e545be25101b420f806af75`。内容路径用 `PROJECTSTS_CONTENT_DIR` 显式指向本树 Resources。MSVC 在 x86 Native Tools 下以 `/utf-8` 编译，A/B/C/D 分别执行仓库内的 `run_a_tests.cmd`、`run_b_tests.cmd`、`run_cd_tests.cmd`。独立 Stage 和 GCC 依照[已有复跑命令](issue-20-final-integration.md#复跑命令)分单元编译和链接，复用同一编译器的公共对象，在仓库外空目录启动。Stage 自行进入独立临时目录。未运行 BattleDemo。

| 项目 | MSVC 19.44 x86 | GCC 16.2 UCRT64 |
| --- | --- | --- |
| A，按脚本的独立程序数 | 19/19，退出 0 | 19/19，均退出 0 |
| B，PartBContentTest 分组 | 16/16，退出 0 | 16/16，退出 0 |
| C/D，含 SELF 和 A1–A7 | 48/48，退出 0 | 48/48，退出 0 |
| StageABridgeTest 原有检查 | 7/7，退出 0 | 7/7，退出 0 |
| 同一 Stage 程序新增 ID1–3 | 3/3 | 3/3 |
| 合计 | 90 + 3 = 93/93 | 90 + 3 = 93/93 |

MSVC 独立桥接编译的两份 SDK 引用单元各有 11 条 RapidJSON 弃用警告。GCC 既有 SDK 警告 8 条，原有 A 测试的初始化与缩进警告 5 条。新增测试和改动的生产文件未见编译警告。

```text
All Part B content tests passed (16 groups).
Summary: 48 passed, 0 failed, 48 ran
PASS ID1 renamed same-name JSON, solo, host, guest, abandoned and replaced battles
PASS ID2 custom IDs, 4 enemies, mixed missing keys, byte limits, fixed encounter
PASS ID3 pending key hidden, paired gap, later legacy snapshot has no key
PASS isolated single-player save unchanged
```

### 跨版本 TCP

[驱动](../../tests/coop_interop.py)从 Git 导出固定基线，分别编译链接新旧两套 `CoopSession`、TCP、协议、内容源和目录代码，使用两个无界面进程经 127.0.0.1 实测。每场都完成选角、准备、开战、房主结束回合、访客结束回合。种子 0 为双敌，1 为单敌。每个端点核对三个配对快照，只有新端调用新增查询。独立组帧反例检验旧客户端会拒绝强塞标记，并验证新客户端对少键、超 256 字节、多字段和未知标记的拒绝发生在发布之前。

结果单列，未计入 93 项。两次脚本分别传入 `--compiler cl` 与 `--compiler g++`，退出码均为 0。两套输出各有 8 组主客成功记录和 5 条拒绝记录。

| 房主 / 访客 | MSVC | GCC | 新端查到的键 |
| --- | --- | --- | --- |
| 新 / 旧 | 2/2 | 2/2 | 房主有键，旧客能严格解析原布局 |
| 旧 / 新 | 2/2 | 2/2 | 访客空串 |
| 新 / 新 | 2/2 | 2/2 | 两端均为 slime 或 skeleton_mage |
| 旧 / 旧 | 2/2 | 2/2 | 基线对照 |
| 异常或不支持的尾部 | 5/5 | 5/5 | 在发布前断开 |

```text
new host / old guest, seed=0
PASS guest revisions=3 legacy
PASS host revisions=3 ids
old host / new guest, seed=1
PASS guest revisions=3 empty
PASS host revisions=3 legacy
new host / new guest, seed=1
PASS guest revisions=3 ids
PASS host revisions=3 ids
PASS 8 pairs, 5 malformed/unsupported extensions
```

### 构建与交付验证

工程和 filters 对齐，29 个编译项含 Classes 下全部 28 个 .cpp 和 Win32 main，42 个头文件项均存在，无重复。隔离构建源与提交中的 69 个 Classes 文件、22 个资源和工程文件逐字节一致。

Win32 从 `proj.win32/projectSTS.sln` 进入，隔离副本使用原样 D 盘 SDK。构建参数为 `/t:Rebuild /p:Configuration=Release /p:Platform=Win32 /p:PlatformToolset=v143 /p:WindowsTargetPlatformVersion=10.0.26100.0 /p:CL_MPCount=4 /m:1`。本次全量重建及对应二进制复测结果见关联 PR。

[打包回归](../../tests/test_release_package.py)使用与 #38 约定相同的路径，六个 1×1 RGBA PNG 和嵌套 credits 在临时目录创建。使用工程现有 xcopy 参数，依次构造三份干净输出和三份独立候选包，逐树校验像素解码和完整文件摘要。初跑时测试在检查第二项前已删掉第一项源文件，校验正确报出残留。调整夹具的删除顺序后复跑。已有候选包复核未变，错误 libuv 导致校验失败且没有留下失败包。

以 W3 现有 Release.win32 和候选包中的已核验 libuv 两个文件为输入，制作 3/3，独立复核 1/1，负例 12/12，测试脚本退出 0。仅用单像素夹具和八份正式配置模拟素材树。首轮及删除后的资源数为 15，新增后为 17。日志节选已省略临时目录名。

```text
PASS expected rejection: Win32 Resources: missing=['art/ai/icons/sub/new.png', 'credits/nested/source.txt'], extra=[], SHA256 mismatch=['art/ai/characters/hayek.png']
PASS expected rejection: candidate: missing=[], extra=['Resources/art/ai/icons/sub/new.png', 'Resources/credits/nested/source.txt'], SHA256 mismatch=[]
PASS expected rejection: Win32 Resources: missing=[], extra=[], SHA256 mismatch=['credits/ART_CREDITS.md']
decoded 6/6 PNG, 15 resources
PASS 32 files, x86, no debug CRT
PASS isolated add/update/delete, stale files, damaged copies, PNG decode, missing core, old package intact
```

原始日志保存在验证机 `D:\sts37-8694b1f3`。两套命令与返回码见 `ms/commands.log`、`gcc/commands.log`，运行输出在各自的 `suite-*.txt` 或 `*-run.txt`。独立 TCP 见 `interop-cl.log`、`interop-g++.log`，打包和工程核对见 `package-test-old.log`、`project_audit.log`。

### 人工复核与未验项

组内确认了查询入口和资源路径，本轮尚无非作者对代码的正式人工评审或人工修正记录。请复核能力识别、跨批缺键、资源完整性和 libuv 来源。#37 树不含 #38 正式图和署名，直接运行正式校验按预期退出 1，未创建候选包。真实美术文件的三处摘要与像素、引擎渲染、视觉边缘及授权说明需在合入 #38 的候选树复验。未做 Debug 客户端重建、图形界面操作、物理双机或发行操作。无自行合并或发布。
