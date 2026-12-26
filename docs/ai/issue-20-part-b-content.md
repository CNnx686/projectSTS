# AI 使用报告及待复核记录 · Issue #20 模块 B 正式内容系统

2026-12-25 · [Issue #20](https://github.com/CNnx686/projectSTS/issues/20) · [PR #34](https://github.com/CNnx686/projectSTS/pull/34) · [AI 使用台账](usage-log/issue-20-part-b-content.md)

## 一、任务范围与基线

- 模块：B（正式 JSON 内容系统）。
- 原始 B 交付提交：`010df998a438ef17332a220ad6b578961aa42f12`，分支 `dev-partB`，基线为 `main@dae250ad5957ad254dad75813d86013bbaa6c206`。
- 本轮 AI 辅助复核范围：`Classes/content/CardLibrary.cpp`、`tests/PartBContentTest.cpp`，并对照 `docs/数据格式.md`、四份 JSON 与四份 Schema。
- 本 PR 以 B 正式 JSON 内容系统为主，但为完成数据驱动接入和联调修复，实际跨模块改动包括 A 战斗核心/遗物/适配接口、C 场景内容展示与奖励重试、D 存档恢复与地图流程；这些跨模块改动均需对应模块负责人复核。PR #34 不合并、不关闭 Issue。

## 二、AI 使用声明

本轮使用 ChatGPT 辅助：
1. 对照 B 内容格式文档和加载器实现，检查结构校验、语义校验及跨文件引用是否一致；
2. 识别 BOM 处理、效果参数配套、遗物参数配套、随机区间、敌人身份/特殊机制归属、角色牌组归属等校验缺口；
3. 编写加载器校验修改和相应负向测试用例；
4. 整理本报告及 AI 使用台账。

AI 生成或建议的代码不视为自动正确。项目负责人仍需审阅差异，并在项目指定 Windows/MSVC 与原始 SDK 环境中编译、运行测试；涉及 A 战斗内核的规则解释由 A/规则负责人确认。

## 三、本轮代码变更

本轮在 `dev-partB` 上提交以下改动：

- `Classes/content/CardLibrary.cpp`
  - 拒绝 UTF-8 BOM，与《数据格式.md》第 7 节的无 BOM 契约一致；
  - 按效果类型限制可用字段，并检查 `apply_status.status`、`execute_damage.lowHpDamage` 等语义必需字段；
  - 检查随机敌人意图的基础值位于配置区间内；
  - 检查 `random_energy` 必须提供 `min/max` 且不得提供 `value`，其他遗物效果必须提供 `value` 且不得提供 `min/max`；
  - 检查敌人 `kind` 与 `id` 一致，岩甲兽/守门者特殊机制不得配置到其他敌人；
  - 检查正式必需卡牌 ID 完整性，并约束当前正式变体、角色、敌人、遗物基线；卡牌数组允许在保留必需卡牌的前提下追加新卡；
  - 检查角色初始牌组不能引用其他角色专属卡，奖励排除项必须引用已知通用卡牌/变体。
- `tests/PartBContentTest.cpp`
  - 新增严格语义契约测试组，覆盖 BOM、效果字段错配、敌人身份不一致、随机区间基础值越界、奖励排除未知卡、角色引用其他角色专属卡、随机能量遗物字段错配；
  - 新增合作战斗集成回归：临时修改 `characters.json` 中莱恩利的 `chainChance/maxChain` 为 0，经过 `CoopBattleHost` 实际出牌验证不发生连锁，确保合作战斗读取角色 JSON 配置，而不是按角色 ID 使用固定连锁参数。

## 四、测试状态与边界

- 原始 B 交付此前记录的 `PartBContentTest` 为 10 组通过；该结果对应本轮严格校验修改之前的代码，不能直接作为本轮修改后的回归结果。
- 2026-12-21，项目负责人确认最新提交 `91f393beabf84d7f433969bd0327ce9f55b8e05f` 的复测通过，包含新增合作战斗 JSON 连锁配置回归；`PartBContentTest` 当前为 12 组，按负责人反馈标记为 **PASS**。本对话未收到原始构建日志/测试输出文件，因此此处属于负责人确认记录，不能替代可复核的日志附件。
- 合并前必须在 Windows/MSVC、原始 Cocos2d-x SDK 环境重新构建并运行完整 `PartBContentTest`；同时检查 Debug/Release Win32 工程构建和 F5 正式 JSON 加载。
- 先前 Linux 测试使用过隔离 SDK 副本中的 RapidJSON 兼容处理，不替代原始 SDK/MSVC 验收。
- Windows Debug/Release、F5 正式 JSON 加载、单机流程、双进程 TCP 和物理双机联机已由项目负责人于 2026-12-20 确认通过；相关原始日志/截图仍应尽可能附在最终验收材料中。

## 五、人工复核清单

- [ ] 审阅 `CardLibrary.cpp` 的全部差异，确认 C++17/MSVC 兼容。
- [x] 项目负责人确认在最新提交 `91f393beabf84d7f433969bd0327ce9f55b8e05f` 上复测通过；待补充原始 SDK/MSVC 构建日志与测试输出作为可追溯证据。
- [ ] 检查四份 JSON 与 Schema 仍符合《规则说明》v1.28 和《数据格式.md》。
- [ ] 确认 A/C/D 对内容 ID、奖励池和正式 GameData 接口的调用没有回归；特别复测合作战斗是否使用角色 JSON 中的 `chainChance/maxChain`。
- [ ] 将最终测试日志对应到 PR #34 的最新 head SHA。

本报告区分了负责人确认结果与可归档原始日志；未收到的日志不虚构、不代填。


## 六、2026-12-23 独立审查问题修复记录

针对 PR #34 独立审查反馈，本轮继续在 `dev-partB` 修订：

- **B-3（Battle.h）**：将“Burrow 不推进意图索引”的例外恢复为仅适用于 `RockBeast`，避免普通自定义敌人遇到 Burrow 意图时循环索引卡住。
- **B-4（GameData / BattleGameData / CoopBattleHost）**：增加 `chainConfigured`，区分 JSON 明确配置与旧聚合初始化调用；正式 JSON 仍按数据配置，未提供新字段的旧调用保留莱恩利默认连锁行为。
- **B-5（DefaultContentSource）**：增加 `PROJECTSTS_CONTENT_DIR` 显式路径、Windows 可执行文件目录及父目录、当前工作目录及父目录的资源目录搜索，要求八份 JSON/Schema 文件完整存在。
- **B-6（CardLibrary / cards.schema.json / 数据格式.md）**：20 张既有卡牌作为必需基线，移除卡牌数组最大 20 项和固定 ID 枚举限制，允许追加新卡；新卡仍受结构、效果、唯一 ID、卡池和引用校验。
- **B-7（CardLibrary / RunState）**：校验 Schema 节点结构；限制角色名称不超过 256 字节并要求基础能量为 3；要求岩甲兽、守门者具有各自必需特殊机制；要求现有三件带旧存档别名的遗物保留兼容别名；角色奖励排除字段改为必填。增加遗物别名到规范 ID 的归一化，拒绝同一遗物以规范 ID/别名重复恢复或重复领取。
- **内容提供器生命周期**：临时 CardLibrary 退出时恢复之前的遗物/敌人提供器，而不是无条件清空全局提供器。

上述修改涉及 A 战斗内核的 `Classes/Battle.h`、B 数据加载器及适配器、D 冒险存档状态等跨模块边界；已在代码中按职责做了兼容处理，但应由 A/D 负责人复核相关接口及规则。

**当前验证状态：**最新 head 为 `e6dca8c93f4b774bc9ebdaa1f631e48b0e639148`。本轮完成源码修改与 Git 差异检查；当前没有该 head 的 GitHub Actions 运行记录，也没有本轮 Windows/MSVC 原样 SDK 构建输出。因此 B-3 至 B-7 及相关回归均标记为**已修改、待复测**，不得写成 PASS。下一步需在原始 Cocos2d-x 3.17.2 SDK / MSVC 环境运行 A、B、C、D 全量测试，并重点复测 `cd_tests` 45/45、`StageABridgeTest`、完整 `PartBContentTest`、任意工作目录启动资源加载、存档别名归一化和新增卡牌 JSON 扩展。

- **补充校验与回归测试**：敌人意图解析对缺失的 `damage` / `block` / `stacks` 使用无效哨兵值，避免缺字段被默认成 0 后通过校验；`PartBContentTest` 增加新增卡牌、空 Schema、缺失敌人伤害、257 字节角色名、能量不为 3、缺失旧遗物别名和缺失奖励排除字段等回归用例，并将提供器测试改为验证恢复先前内容源。

最新测试代码提交：`8cce788aa6ec41fa8ce945e932d4d7b71e36540b`。测试已补充但尚未在 Windows/MSVC 执行；最终验收仍以最新 head 的完整测试输出为准。

### 最新提交状态校正（2026-12-23）

后续又补充了缺失敌人意图字段的无效哨兵校验，避免 `damage` 缺失时被默认成 0；并在 `PartBContentTest` 增加了新增卡牌可加载、空 Schema、缺失伤害字段、角色名称长度、基础能量、遗物旧别名及奖励排除字段的回归用例。提供器生命周期测试现改为验证恢复原 provider。

当前分支 head：`3afdbb13e6498eff3e5433bb42e61d70585645f1`。该 head 没有对应的 GitHub Actions workflow run；新增用例尚未执行，仍待 Windows/MSVC 原样 SDK 环境复测。

- **Schema 防御性校验**：对 schema 的关键字白名单、type、properties/items/required、enum、数值/字符串/数组约束及 min/max 关系做预校验，避免格式错误的 schema 在读取约束值时触发 RapidJSON 断言；整数读取仅对 `IsInt()` 调用 `GetInt()`，防止大于 `INT_MAX` 的无符号 JSON 数值导致断言。新增 malformed minimum 和 32 位整数溢出回归用例。

最新源码/测试提交：`af582fa8f2ee792ea79dbfde87e14942a79e22c3`。仍未执行 Windows/MSVC 测试。


## 2026-12-23：战斗数值边界保护

- `Battle::calculateDamage` 在浮点结果转换为 `int` 前先检查非有限值和上界，避免极端自定义倍率触发越界浮点转整数的未定义行为；普通数值仍按原有向下取整规则处理。
- `BattlePlayer::gainEnergy` 对额外能量采用 `int` 上界饱和，避免叠加时发生有符号整数溢出。
- `PartBContentTest` 增加极端伤害倍率、负伤害和能量上界回归测试。此提交尚未执行 Windows/MSVC 构建，需在目标环境复测。


## 2026-12-23：Combatant 数值叠加边界保护

- `Combatant::addBlock` 与 `addPersistentBlock` 使用宽整数中间值并饱和至 `int` 上限，避免极端护盾叠加发生有符号溢出。
- `Combatant::addStatus` 对状态层数使用宽整数中间值并限制在 `int` 可表示范围，保留力量最低 -3 的既有规则。
- 新增底层回归用例，覆盖临时/持久护盾、Poison/Strength 状态达到整数上限后的继续叠加，以及力量极端负向叠加。
- 本轮改动尚未在 Windows/MSVC 执行，需在目标环境编译并运行完整测试。


## 2026-12-23：敌人多段攻击上界

- 战斗内核与 CardLibrary 统一限制单个敌人攻击意图最多 100 段，避免异常/恶意内容将一次敌方行动扩展为无界循环及大量事件。
- `enemies.schema.json` 对普通、阶段二及特殊意图的 `hits` 字段同步设置 `maximum: 100`；运行时仍保留内核和加载器双重校验，防止绕过 Schema 的直接调用。
- `PartBContentTest` 增加直接内核注入 101 段意图及 JSON 配置 101 段意图的拒绝测试。
- 本轮改动尚未执行 Windows/MSVC 构建，需在目标环境运行完整测试。


## 2026-12-23：卡牌重复伤害次数上界

- 对 `Damage` 效果的 `times` 在 CardLibrary 和 Battle::canResolveCard 两层限制为 1–100，防止自定义卡牌通过超大重复次数造成单次出牌长循环和事件膨胀。
- 卡牌主定义与变体共用的 `cards.schema.json` 同步设置 `maximum: 100`。
- 回归测试覆盖内核直接构造 101 次伤害被拒绝、100 次仍可通过，以及 JSON 中 101 次伤害被内容加载器拒绝。
- 抽牌效果无需同样限制循环次数：Deck 手牌上限为 10，drawCards 在抽牌失败时立即停止；其执行成本已受手牌容量约束。
- 本轮代码尚未在 Windows/MSVC 环境编译运行，需执行完整 B 测试及 A/B/C/D 回归。


## 2026-12-25：存档检查点结构边界

- `validCheckpoint` 现在拒绝初始节点（节点 0）作为可恢复存档，要求检查点至少包含起点和一个已访问节点；这与 `RunState::checkpoint()` 的实际保存条件保持一致。
- 增加角色 ID、显式牌组/遗物 ID 和奖励出现记录键的非空及长度检查；显式牌组仍要求至少 5 张，奖励出现次数必须为 1–2，拒绝无意义的 0 计数。
- `test_save_rest` 新增恢复和写盘双路径负向用例，并检查拒绝无效快照不会污染当前运行状态或覆盖已有存档。
- 本轮尚未执行 Windows/MSVC 构建和测试，需在目标环境运行 `S1–S9`、`PartBContentTest` 及 A/B/C/D 回归。


## 2026-12-25：存档格式版本与路径规模边界

- JSON 解码现在要求显式提供 `version` 字段；缺失或类型错误返回 `Corrupt`，未知版本仍返回 `Incompatible`，避免把无版本文档静默解释为当前格式。
- 检查点路径长度不得超过生成地图的节点总数，避免对不可能成立的超长路径进行无效遍历。
- 新增缺失版本字段和超长内存路径的回归测试，覆盖 `load`、`restore` 与 `save` 的拒绝行为，并检查活动状态及原存档保持不变。
- 尚未执行 Windows/MSVC 构建或测试。


## 七、2026-12-25：后续跨模块修复与基线同步

本节更新并覆盖前文较早的“当前 head”记录。B 负责人后续继续处理了 UI、冒险流程和存档边界问题；这些改动超出最初仅审阅内容加载器的范围，需按实际模块职责进行交叉复核。

### 代码与测试补充

- **A 战斗内核及适配**：继续维护 `Battle.h`、`Combatant.h`、`Relic.h`、`BattleGameData.h`、`CoopBattleHost.h` 和联机意图解码边界，涉及数值溢出保护、铁壁生命周期、多段攻击上限及联机与单机内容约束一致性。应由 A 负责人复核规则语义和内核接口。
- **C 表现层**：`CharacterSelectScene` 的角色预览改为读取正式角色、牌组和卡牌目录，展示不同起始牌；`RewardScene` 增加地图场景创建失败后的独立重试入口，并保留奖励反馈，避免重试时重复结算。需要完整 Cocos Win32 构建和前台视觉验收。
- **D 冒险与存档**：检查点结构增加路径长度、节点范围、格式版本等校验；新局开始前清理旧存档槽，清理失败则停留在选角界面并允许重试，避免新局尚未产生检查点时“继续游戏”错误载入上一局。应由 D 负责人复核存档生命周期和恢复语义。
- **回归测试**：`tests/test_save_rest.cpp` 增加存档结构边界和失败原子性测试；`tests/test_net_coop.cpp` 对联机多段攻击上限增加边界覆盖。新增测试已入库，但不能仅凭源码存在认定已执行通过。

### main 基线同步

- PR #33 已于 2026-12-25 合入 `main`，PR #35 随后合入 `main`。
- 提交 `36fcd222e0109f597233373e26de83d41072e677` 将当前 `main` 合并进 `dev-partB`，保留 B 的 `CardLibrary.cpp/.h` 工程登记，同时同步 PR #35 的 Debug/Release `LocalDebuggerWorkingDirectory=$(OutDir)`，以及 PR #33 的 AI 留痕文件和联调说明。
- 同步后 `dev-partB` 已与 `main` 对齐（behind 0），后续提交继续留在 feature branch；merge base 为 `80068157f01147b8ff1fd5cce9afb64076c23d1f`。PR #34 仍为 Open、未合并。

### 当前验证边界

- 本轮没有对应最新 head 的 GitHub Actions workflow run；本对话没有执行 Windows/MSVC 编译、完整 Cocos Win32 Debug/Release 构建或 UI 视觉验收。
- 2026-12-20/21 的负责人验收反馈和较早提交上的测试结果属于历史证据，不自动覆盖 2026-12-25 之后新增的代码。
- 当前代码状态应标记为“已提交、待当前 head 复测”。合并前需要在原始 Cocos2d-x 3.17.2 SDK / Windows MSVC 环境运行完整 A/B/C/D 测试、单机流程、TCP 双进程与双机联机，并附对应 SHA 的原始日志。


## 2026-12-25：存档卡牌所属卡池一致性

- 复核发现，存档恢复虽然拒绝未知卡牌 ID，但仅检查卡牌是否存在；若存档牌组或奖励出现历史被修改为另一角色的专属卡，原逻辑仍会接受。该情况绕过了内容加载阶段对角色初始牌组/专属卡归属的约束。
- `RunState::restore` 现在要求存档牌组和奖励出现历史中的卡牌属于通用卡池，或属于当前存档角色的专属卡池；不符合时返回 `Incompatible`，并保持现有运行状态不变。
- `BattleGameData::beginBattle` 同步在战斗入口检查牌池归属，防止非 RunState 调用者直接构造包含其他角色专属卡的 `BattleInput`。
- `tests/test_save_rest.cpp` 增加跨角色专属卡出现在存档牌组和奖励历史中的拒绝测试；`tests/BattleGameDataTest.cpp` 增加直接战斗初始化拒绝跨角色专属卡的测试。
- **验证状态：**源码和测试已提交；尚未在 Windows/MSVC 或项目完整测试环境执行，当前 head 的回归仍待复测。


## 2026-12-25：内容目录提供器的非顺序销毁安全

- 复核发现，`CardLibrary` 原实现逐实例保存“上一个”全局遗物/特殊敌人提供器。若目录 A 先激活、目录 B 后激活，而 A 先于 B 销毁，B 销毁时会把全局提供器恢复到已销毁的 A，形成悬空上下文。
- 改为维护活动目录集合：激活时将目录置于活动序列末端；销毁时移除自身，并恢复仍存活的最近活动目录；全部退出后才恢复最初的外部提供器。
- 扩展 `testProviderScoping`，覆盖 A→B 激活、A 先销毁、B 后销毁的顺序，并分别检查遗物与特殊敌人提供器上下文。
- 提交：`c0670c5d32e245bdd00384057a2f3523392de311`。**尚未执行 Windows/MSVC 编译或测试**；该回归用例与当前 head 的完整 B/A/B/C/D 测试均待目标环境复测。


## 2026-12-25：B 模块独立 Windows 测试入口与当前提交

- 新增仓库根目录脚本 `run_b_tests.cmd`，在 VS x86 Native Tools 命令行中自动定位 Cocos2d-x 3.17.2 的 RapidJSON 头文件，编译并运行 `PartBContentTest.cpp`，将构建与运行日志保存在独立 TEMP 目录。
- 脚本设置 `PROJECTSTS_CONTENT_DIR` 指向仓库正式 `Resources`，并从仓库根目录执行，保证测试 fixture 与正式内容目录解析一致。
- 当前分支 head：`d64b3544bb6f8ecb5512b006d4696def5ec6d1df`；相对 `main@80068157f01147b8ff1fd5cce9afb64076c23d1f` 为 ahead 77 / behind 0。
- **验证状态：**仅新增测试入口脚本，尚未在 Windows/MSVC 实际执行。不得把脚本存在或源码审查视为 B 测试通过。


## 2026-12-25：内容目录加载失败的前台保护

- 针对旧评审 B-5 的最后一项风险，正式内容源加载失败仍通过 `std::invalid_argument` 抛出；之前虽已增加环境变量、EXE 目录和当前目录/父目录搜索，但选角、联机大厅和继续游戏入口尚未统一处理异常。
- 现在选角界面与联机大厅在内容加载失败时显示可返回主菜单的错误页；继续游戏路径捕获内容加载异常并通过菜单反馈提示检查存档与 `Resources` 目录，不再让异常逃出场景回调。
- 同步增强 `run_b_tests.cmd` 的 SDK 头文件目录识别，支持 `COCOS2DX_ROOT\\external\\json` 布局，并改用无尾反斜杠歧义的 `/Fo` 输出目录参数。
- 提交：`6f717aab1499ee5d1b1ab0d2ef5039613822bd9c`。
- **验证状态：**本轮只完成源码审查与提交；未执行 Cocos Win32 编译、前台场景验收或 B 测试脚本，待 Windows/MSVC 复测。


## 2026-12-25：跨模块改动范围更正与当前 head

此前报告中的“本轮不修改 A/C/D 业务”表述不准确，现更正如下。PR #34 实际包含：

- **A 战斗核心/遗物：** `Classes/Battle.h`、`Classes/Relic.h`，包括遗物开局护盾生命周期、敌人意图推进/数值边界等；这些规则必须由 A/规则负责人复核。
- **A/B 适配边界：** `Classes/adapters/GameData.h`、`BattleGameData.h`、`CoopBattleHost.h` 及相应测试，涉及角色连锁参数兼容、卡牌卡池归属和联机战斗输入。
- **C 场景：** `CharacterSelectScene.cpp`、`RewardScene.cpp` 等，涉及正式内容目录预览和场景切换失败重试。
- **D 冒险/存档：** `RunState.cpp`、`SaveManager.cpp` 及存档测试，涉及未知 ID 拒绝、恢复原子性、卡池归属与存档路径/结构校验。
- **D 网络/联机边界：** `CoopSession.cpp`、`NetProtocol.cpp` 等相关修订及测试，涉及联机协议范围和事件快照边界。

以上列出的是 PR 跨模块改动范围，不表示 B 可单方面决定 A/C/D 规则；对应模块负责人仍需审阅并确认。

当前分支状态（2026-12-25）：`dev-partB@d2794f378620ff702675d43339b731a16b5e2ba4`，相对 `main@80068157f01147b8ff1fd5cce9afb64076c23d1f` ahead 81 / behind 0。PR #34 Open、未合并。最新 head 无对应 Actions run；本轮未执行 Windows/MSVC、Win32 Debug/Release、完整 A/B/C/D 或双机联机测试。

最新追加提交 `6f717aab` 为内容加载失败时的选角/联机大厅错误页和继续游戏异常反馈；提交 `d2794f3` 更新本报告与台账。当前 head 的全部新增内容均待目标环境复测。


## 2026-12-25：联机房间内容依赖空指针防护

- 复核 `LobbyScene::Room` 构造边界时发现：公开构造函数直接解引用传入的 `GameData` shared_ptr，误传空指针会产生未定义行为。
- 在 `LobbyScene.h` 中增加构造前校验，空内容目录明确抛出 `std::invalid_argument`，不再执行空指针解引用。
- 提交：`395d5db0b91a6d643bbb70a0d6d432e79bbbdda5`。未执行 Windows/MSVC 编译或测试，当前状态为已提交、待复测。


## 2026-12-25：新局场景创建与旧存档清理顺序

- 复核 `CharacterSelectScene::startRun()` 时发现，旧流程先清理继续游戏存档，再调用 `MapScene::createScene()`。若地图场景创建失败，旧存档已不可恢复，而新局又没有成功进入地图。
- 调整为先创建目标地图场景；只有场景创建成功后才清理旧存档，清理成功后再执行 `replaceScene()`。地图创建失败时保留旧存档；清理失败时仍停留在选角界面并允许重试。
- 提交：`85c5a9727bedca263706b44f591776e56cdd7bac`。
- **验证状态：**完成源码差异检查并提交；未执行 Windows/MSVC、Cocos Win32 Debug/Release 或前台 UI 测试。该修复待目标环境复测，不标记 PASS。


## 2026-12-25：地图战斗入口失败后的重试恢复

- 审查 `MapScene::openBattle()` 发现，函数在读取 `battleInput()` 前隐藏“重试进入节点”按钮并设置 `opening_`；若战斗输入不可用，旧分支只清除 `opening_`，没有重新显示重试按钮，地图界面会失去再次进入战斗的入口。
- 现在该失败分支明确显示重试按钮，并给出可恢复提示；与战斗初始化失败、战斗场景创建失败分支的恢复行为保持一致。
- 提交：`ba4d6e9f088359789a59640f481b58c033861894`。
- **验证状态：**源码差异已提交；未执行 Windows/MSVC、Cocos Win32 或前台 UI 测试，待目标环境复测。


## 2026-12-25：选角开局异常后的界面恢复

- 复核 `CharacterSelectScene::startRun()` 时发现，随机种子生成、冒险初始化或目标场景创建若抛出异常，异常会直接穿过 Cocos 点击回调；同时 `starting_` 保持为 true、确认按钮保持禁用，选角界面无法继续操作。
- 现将开局过程置于异常保护中，捕获标准异常和未知异常；失败时恢复 `starting_` 与确认按钮，并向玩家显示错误信息。新局创建和旧存档清理的原有顺序不变。
- 提交：`e9feea406ea53e0fbf5d7ebc3b1c8f4f7b4f591c`。
- **验证状态：**已检查提交差异；未执行 Windows/MSVC、Cocos Win32 构建或 UI 异常注入测试，待目标环境复测。


## 2026-12-25：地图节点场景异常后的重试恢复

- 审查 `MapScene::openNode()` 发现，节点进入后创建战斗、篝火或宝箱场景/界面时若抛出异常，异常可能穿过 Cocos 点击回调；若异常发生在宝箱遮罩创建过程中，还可能留下半初始化的 `overlay_`，阻止后续重试。
- 现在对节点打开流程增加标准异常和未知异常保护；失败时清理已创建的宝箱遮罩引用、复位 `opening_`、重新显示“重试进入节点”按钮，并显示错误提示。战斗数据初始化若已成功，底层同一 battleId + 相同输入仍按现有幂等逻辑允许重试。
- 提交：`443af21b7f06982fefa560445c52185e8b341504`（节点打开异常恢复）；`bca91e820d7cc90f4d7dcdee2fe9f34c98979f8a`（显式包含异常声明头文件）。
- **验证状态：**已审查提交差异；未执行 Windows/MSVC、Cocos Win32 构建或 UI 异常注入测试，待目标环境复测。


## 2026-12-25：宝箱结算后地图重建失败的重试恢复

- 复核发现：宝箱领取/跳过已成功、但 `MapScene::createScene()` 返回空指针时，旧宝箱遮罩仍拦截触摸，地图级重试按钮不可达；原重试回调也没有处理已经回到 `MapSelect` 的结算状态。
- 修复：地图重建失败后移除宝箱遮罩、恢复地图反馈与重试按钮；重试回调在宝箱已结算且处于 `MapSelect` 时只重建地图并复用结算消息，不再次执行 `takeRelic/skipChest`，避免重复结算。
- 新增 `MapScene::retryMapAfterChest()`，对返回地图过程中的标准异常和未知异常进行恢复。
- 提交：`249bfc5b00785359fe9e384dc46bd320321861e2`。
- 验证：已完成远端源码修改与提交；未执行 Windows/MSVC、Cocos Win32 构建或 UI 故障注入，仍为待复测。


## 2026-12-25：奖励结算后的地图切换异常恢复

- 复核 `RewardScene::openMap()` 发现：奖励已领取/跳过后，地图创建若抛出异常会穿过 Cocos 点击回调；重试按钮也不会进入可用状态。
- 修复：地图切换前隐藏重试按钮；对标准异常和未知异常进行捕获，展示错误并恢复“重试返回地图”按钮。重复点击仅重试创建地图，不重复结算奖励。
- 提交：`bdc75f12fd08c520c73ef8bf1e1fbf0d83d3846e`。
- 验证：仅完成源码审查和远端提交，未执行 Windows/MSVC、Cocos Win32 或 UI 异常注入测试，待复测。


## 2026-12-25：二次异常路径与敌人特殊意图校验

- 进一步审查发现，上一轮宝箱重试修复只覆盖地图创建返回空指针，未覆盖 `MapScene::createScene()` 抛出异常的首次结算路径；篝火操作后的 `RestScene::openMap()` 也存在异常穿过 UI 回调的风险。
- `MapScene::resolveChest()` 现对地图重建过程增加标准/未知异常捕获，并在失败时复位打开状态、移除宝箱遮罩、恢复可触达的地图级重试按钮；宝箱结算只执行一次。
- `RestScene::openMap()` 增加异常捕获和 `openingMap_` 转场重入保护。篝火操作已提交后，地图创建失败可再次点击原操作入口重试，不会重复回血或删牌。
- 内容校验方面，修复 `parseSpecial()` 对岩甲兽咆哮回退意图只解析却不校验的问题；回退意图必须是合法攻击。掘地和眩晕特殊意图除检查类型与语义外，还限制为各自允许的字段，避免忽略的攻击参数混入特殊意图。
- `PartBContentTest` 增加非法 roarFallback 和带多余伤害字段的 burrow 意图负向用例。
- 提交：`19ce8fa162fc43a042b2a4593e13be70dacbde29`、`6f0373fd95ab16df42245a4b2f3557531cbfde88`、`6aafaef8485f64bd414e514d04e7d04bdb4084f6`。
- **验证状态：**已完成远端源码复核和差异检查；未执行 Windows/MSVC 编译、B 测试或 Cocos UI 故障注入，均待当前 HEAD 复测。


## 2026-12-25：结算提交与地图转场的二次保护

- 宝箱：将显示文案预构造移到 `takeRelic/skipChest` 之前；只有操作成功后才移动写入 `chestResult_`。若文案构造失败，宝箱仍保持未结算，可安全重试；若存档步骤抛出异常，已提交结果仍可继续返回地图，不会重复领取。
- 奖励：在执行 `chooseReward/skipReward` 前预构造结算文案；成功后移动提交文案，并捕获存档异常。避免奖励已提交后因后续字符串构造异常导致 `resolving_` 永久锁定。
- 提交：`5d52d2a1584f1d6482c872dbf7c981e6b53b58cd`。尚未执行 Windows/MSVC 或 UI 故障注入测试，待复测。


## 2026-12-25：继续游戏与篝火存档异常保护

- `MainMenuScene::loadAdventure()` 现在捕获读取存档后的地图场景创建/压栈异常，继续游戏失败时保留主菜单并给出错误反馈。
- `RestScene::apply()` 在篝火动作提交后捕获存档异常，再继续执行可重试的地图返回流程；不会因写档异常导致 UI 回调直接退出。
- 提交：`21c52241fa26ef77c0b1cf39fc05d8516af69725`。未执行 Windows/MSVC、Cocos Win32 或 UI 异常注入测试，待复测。


## 2026-12-25：Schema 字符串上界与无 properties 对象约束

- 二次审查发现 `validSchemaNode()` 已接受 `maxLength`，但 `validateSchema()` 只执行 `minLength`，导致超长字符串可通过已声明的 Schema 上界；现补齐 `maxLength` 数据校验。
- `additionalProperties:false` 原先只在 Schema 同时存在 `properties` 时执行；现将额外字段检查提升到对象级。没有 `properties` 时，所有对象成员均按未声明字段拒绝。
- `PartBContentTest` 新增两项负向用例：卡牌 ID 超过 Schema `maxLength`，以及没有 `properties` 的对象 Schema 声明 `additionalProperties:false`。
- **验证状态：**完成远端源码级修改和静态差异检查；未执行 Windows/MSVC `run_b_tests.cmd` 或 A/B/C/D 全量测试，待当前提交在目标环境复测。


## 2026-12-25：单机与联机角色连锁配置边界

- 两个战斗适配器原先仅在 `chainChance > 0` 时才调用内核 `configureChainCast()`。NaN/负概率或概率为 0 但 `maxChain` 为负数等异常配置会绕过验证。
- 单机 `BattleGameData` 与双人 `CoopBattleHost` 现无条件调用内核配置校验；合法关闭配置（0 概率、0 次）仍然通过。
- `BattleGameDataTest` 与 `CoopNetworkBridgeTest` 各新增 NaN、负概率、负连锁次数三种负向用例，并验证失败后相同 battleId 可正常重试。
- **验证状态：**完成源码修改与差异核查；未执行 Windows/MSVC 测试，待 `run_b_tests.cmd` 及 A/C/D 联调复测。


## 2026-12-25：双玩家多敌人联机事件 ID 映射回归

- 新增 CoopNetworkBridgeTest::testMultiEnemyNetworkIdMapping，使用两名玩家、两名敌人的显式遭遇验证协议 ID 与战斗内核 ID 的双向映射。
- 覆盖 P2 出牌/伤害事件（source=1）、第二名敌人作为目标（target=3）、第二名敌人行动事件（source=3），以及敌人对两名玩家造成伤害时的 target=0/1。
- 该测试锁定 D 协议约定：玩家 ID 为 0/1，敌人 ID 为 2+i；内核敌人 ID 为 1+i，P2 内核 ID 随敌人数变化。
- **验证状态：**新增回归测试源码并完成差异核查；未在 Windows/MSVC 环境执行，待 `run_b_tests.cmd` 与联机集成测试复测。


## 2026-12-25：单机与联机事件日志 gap 语义统一

- 复核发现此前联机适配器已在 gap=true 时停止返回残留事件，但单机 BattleGameData::eventsAfter() 仍会返回最多 200 条保留后缀，导致同一游标接口的恢复语义不一致。
- 单机适配器现与 CoopBattleHost 一致：检测到游标落后或超前时，只返回 firstAvailable、nextCursor、revision 等恢复元数据，事件列表保持为空；调用方必须先用完整 battleView() 替换状态，再从有效游标继续读取。
- 更新 BattleGameDataTest::testEventCursor：gap 场景断言不返回部分事件，同时验证边界游标 firstAvailable-1 仍可获取完整连续事件区间。
- **验证状态：**已完成远端源码修改及差异审查；未执行 Windows/MSVC run_b_tests.cmd 或 A/C/D 全量测试，待当前 head 复测。


## 2026-12-25：Cocos 场景初始化异常时释放半成品对象

- 复核地图、奖励与篝火场景的异常恢复路径时发现：三个 `createScene()` 工厂在调用 `init()` 前使用裸 `new`；若 `init()` 在创建节点/控件过程中抛出异常，调用方虽然能捕获异常并恢复界面，但工厂内的半初始化 Scene 对象不会被释放。
- 为 MapScene、RewardScene、RestScene 的工厂补充异常清理：`init()` 返回 false 时仍按原逻辑删除并返回 nullptr；若抛出任何异常，先 delete 半初始化对象，再重新抛出，让上层原有恢复逻辑继续处理。只有初始化成功才加入 autorelease pool。
- **验证状态：**已推送并复核三个工厂的源码差异；未执行 Windows/MSVC、Cocos Win32 Debug/Release 构建或 UI 异常注入，待目标环境复测。此项不是测试通过声明。


## 2026-12-25：场景工厂异常清理与结果页存档提交时机

- 为 MainMenuScene、LobbyScene、ResultScene、BattleScene 的 `createScene()` 工厂补充与地图/奖励/篝火场景一致的异常清理：初始化失败返回空指针；初始化抛异常时释放半初始化场景后继续向上传播；成功后才进入 autorelease pool。
- 修正 ResultScene 的存档清理时机：此前 `init()` 构建结果页时就调用 `onReturn`，可能在玩家尚未离开结果页时提前清除结束对局存档；现在改为用户点击“返回主菜单”时才执行。清理失败或抛出标准/未知异常时保留结果页并显示错误，允许用户重试。
- 加固 BattleScene::createCoopScene：校验 localSlot 必须为 0 或 1；捕获联机战斗场景准备阶段（数据适配器创建、初始 Started notice 校验、后续 notice 应用和渲染）中的异常，返回空指针交由 LobbyScene 既有失败离开流程处理，避免异常从 Cocos update 回调逃逸。
- **验证状态：**已完成远端源码差异复核；未执行 Windows/MSVC 编译、Cocos Debug/Release、结果页存档故障注入或 TCP 双进程/双机联机测试，待目标环境复测。


## 2026-12-25：联机运行期通知与场景转场异常隔离

- `BattleScene::update()` 现在分别保护网络 `poll()` 和后续通知应用/重绘；发生异常时停止战斗相关调度、清理特效并退出到大厅错误遮罩，避免 Cocos 帧调度回调被异常穿透。
- `BattleScene::completeBattle()` 对完成回调（创建并切换回联机大厅）增加异常隔离；转场准备失败时恢复结果页交互并提示重试，不让定时结算回调直接终止程序。
- `LobbyScene::update()` 保护轮询异常；`openBattle()` 防止重复转场，并把战斗场景准备/Director 替换失败收敛到大厅退出恢复路径。
- `LobbyScene::updateControls()` 对本地玩家槽位增加双边界校验，非法槽位不再访问固定长度数组，并禁用准备操作、显示恢复提示。
- **验证状态：**已推送并逐段复核改动；未运行 Windows/MSVC、Cocos Debug/Release、异常注入或 TCP 双进程/双机联机测试，待目标环境复测。


## 2026-12-25：大厅交互回调的二次边界校验

- “准备/取消准备”按钮回调不再仅依赖按钮是否处于 enabled 状态；执行时再次检查房间阶段及 localSlot 的完整数组边界，避免状态切换或异常状态下通过 `at()` 抛出越界异常。
- “开始战斗”回调增加场景有效性/转场状态检查，并隔离随机种子生成异常，向界面显示可恢复错误。
- **验证状态：**远端源码复核完成；未执行 Windows/MSVC 或 Cocos UI 自动化/手工故障注入，待复测。


## 2026-12-25：联机 Session 重用回归测试

- 新增网络回归用例 N9：同一对 `CoopSession` 在已建立房间并启动战斗后，双方执行 `leave()`，再由原 host 对象重新监听、原 guest 对象重新加入。
- 用例检查旧战斗快照被清空、房间阶段回到 Offline、新房间角色/准备状态不继承旧值，并验证重新选择角色及双方准备可正常完成。
- N9 已注册到网络测试组；**尚未在 Windows/MSVC 环境编译或运行，测试结果待复测，不标记 PASS。**


## 2026-12-25：断线清理顺序与异常断线后 Session 复用

- CoopSession::Impl::close() 现在先关闭 server/client transport、复位房间与待配对快照状态，再请求战斗桥接层放弃旧战斗；即使后续战斗清理抛出异常，也不会阻止 socket 关闭和 Session 回到 Offline。
- 清理时同步复位 pendingStart、心跳时间戳与连接标志，避免下一轮 host/join 复用旧会话的瞬时状态。
- 新增 N10：在真实 TCP loopback 联机战斗中模拟 guest 主动突然离开，等待 host 通过断线路径进入 Offline，再复用原 host/guest 对象重新建房、加入、选择角色和准备。用例同时锁定 lost() 保留最后完整快照供 UI 显示、而重新 host() 必须清除旧快照的语义。
- **验证状态：**已完成远端源码级修改和差异检查；N10 尚未在 Windows/MSVC 环境编译或运行，需与 N9 一并复测。此提交不代表测试通过。


## 2026-12-25：tick 异常边界与战斗结算重试提示

- `CoopSession::Impl::tick()` 将 transport poll、注入时钟读取、消息处理、心跳和超时检查统一纳入异常边界；协议结构错误继续报告 `Invalid peer message`，其他标准/未知异常统一触发 Disconnected 并执行 close，避免留下半活跃 Session。
- 新增 N11：注入一个会抛出 `std::runtime_error` 的 Clock，确认 `poll()` 不向调用方泄漏异常、Session 回到 Offline、产生 Disconnected 通知，且后续 leave() 幂等。
- `BattleScene` 的结算按钮在完成回调失败后明确显示“重试返回大厅”或“重试结算”；重试仍调用原完成路径，成功后清除失败标记。失败路径保留结果页面和交互入口。
- **验证状态：**已完成远端源码修改和静态差异核查；N11 尚未编译/运行，Cocos 按钮文案及失败重试需在 Win32 前台实测。不可视为测试通过。


## 2026-12-25：Join 初始化异常回滚

- 进一步检查发现注入时钟不仅在 tick() 中调用，也在 `CoopSession::join()` 建立 Connecting 状态后立即调用；若时钟抛异常，原实现会让异常逸出并遗留已打开的 client transport。
- `join()` 现对初始化时钟读取增加回滚：关闭底层 client、恢复 Offline 并返回 `BadResult`，不向调用方泄漏异常。
- 新增 N12：使用真实 TCP loopback listener 和抛异常的 Clock，验证 join 返回失败、Session 回到 Offline、后续 leave() 可重复调用。
- 同时整理 tick() 的函数/Impl 结束括号格式，便于后续编译审查。
- **验证状态：**源码级核查完成；N11/N12 仍待 Windows/MSVC 编译运行。


## 2026-12-25：单调时钟回退防护

- `CoopSession::tick()` 在计算超时与心跳间隔前验证当前时钟不早于 `lastRx` / `lastPing`，避免 `uint64_t` 无符号减法下溢把时钟回退误判为巨大经过时间。
- 时钟回退作为运行期时钟故障抛入既有异常边界，统一触发 `Disconnected`、关闭 transport 并复位房间状态。
- 新增 N13：使用真实 TCP loopback listener，注入 join 初始化读数 100、首次 poll 读数 99，验证异常不向调用方泄漏、Session 回到 Offline 并产生断线通知。
- **验证状态：**源码与测试已修改，尚未在 Windows/MSVC 环境编译运行；N11–N13 均待复测。


## 2026-12-26：Host 战斗启动与发布异常回滚

- 复核 CoopSession 的 start() / act() 与 publish() 调用链发现：publish() 会调用战斗桥接层快照/事件接口并进行协议打包；这些步骤若抛出异常，原先只有 tick() 的网络轮询入口具备统一异常边界，而本地 Host 的 startBattle() / playCard() / endTurn() 会直接向 UI 调用方泄漏异常。
- start() 现将桥接层启动与首帧发布纳入同一异常边界。发生异常时先登记本次 battleId，再走 lost() / close()，确保即使核心战斗已经创建，也会尝试 abandon 对应战斗并关闭会话，不留下大厅状态与活动战斗错配。
- act() 现将核心操作与后续发布纳入异常边界；若操作已改变核心状态但快照/事件打包失败，Session 会统一断线清理，而不是继续以旧 revision 接受下一条操作。
- 标准异常与未知异常均返回 BadResult，并产生 Disconnected 通知；协议格式错误仍由 tick() 原有 BadMessage 路径处理。
- 验证状态：完成源码差异检查与文档同步；当前环境未执行 Windows/MSVC 编译、网络测试或异常注入。该修复已提交、待目标环境复测，不标记 PASS。现有公开接口未提供可注入的 Bridge，故本轮没有伪造桥接层异常测试。


## 2026-12-26：Guest Snapshot/EventList 配对协议回归

- 新增网络测试 N14，使用真实 TCP loopback 与伪 Host 发送协议帧，覆盖没有 Snapshot 就收到 EventList、首个 Snapshot 尚未配对时重复收到 Snapshot、成功提交后重复收到 EventList、Snapshot 暂存但 EventList 到达前连接断开四类异常序列。
- 验证异常序列触发 Disconnected 并回到 Offline；重复消息不得覆盖已提交的最后有效快照；配对中断线不得产生 Started 通知或公开半成品快照。
- 本轮只增加协议回归测试，没有改变运行时协议行为；测试用于锁定 onGuest() 的 pending 门禁及 close() 清理路径。
- **验证状态：**N14 已添加并注册，尚未在 Windows/MSVC 环境编译或运行；不能标记 PASS。需与 N8–N13 一并执行网络测试及 A/B/C/D 全量回归。


## 2026-12-26：Host/Guest 终局回大厅后重开战斗回归

- 新增网络测试 N15，使用真实 TCP loopback、同一对 CoopSession 和确定性单击杀遭遇，完整执行首局开始、终局、双方收到 BattleEnd/Room 并回到 Lobby、重新准备、第二局开始。
- 检查首局结算后双方准备标志均清零；第二局使用新的递增 battleId、revision 从 1 重新开始、won 为空、activeSlot 正确，并且双方都收到属于第二局的 Started 通知。
- 该用例针对同一 TCP 消息流中的 Snapshot/EventList/BattleEnd/Room 顺序，以及旧战斗终局状态不得污染下一局的生命周期边界。
- **验证状态：**N15 已添加并注册，尚未在 Windows/MSVC 环境编译或运行；需与 N8–N14 一并复测，不标记 PASS。


## 2026-12-26：旧战斗终局通知不得污染新战斗

- 新增网络测试 N16，使用真实 TCP loopback 与伪 Host，按协议顺序完成 battleId=77 的终局快照/事件配对、BattleEnd 和 Room 回大厅，再开始 battleId=78。
- 在 Guest 已提交第二局 revision 1 后，注入属于第一局的延迟 BattleEnd，验证其被识别为非法消息并断开连接。
- 同时验证断线后仍保留第二局最后一份完整快照（battleId=78、revision=1、未结算），不会被旧终局通知覆盖或错误结算。
- **验证状态：**N16 已添加并注册，尚未在 Windows/MSVC 环境编译或运行；需与 N8–N15 一并复测，不标记 PASS。


## 2026-12-26：Guest Room 大厅状态语义校验

- 检查 Guest 的 Room 入站路径发现：原实现只校验字段数量/类型，未验证角色 ID 是否存在于本地角色目录，也允许空角色槽位携带 ready=true；这会把无效大厅状态暴露给上层界面。
- CoopSession::Impl::onGuest() 现要求每个非空角色 ID 均能在当前 GameData 目录中解析，并要求 ready 槽位必须已有角色；空角色且未准备仍合法，双方选择相同角色仍合法。
- 新增 N17，使用真实 TCP loopback 伪 Host 分别发送未知角色 ID 和“空角色 + ready=true”，验证 Guest 断开并回到 Offline，不发布无效房间状态。
- **验证状态：**代码与回归用例已提交；尚未在 Windows/MSVC 环境编译或运行，N17 及 N8–N16 仍待复测，不标记 PASS。


## 2026-12-26：Guest API 阶段门禁与过期操作快速拒绝

- 检查发现 Guest 的大厅操作和战斗操作共用只检查 peerConnected 的通用发送队列，导致错误阶段的命令仍会被排入 TCP 发送队列，依赖 Host 后续拒绝。
- 新增 queueLobby()，Guest 的 selectCharacter()/ready() 只有在 Lobby 阶段才能排队；Guest 的 playCard()/endTurn() 只有在 Battle 阶段且本地已发布快照的 battleId/revision 匹配、战斗未终局时才排队。
- Host 的 act()/lobbyAction() 权威校验保持不变；本地门禁只是减少无效网络请求，不取代 Host 对角色、回合和卡牌合法性的判断。
- 新增 N18，覆盖 Guest 在 Lobby 发战斗操作、在 Battle 发大厅操作，以及 battleId/revision 过期时的快速拒绝，并检查 Host 快照不被这些调用改变。
- **验证状态：**源码改动和提交差异复核完成；N18 及此前 N8–N17 尚未在 Windows/MSVC 环境编译运行，待复测，不标记 PASS。
