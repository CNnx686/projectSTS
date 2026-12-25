# 正式内容集成验收与 AI 使用报告

2026-12-25 · [Issue #20 协调计划](https://github.com/CNnx686/projectSTS/issues/20#issuecomment-8059436346) · [Issue #21](https://github.com/CNnx686/projectSTS/issues/21) · [集成 PR](https://github.com/CNnx686/projectSTS/pulls?q=is%3Apr+head%3Afeat%2F20-final-integration) · [来源 PR #34](https://github.com/CNnx686/projectSTS/pull/34) · [台账](usage-log/issue-20-part-b-content.md)

## 提交范围

本轮在 `feat/20-final-integration` 接替 #34 收口，目标为 `main@80068157f01147b8ff1fd5cce9afb64076c23d1f`。从 `dev-partB@64d366cb36cb81696b8b930c3fe25bae8f0ecc3c` 接续，完整包含 `cfafa4bc0ff1dddbe16601b5d7d317fdea337701` 的历史。该基线包含最初指定的 `6ee23e65` 及后续三次奖励页修改和一次选角页修改，还包含同步主干的 `36fcd22` 与原作者新增的 `146f331` 专属牌归属校验。原作者的内容系统、界面、存档结构校验及早期测试由[原报告](issue-20-part-b-content.md)记录。`c0670c5` 已覆盖乱序析构，但全局活动目录仍会让旧实例读取新目录的数据。本轮移除全局注册表，保留并扩展乱序析构场景，验证两份不同配置的实际伤害、护盾值和析构后的旧工厂。代码和测试见 [7e5ea67334660905b7bd40be5d78d98c5881f331](https://github.com/CNnx686/projectSTS/commit/7e5ea67334660905b7bd40be5d78d98c5881f331)。构建使用的文件树为 `57523802dbbd25223391605d89ca8fe6901d81ab`。本地日志中的 `125304632c5b18e8f5e3123af7f3afe2e6ae08a1` 是发布前的验证提交，提交邮箱改为 GitHub 隐私地址后文件树逐字节相同。最终交接提交核验见 PR 正文。

| 范围 | 修复与复核方法 |
| --- | --- |
| 旧存档 | 按 [#15](https://github.com/CNnx686/projectSTS/issues/15#issuecomment-7643937057) 和 [#21](https://github.com/CNnx686/projectSTS/issues/21#issuecomment-7643938612) 恢复 §9.2。S2、S8 覆盖缺牌组、未知角色、过滤后剩 5 张时恢复成功，少于 5 张时返回 `Corrupt`。失败时保持已有运行状态及槽位字节。正式目录和 Mock 均规范化旧遗物别名，专属卡按回退后的实际角色校验。未知遗物、规范化后重复的遗物及未知奖励记录返回 `Incompatible`。S5 检查已持有遗物不会再次出现在宝箱。 |
| R-1 与数值 | 铁壁按持有者仅保留本件遗物提供的盾。测试叠加普通开局盾 3 点，首个个人回合 9→6，下个个人回合正常清盾。金属化回合末另有 6→9 事件。基础伤害先转 double 再加力量，检查 `(INT_MAX + 1) × 0.5 = 1073741824`。力量饱和后加 `INT_MIN` 为 −1，继续减至下限 −3。 |
| 协议边界 | JSON、内核和房主校验单段基础伤害及攻击段数。A6 验证 TCP 对端收到 1,000,000 × 100 的意图，1,000,001 或 101 段在开战前拒绝，房间仍在大厅且无快照。范围上限、随机伤害、处决和千刃有独立校验。 |
| 内容目录 | 去掉全局提供器。单机和房主从当前内容源复制敌人和遗物，联机房间沿用当前适配器的内容源。B 测试交替使用两个目录，分别先析构第一个或第二个并继续开战。显式路径和 `PROJECTSTS_CONTENT_DIR` 逐个移走 4 份 JSON 和 4 份 Schema 均拒载。 |
| 测试夹具 | 迭代器用花括号构造字符串。角色变异只修改哈耶克初始牌组，检查莱恩利奖励池。别名冲突测试保留 `embers`，验证目标错误。资源查找与生产共用入口。同步修正新纳入的 `run_b_tests.cmd` 对 `COCOS2DX_ROOT\external\json` 的识别和 `/Fo` 尾反斜线转义。 |

## 构建与运行

Windows，原样 Cocos2d-x 3.17.2 的 `external/json`，测试只使用 SDK 头文件。编译单元均启用断言。测试二进制在仓库外，设置绝对内容目录，分别从仓库根和独立空目录启动。A 的 MSVC 脚本自行切到仓库根目录。StageABridgeTest 启动后还会自行切换到独立临时存档目录。

| 套件 | MSVC 19.44.35217 x86 | GCC 16.2.0 UCRT64 |
| --- | --- | --- |
| A | 19/19，脚本退出 0 | 19/19，每项退出 0 |
| PartBContentTest | 脚本及根、空目录均 16/16，退出 0 | 根、空目录均 16/16，退出 0 |
| C/D 含 A1–A7 | 根、空目录均 48/48，退出 0 | 根、空目录均 48/48，退出 0 |
| StageABridgeTest | 根、空目录均 7/7，退出 0 | 根、空目录均 7/7，退出 0 |

MSVC 的 A、B 脚本无警告，其余三套共用对象的编译日志共 22 条 SDK RapidJSON C4996，项目代码 0 条。GCC 的 SDK 头产生 4 条 `-Wdeprecated-declarations` 和 4 条 `-Wclass-memaccess`。A 组既有 `BattleEnemyTest.cpp` 与 `BattleSpecialEnemyTest.cpp` 共 4 条 `-Wmissing-field-initializers`，`BattlePowerTest.cpp` 1 条 `-Wmisleading-indentation`。本次变更文件未引入编译警告。

早期本地复测中，同步远端与 A 组编译重叠，Windows 文件锁导致检出中断，一次 A 运行仅 18/19。已核对并还原中断前后的文件，重建并复测。表中只统计上述代码提交的独立构建。

初测时 GCC 16.2 在 SDK `json/document.h:319` 对未实例化的 `GenericStringRef::operator=` 写入只读成员报错，编译退出 1。本轮在项目的 `CardLibrary.cpp` 按已有 `SaveManager.cpp` 做法，仅在包含该头时对 GCC 15+ 暂时关闭 `-Wtemplate-body` 并随即恢复。上表的 GCC 复测没有全局关闭此诊断。SDK 文件未修改，`document.h` 的 SHA-256 为 `5fd0820ac166aa9cd3e2b05de253b7520f6218e20e545be25101b420f806af75`。

### 复跑命令

在仓库根目录执行。实际复测按编译单元分别使用 `/c` 或 `-c`，同一编译器复用公共对象，MSVC 经 `link /nologo ... Ws2_32.lib` 链接，GCC 经 `g++ ... -lws2_32` 链接。下列等价批处理在独立输出目录合并编译与链接。GCC 需在 PATH 中提供 UCRT64 的工具和运行库。

```bat
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat"
set "COCOS2DX_ROOT=D:\projectSTS-dependencies\cocos2d-x-cocos2d-x-3.17.2"
set "PROJECTSTS_CONTENT_DIR=%CD%\Resources"
set "OUT=%TEMP%\projectSTS-34-%RANDOM%-%RANDOM%"
mkdir "%OUT%\empty"
set "MS=/nologo /std:c++17 /EHsc /utf-8 /W4 /UNDEBUG /IClasses /I%COCOS2DX_ROOT%\external"
set "GNU=-std=c++17 -Wall -Wextra -Wpedantic -UNDEBUG -IClasses -I%COCOS2DX_ROOT%\external"
set "B=Classes\adapters\DefaultContentSource.cpp Classes\content\CardLibrary.cpp"
set "D=%B% Classes\adventure\MapGenerator.cpp Classes\adventure\Reward.cpp Classes\adventure\RunState.cpp Classes\adventure\SaveManager.cpp Classes\adapters\MockGameData.cpp Classes\net\CoopSession.cpp Classes\net\NetProtocol.cpp Classes\net\TcpClient.cpp Classes\net\TcpServer.cpp"
set "CDTEST=tests\test_main.cpp tests\test_map_generator.cpp tests\test_runstate_reward.cpp tests\test_save_rest.cpp tests\test_net_coop.cpp tests\test_stage_a_bridge.cpp"
call run_a_tests.cmd || exit /b 1
call run_b_tests.cmd || exit /b 1
cl %MS% tests\PartBContentTest.cpp %B% /Fo"%OUT%\\" /Fe"%OUT%\B.exe" || exit /b 1
cl %MS% tests\StageABridgeTest.cpp %D% /Fo"%OUT%\\" /Fe"%OUT%\Stage.exe" /link Ws2_32.lib || exit /b 1
cl %MS% %CDTEST% %D% /Fo"%OUT%\\" /Fe"%OUT%\CD.exe" /link Ws2_32.lib || exit /b 1
g++ %GNU% tests\PartBContentTest.cpp %B% -o "%OUT%\B-gcc.exe" || exit /b 1
g++ %GNU% tests\StageABridgeTest.cpp %D% -o "%OUT%\Stage-gcc.exe" -lws2_32 || exit /b 1
g++ %GNU% %CDTEST% %D% -o "%OUT%\CD-gcc.exe" -lws2_32 || exit /b 1
for %%T in (CardInstanceTest CombatantInitTest CombatantTest DeckTest BattleInterfaceTest BattleTest BattleEffectTest BattleTurnTest BattleEnemyTest BattleOutcomeTest BattlePowerTest BattleRelicTest BattleChainTest BattleSpecialCardTest BattleSpecialEnemyTest BattleEventTest BattleGameDataTest CoopBattleHostTest CoopNetworkBridgeTest) do (
  g++ %GNU% tests\%%T.cpp -o "%OUT%\%%T.exe" || exit /b 1
  "%OUT%\%%T.exe" || exit /b 1
)
for %%T in (B Stage CD B-gcc Stage-gcc CD-gcc) do (
  "%OUT%\%%T.exe" || exit /b 1
  pushd "%OUT%\empty" || exit /b 1
  "%OUT%\%%T.exe" || exit /b 1
  popd
)
```

## AI 使用与待核验

Codex 辅助核对 Issue、分析回归、编写上述实现和测试、执行本地编译与 TCP 回环、整理输出与 PR。负责人已在 #20 明确规则和分工。本轮尚未获得非作者对最新差异的人工批准，无人工代码修正记录。请审核者复核旧档容错、输入边界、目录隔离及失败路径。

本轮未执行 Debug/Release Win32 客户端构建、Release DLL 与 CRT 检查、F5 首屏、完整单机实机流程、前台真实 5 秒超时及物理双机联机。上述项目由后续交接处理。未合并、未关闭 Issue、未发布。

## 运行输出

以下保留 MSVC 根目录测试输出，临时路径已替换。相同套件的其他运行按上表单列结果。原始编译与运行日志、工作目录和逐命令退出码在验收机 `%TEMP%\sts-pr34-22b170\` 的 `full-A`、`full-B-script`、`full-MS`、`full-GCC` 目录中，分别见 `commands.txt` 和对应的 `.log` 文件。

<details>
<summary>A</summary>

```text
A module regression tests - MSVC C++17
Logs: "%OUT%\A-output"
[BUILD] CardInstanceTest
[PASS] CardInstanceTest
[BUILD] CombatantInitTest
[PASS] CombatantInitTest
[BUILD] CombatantTest
[PASS] CombatantTest
[BUILD] DeckTest
[PASS] DeckTest
[BUILD] BattleInterfaceTest
[PASS] BattleInterfaceTest
[BUILD] BattleTest
[PASS] BattleTest
[BUILD] BattleEffectTest
[PASS] BattleEffectTest
[BUILD] BattleTurnTest
[PASS] BattleTurnTest
[BUILD] BattleEnemyTest
[PASS] BattleEnemyTest
[BUILD] BattleOutcomeTest
[PASS] BattleOutcomeTest
[BUILD] BattlePowerTest
[PASS] BattlePowerTest
[BUILD] BattleRelicTest
[PASS] BattleRelicTest
[BUILD] BattleChainTest
[PASS] BattleChainTest
[BUILD] BattleSpecialCardTest
[PASS] BattleSpecialCardTest
[BUILD] BattleSpecialEnemyTest
[PASS] BattleSpecialEnemyTest
[BUILD] BattleEventTest
[PASS] BattleEventTest
[BUILD] BattleGameDataTest
[PASS] BattleGameDataTest
[BUILD] CoopBattleHostTest
[PASS] CoopBattleHostTest
[BUILD] CoopNetworkBridgeTest
[PASS] CoopNetworkBridgeTest
============ SUMMARY ============
TOTAL:   19
PASS:    19
FAIL:    0
MISSING: 0
Logs: "%OUT%\A-output"
```

</details>

<details>
<summary>PartBContentTest</summary>

```text
Expected rejection: %OUT%\fixture/cards.json: strike: effect/target/parameter combination is invalid
Expected rejection: %OUT%\fixture/cards.json: light_strike: effect/target/parameter combination is invalid
Expected rejection: %OUT%\fixture/cards.json.cards[15].effects[0].lowHpDamage: number is above maximum
Expected rejection: %OUT%\fixture/cards.json: thousand_blades: effect/target/parameter combination is invalid
Expected rejection: %OUT%\fixture/enemies.json.enemies[2].pattern[0].damageMax: number is above maximum
Expected rejection: %OUT%\fixture/enemies.json.enemies[0].pattern[0].damage: number is above maximum
Card, enemy and range damage upper bounds PASS
Official catalog counts, variant, references and eight effect kinds PASS
Reward pool exclusions come from character JSON PASS
Changed JSON range drives the real next-intent value PASS
JSON pattern cycles and refreshes after every action PASS
Rock beast JSON burrow threshold, shield and insertion PASS
Boss JSON half-HP stun and phase-two pattern PASS
Five JSON relics, aliases, ordering and poison/glove interaction PASS
Eight effect kinds, zero-cost, power exhaust and energy rejection PASS
DefaultContentSource JSON sentinel reaches real GameData battle PASS
Production GameData preserves seeded JSON slime HP range 17-18 PASS
Production co-op host preserves JSON slime HP range after 1.8x scaling PASS
A changed pattern order drives executed intents PASS
B changed enemy damage 8->15 changes dealt HP 492->485 PASS
C changed ember 2->5 changes enemy HP 38->35, poison relic unchanged PASS
D changed relic trigger stops card bonus and fires at turn end PASS
E changed card block 5->9 changes real shield PASS
F changed character deck (10 insight) reaches real battle hand PASS
Burrow threshold 30->80 triggers at HP 31 and skips the attack PASS
Stun threshold 50->25 and JSON phase-two pattern PASS
Concurrent catalogs and both destruction orders PASS
Explicit and environment directories require all eight files PASS
Coop host uses JSON chainChance/maxChain instead of character-ID defaults PASS
Expected rejection: %OUT%\fixture/cards.json: UTF-8 BOM is not allowed
Expected rejection: %OUT%\fixture/cards.json: strike: unknown effect or status
Expected rejection: %OUT%\fixture/enemies.json: slime: invalid enemy identity or HP
Expected rejection: %OUT%\fixture/cards.json: armor_break: unknown effect or status
Expected rejection: %OUT%\fixture/enemies.json: slime: special mechanics are assigned to the wrong enemy
Expected rejection: %OUT%\fixture/enemies.json: rock_beast: invalid intent pattern
Expected rejection: %OUT%\fixture/characters.json: hayek rewardExclusions references a non-common or unknown card 'missing_card'
Expected rejection: %OUT%\fixture/characters.json: hayek initialDeck references another character's exclusive card 'spark'
Expected rejection: %OUT%\fixture/characters.json: lainly rewardExclusions contains duplicate card 'strike'
Expected rejection: %OUT%\fixture/relics.json: duplicate relic ID or alias 'veteran_gloves'
Expected rejection: %OUT%\fixture/relics.json: duplicate relic ID or alias 'embers'
Expected rejection: %OUT%\fixture/cards.schema.json: schema node must be an object with a string type
Expected rejection: %OUT%\fixture/cards.schema.json.properties.cards.items.properties.cost.minimum: expected numeric constraint on a numeric type
Expected rejection: %OUT%\fixture/enemies.json: slime: invalid enemy identity or HP
Expected rejection: %OUT%\fixture/enemies.json: slime: invalid intent pattern
Expected rejection: %OUT%\fixture/characters.json: invalid character 'hayek'
Expected rejection: %OUT%\fixture/characters.json: invalid character 'hayek'
Expected rejection: %OUT%\fixture/relics.json.relics[0].aliases: too few array items
Expected rejection: %OUT%\fixture/characters.json.characters[0]: missing required field 'rewardExclusions'
Expected rejection: %OUT%\fixture/relics.json: star_poker: random_energy requires min/max and forbids value
BOM, effect/relic parameter contracts, enemy identity, random bounds and reward exclusions PASS
Expected rejection: %OUT%\fixture/cards.json:1:2: Missing a name for object member.
Expected rejection: %OUT%\fixture/cards.json.cards[0]: missing required field 'cost'
Expected rejection: %OUT%\fixture/cards.json.cards[0].cost: expected type integer
Expected rejection: %OUT%\fixture/cards.json: duplicate card ID 'heavy_slash'
Expected rejection: %OUT%\fixture/cards.json.cards[0].effects[0].kind: value is not in enum
Expected rejection: %OUT%\fixture/characters.json: hayek references unknown card 'missing_card'
Expected rejection: %OUT%\fixture/cards.json: duplicate card ID 'heavy_slash'
Expected rejection: %OUT%\fixture/cards.json: cannot open file
Expected rejection: %OUT%\fixture/cards.json.cards[0]: missing required field 'cost'
Expected rejection: %OUT%\fixture/enemies.json.enemies[0].pattern[4].type: value is not in enum
Expected rejection: %OUT%\fixture/cards.json.cards[2].effects[0].times: number is above maximum
Expected rejection: %OUT%\fixture/enemies.json.enemies[0].pattern[0].hits: number is above maximum
Expected rejection: %OUT%\fixture/relics.json: relic_ember: required legacy save alias is missing
Expected rejection: %OUT%\fixture/cards.json.cards[0].cost: number is below minimum
Expected rejection: %OUT%\fixture/cards.json.cards[0]: unknown field 'hidden'
Malformed JSON, schema errors, duplicate IDs and bad references PASS
All Part B content tests passed (16 groups).
```

</details>

<details>
<summary>C/D</summary>

```text
[PASS] SELF-01 - CHECK / CHECK_TRUE / CHECK_FALSE basic assertions
[PASS] SELF-02 - CHECK_EQ / CHECK_NE integers, strings, enums
[PASS] SELF-03 - CHECK_IN_RANGE inclusive bounds
[PASS] SELF-04 - failure diagnostics (line, expected, actual) and exit code 1
[PASS] SELF-05 - unhandled std::exception converted into test failure
[PASS] SELF-06 - ID exact match, wildcard prefix, suite filter, empty match guard
[PASS] M1 - 27-node topology, IDs, start/row5/boss edges
[PASS] M2 - 1000 seeds: row 1 is 4 Fight + 1 Chest, row 5 is 5 Rest
[PASS] M3 - 1000 seeds: all 4 generation constraints 100% satisfied
[PASS] M4 - 1000 seeds: vertical edges mandatory and lateral edges in-bounds
  [INFO] M5 lateral forks: 12764 / 32000 (39.89%)
[PASS] M5 - 1000 seeds (32000 candidates): lateral fork ratio in [37%, 43%]
[PASS] M6 - same-seed determinism and cross-seed diversity
[PASS] M7 - RunState legal/illegal moves, anti-double-click, M2-W3 Chest/Rest transitions
[PASS] R1 - dual-character initialization (hayek & lainly)
[PASS] R2 - T40: 1 common + 2 exclusive reward composition & lainly strike toggle
[PASS] R3 - boundary 26: deduplication within every single reward offer
[PASS] R4 - T41: first-display counting, cap 2, redraw idempotency, skip keeps count
[PASS] R5 - boundary 25: warrior 4th battle backfills with common cards
[PASS] R6 - boundary 25 extreme: both pools near/fully exhausted without crash
[PASS] R6b - regression: unique generic G + unique exclusive E returns [G, E] without duplicating G
[PASS] R7 - reward choose/skip, duplicate submit rejection, invalid offerId guard
[PASS] R8 - GameData / MockGameData full contract (2 chars, 20 cards, energy, shields, intents, win)
[PASS] R8b - cross-battle stale battleId + same revision returns Stale without mutating state
[PASS] R8c - beginBattle failure retry matches fresh start and duplicate send does not reset state
[PASS] S1 - T28: SaveManager save/load round-trip and rewardAppearCount cap restoration
[PASS] S2 - T29-T30/B20: missing/corrupt/incompatible saves, fallbacks, rejection & clearSlot
[PASS] S3 - atomic save, failure retry idempotency, pre-Boss save & no battle checkpoint
[PASS] S4 - T36-T37/B23-B24: Rest heal/clamp, removeCardAt 10->9 / 5-card guard & anti-duplicate
[PASS] S5 - Chest unowned relic offer, relicName, take/skip, Stale guard & all-owned fallback
[PASS] S6 - Issue #13 regression: abandonBattle & shared MockGameData cross-run isolation
[PASS] S7 - BattleEvent ordered stream, shield vs damage detail, 200-cap & cursor gap
[PASS] S8 - production JSON restore: fallback, filtered deck, canonical relics and atomic rejection
[PASS] S9 - production catalog deck/relic/reward ID consistency and reward sampling
[PASS] S10 - save slot regular-file policy and symlink rejection
[PASS] N1 - LAN loopback host/join/same-char/ready/start & enemy HP ceil(x1.8)
[PASS] N2 - turn authority WrongActor, Snapshot/EventList sync & 2-4 enemy IDs 2+i
[PASS] N3 - T31-T32: simultaneous enemy hit on both players & independent shields
[PASS] N4 - T33-T35/B22: death spectator, revive max(1,maxHp/2), team wipe & lobby reset
[PASS] N5 - B21: injected monotonic clock 4999ms/5000ms timeout & heartbeat reset
[PASS] N6 - active disconnect, leave() idempotency & single-player save slot isolation
[PASS] N7 - NetProtocol framing: normal, 1-byte fragmented, sticky & invalid/truncated frames
[PASS] A1 - corrosion intent (corrosion/6), positive block_loss & signed strength
[PASS] A2 - damage absorbed no double-deduction, multi-hit, poison & cursor
[PASS] A3 - co-op victory revive HP, single revive event & dead/settlement Unknown intent
[PASS] A4 - EventList.gap legacy compat + single-poll empty gap then normal batch
[PASS] A5 - disconnect/leave abandonBattle, keep published snapshot & save_slot1.json isolation
[PASS] A6 - protocol payload/detail>256 limits, combined malformed frame & encounter guards
[PASS] A7 - DefaultContentSource (defend=5/lainly_defend=4), makeBattleGameData & 1/2-arg startBattle
Summary: 48 passed, 0 failed, 48 ran
```

</details>

<details>
<summary>StageABridgeTest</summary>

```text
PASS source, 20+1 cards, solo combat, reward and save
PASS rule enemies, rejected input, immutable snapshots, corrosion and disconnect
PASS block_loss + absorbed, real 200-event gap and recovery, seed 0
PASS revive, queue refusal retains published state and closes before partial delivery
PASS ordinary wire pairs without suffix, disconnect after queue commit
PASS legacy EventList, staged snapshot, empty gap + increment in one poll, revision mismatch
PASS isolated single-player save unchanged
```

</details>
