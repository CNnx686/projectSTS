# #37 敌人内容 ID 与候选包校验 · AI 使用报告

2026-12-26 · [Issue #37](https://github.com/CNnx686/projectSTS/issues/37) · [PR #42](https://github.com/CNnx686/projectSTS/pull/42) · [台账](usage-log/issue-37.md) · [查询契约、协议决策及复跑步骤](../issue-37-enemy-content-id.md)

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

Win32 从 `proj.win32/projectSTS.sln` 进入，隔离副本使用原样 D 盘 SDK。构建参数为 `/t:Rebuild /p:Configuration=Release /p:Platform=Win32 /p:PlatformToolset=v143 /p:WindowsTargetPlatformVersion=10.0.26100.0 /p:CL_MPCount=4 /m:1`。多项并行构建占用内存，全量重建在引擎编译阶段主动停止，退出 1（MSB6006）。随后单独从空目录编译本项目，复用 W3 同版的 26 个库与 15 个 DLL，逐一核对副本 SHA-256。命令改为直接构建 `projectSTS.vcxproj`，`/p:BuildProjectReferences=false /p:CL_MPCount=1`，其余平台和工具集不变。独立构建结果见关联 PR。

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

### 与 #38 真实素材的隔离预验

后续从前端 #38 工作树读到 27 个成品 PNG 和 `credits/ART_CREDITS.md`。验收时工作树 HEAD 为 `fccf8d9`，美术尚未随提交发布，以下摘要标识本次实际读到的文件。27 条路径和 `ArtManifest.cpp` 一一对应，27 个文件名均见于 `docs/art/assets.md` 与署名文件。未改动前端工作树。仅 #37 自身的资源树没有六张正式图和署名，正式校验按预期拒绝该不完整输入并退出 1。

在隔离目录 `art38-check` 中，从既有 W3 Release.win32 复制程序和 DLL，按工程的 `xcopy /D /E /I /F /Y` 将前端 Resources 复制至空的输出资源目录。使用工具 [package_release.py](../../tools/package_release.py) 指定该输出与前端源码目录，制作全新候选包，随后单独传 `--verify-only` 检查。两次均退出 0。三处完整资源 50/50、art 和 credits 28/28 的路径与 SHA-256 均相同，候选包共 67 个文件。另对候选内所有 27 个 PNG 进行像素解码。六个核心文件均为 RGBA，Alpha 极值 0 和 255。

| 内容键 | 宽 × 高 | 三处一致的 SHA-256 |
| --- | --- | --- |
| hayek | 512 × 768 | `460f3817f066cb407011d5c577cd7b90f13e9612f1ba672f0e8ce8c226e277a3` |
| lainly | 512 × 768 | `8dcb99bae20dd2b73bc91054a15a33d31f29bbdb2cbcc7384846d5eb00172d87` |
| gatekeeper | 768 × 768 | `3d9f812a8fa3766d38da7a7a935713be8dab1c63b5891161d5cc3688400e130f` |
| rock_beast | 512 × 512 | `1a426ee682f4beff8135ce532902e1e7fe6ef0812b0830291c932c3913aaf25a` |
| skeleton_mage | 512 × 512 | `24465c47ae2a74b189c91a41dc95f1d499400109b24b1a31193801b7c57a3a14` |
| slime | 512 × 512 | `01c811587fc36e94221a19574bf9e370dd1d3f2a5766e35f2d9e710b9b745d46` |

署名文件 SHA-256 为 `e9f780ebf62e17d78fd1ddba5670d7da92fe99e869d17a1c31e8d1738f2c9725`。本地 `art38-check.txt` 和 `art38-check/manifest.json` 对应本轮，后者的 SHA-256 为 `56b23bc82df64d551a6ed8462b4dd16cce510066de42be5eafebe7f54df69bf7`。这是用实际资源做的预验，正式发布仍须使用最终提交的程序和资源。

### 人工复核与未验项

组内确认了查询入口和资源路径，本轮尚无非作者对代码的正式人工评审或人工修正记录。请复核能力识别、跨批缺键、资源完整性和 libuv 来源。实际合入 #38 的最终候选树需重新验证，包括引擎渲染、视觉边缘及授权说明。未做 Debug 客户端重建、图形界面操作、物理双机或发行操作。无自行合并或发布。
