# AI 使用台账 · Issue #20 模块 B 正式内容系统

| 日期 | 关联任务 | 工具与用途 | 验证及人工复核 |
| --- | --- | --- | --- |
| 2026-12-20 | [#20](https://github.com/CNnx686/projectSTS/issues/20) · [PR #34](https://github.com/CNnx686/projectSTS/pull/34) · `dev-partB` | ChatGPT 辅助审阅 B JSON/Schema/加载器与《数据格式.md》的一致性，提出并协助实现严格语义校验及负向测试，整理 AI 使用报告。 | 本轮新增代码尚待 Windows/MSVC 原始 SDK 环境重新编译运行；此前 10 组 PASS 对应修改前版本，不作为本轮验收结论。需人工审阅代码差异并附最新 SHA 的测试日志。详见 [AI 使用报告](../issue-20-part-b-content.md)。 |

| 2026-12-21 | [#20](https://github.com/CNnx686/projectSTS/issues/20) · [PR #34](https://github.com/CNnx686/projectSTS/pull/34) · `dev-partB` | ChatGPT 辅助补充 `PartBContentTest` 的合作战斗集成回归，验证 `CoopBattleHost` 读取 `characters.json` 中的 `chainChance/maxChain`，并同步更新测试报告。 | 新增测试尚未编译运行，状态为待复测；不得把预期 12 组通过写成实际结果。 |

| 2026-12-21 | [#20](https://github.com/CNnx686/projectSTS/issues/20) · [PR #34](https://github.com/CNnx686/projectSTS/pull/34) · `dev-partB@91f393be` | 项目负责人确认最新提交上的 B 复测通过，覆盖当前 12 组 `PartBContentTest`（含合作战斗 JSON 连锁配置回归）。 | 记录为负责人确认 PASS；本对话未收到原始构建日志/测试输出，需补充日志附件以形成完整可审计证据。 |

| 2026-12-23 | [#20](https://github.com/CNnx686/projectSTS/issues/20) · [PR #34](https://github.com/CNnx686/projectSTS/pull/34) · `dev-partB@e6dca8c9` | ChatGPT 辅助分析独立审查反馈并修改敌人意图索引、旧版莱恩利连锁兼容、资源目录定位、卡牌目录扩展、Schema/语义校验、遗物规范 ID 归一化和内容提供器生命周期。 | 源码已提交；当前 head 无 Actions 运行记录，未完成 Windows/MSVC 原样 SDK 复测。所有新增修复待完整 A/B/C/D 回归，不能标记 PASS。 |

| 2026-12-23 | [PR #34](https://github.com/CNnx686/projectSTS/pull/34) · `dev-partB@8cce788a` | ChatGPT 辅助补充缺失敌人意图字段、Schema 形状、卡牌追加、角色协议字段边界、奖励排除和遗物别名的回归测试；调整内容提供器作用域测试以验证恢复此前 provider。 | 测试代码已提交，未在 Windows/MSVC 环境执行；所有新增用例待复测。 |

| 2026-12-23 | [PR #34](https://github.com/CNnx686/projectSTS/pull/34) · `dev-partB@3afdbb13` | 更新审查修复后的最终 head 记录，补充缺失敌人意图字段校验和扩展回归用例说明。 | 当前 head 无 GitHub Actions 运行记录；Windows/MSVC 原样 SDK 复测待执行。 |

| 2026-12-23 | [PR #34](https://github.com/CNnx686/projectSTS/pull/34) · `dev-partB@af582fa8` | 强化轻量 Schema 子集的结构和约束合法性预检查，修复 RapidJSON `GetInt()` 对超范围无符号整数的潜在断言，并补充非法 Schema 约束与整数溢出回归测试。 | 已提交，尚未在 Windows/MSVC 执行。 |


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


## 2026-12-25：后续代码审查、UI/存档修复与基线同步

- 在 `CharacterSelectScene` 中将角色预览、起始牌组示例卡改为读取正式内容目录；在 `RewardScene` 中补充地图切换失败后的重试路径，避免重复结算奖励。
- 修复新局启动前未清理旧存档槽的边界：清理失败时不进入新局，并允许用户重试。
- 补充存档结构边界与联机多段攻击上限测试；这些新增测试尚未在本轮 Windows/MSVC 环境执行。
- 将 `main` 合并进 `dev-partB`，同步 PR #33、#35 的已合入变更；双父提交为 `36fcd222e0109f597233373e26de83d41072e677`。合并过程中保留 `CardLibrary.cpp/.h` 工程登记，并纳入 PR #35 的输出目录工作目录设置。
- 当前分支随后继续更新文档；本轮没有最新 head 的 Actions 运行记录，也没有 Windows/MSVC、完整 Cocos Win32 或前台视觉测试证据。以上改动均为“已提交、待当前 head 复测”，不得标记 PASS。


## 2026-12-25：存档卡牌所属卡池校验

- ChatGPT 辅助审查存档恢复与战斗初始化边界，发现存档只验证卡牌 ID 存在，未验证专属卡是否属于当前角色。
- 在 `RunState::restore` 与 `BattleGameData::beginBattle` 增加通用/当前角色卡池归属检查，并补充跨角色专属卡存档和直接战斗初始化负向测试。
- 仅完成源码和测试提交；本轮未执行 Windows/MSVC 或完整 A/B/C/D 测试，结果待复测。


## 2026-12-25：内容目录提供器生命周期修复

- 修复多个 `CardLibrary` 实例交错销毁时可能恢复已销毁目录上下文的问题。
- 全局提供器现在按仍存活的活动目录集合恢复；新增非栈顶目录先销毁的 `testProviderScoping` 回归检查。
- 代码已提交，未在本轮 Windows/MSVC 环境执行；不得标记 PASS。


## 2026-12-25：B 模块独立 Windows 测试入口

- 新增 `run_b_tests.cmd`，统一处理 MSVC 编译器检测、Cocos2d-x 3.17.2 RapidJSON 头文件定位、正式内容目录环境变量、独立临时日志和测试退出码。
- 入口覆盖 `PartBContentTest.cpp`、`DefaultContentSource.cpp` 与 `CardLibrary.cpp` 的独立编译运行。
- 当前尚未在 Windows/MSVC 环境实际执行；需项目负责人运行脚本并回传构建/运行日志。


## 2026-12-25：内容加载异常的 UI 安全路径

- 选角与联机大厅在创建正式 GameData / 内容源失败时显示错误说明和返回按钮；继续游戏在构造 AdventureSession 时捕获内容源异常并反馈可恢复错误，不再让异常逃出 UI 回调。
- `run_b_tests.cmd` 增加对 `COCOS2DX_ROOT\\external\\json\\document.h` 布局的识别，并调整 MSVC 对象输出目录参数。
- 提交 `6f717aab1499ee5d1b1ab0d2ef5039613822bd9c`。本轮未执行 Windows/MSVC 构建或测试，不标记 PASS。


## 2026-12-25：跨模块范围披露与当前 head 校正

- 更正 AI 使用报告中“不修改 A/C/D 业务”的旧表述。PR #34 实际涉及 A 战斗核心/遗物与适配接口、C 角色预览/奖励场景、D RunState/SaveManager/联机协议及其测试；规则解释由对应模块负责人确认。
- 更新当前 head 为 `d2794f378620ff702675d43339b731a16b5e2ba4`（相对 main ahead 81 / behind 0）。
- 补充内容加载异常 UI 安全路径提交 `6f717aab` 的范围。
- 当前 head 无 Actions run，未执行 Windows/MSVC 或完整 A/B/C/D 测试；所有后续提交均待复测。


## 2026-12-25：联机房间内容依赖空指针防护

- `LobbyScene::Room` 现在在初始化 `CoopSession` 前验证 `GameData` 非空；空指针输入抛出明确异常，避免解引用未定义行为。
- 已提交 `395d5db0b91a6d643bbb70a0d6d432e79bbbdda5`。本轮未执行 Windows/MSVC 编译或运行测试，待目标环境复测。


## 2026-12-25：新局切换前保留旧存档

- `CharacterSelectScene::startRun()` 原先在创建 `MapScene` 之前清理旧继续游戏存档；若地图场景创建失败，会同时失去旧存档且无法进入新局。
- 改为先创建地图场景，再清理旧存档，最后切换场景。创建失败保留旧存档；清理失败不切换场景并允许重试。
- 提交：`85c5a9727bedca263706b44f591776e56cdd7bac`。尚未在 Windows/MSVC/Cocos Win32 环境执行编译、测试或 UI 验收。


## 2026-12-25：战斗入口不可用时恢复重试按钮

- `MapScene::openBattle()` 在隐藏重试按钮后若 `battleInput()` 返回空，原逻辑没有恢复按钮，可能使玩家停留在无法继续操作的地图界面。
- 失败分支现重新显示“重试进入节点”按钮并提示可重试或返回主菜单。
- 提交：`ba4d6e9f088359789a59640f481b58c033861894`。尚未执行 Windows/MSVC/Cocos Win32 编译、测试和 UI 验收。


## 2026-12-25：选角开局异常恢复

- `CharacterSelectScene::startRun()` 现在捕获开局流程中的标准异常和未知异常，失败时恢复确认按钮和场景状态，避免异常逃出点击回调后界面永久禁用。
- 保留“先创建地图场景、再清理旧存档、最后切换场景”的数据保护顺序。
- 提交 `e9feea406ea53e0fbf5d7ebc3b1c8f4f7b4f591c`；尚未执行 Windows/MSVC、Cocos Win32 编译和 UI 异常路径测试。


## 2026-12-25：地图节点打开异常恢复

- `MapScene::openNode()` 现在捕获节点场景/宝箱界面创建过程中的标准异常与未知异常；失败时清理可能半创建的宝箱遮罩、复位打开状态、恢复重试按钮并显示错误。
- 同一战斗输入的 beginBattle 幂等语义允许战斗场景创建失败后再次打开，不需要生成新的 battleId。
- 提交 `443af21b7f06982fefa560445c52185e8b341504`、`bca91e820d7cc90f4d7dcdee2fe9f34c98979f8a`。尚未执行 Windows/MSVC、Cocos Win32 或前台 UI 测试。


## 2026-12-25：宝箱结算后的地图重试入口

- 修复宝箱结算成功但地图场景创建失败时，遮罩未关闭导致重试按钮被遮挡、且原回调无法在 `MapSelect` 阶段重建地图的问题。
- 重试时复用已记录的 `chestResult_`，不重复领取/跳过宝箱；新增 `retryMapAfterChest()` 并恢复失败后的按钮状态。
- 提交 `249bfc5b00785359fe9e384dc46bd320321861e2`。仅源码检查与远端提交，尚未运行 Windows/MSVC、Cocos Win32 或 UI 故障注入测试。


## 2026-12-25：RewardScene 返回地图异常保护

- `RewardScene::openMap()` 对地图创建/切换增加标准异常与未知异常捕获，失败后恢复“重试返回地图”按钮；不会重复领取或跳过奖励。
- 提交 `bdc75f12fd08c520c73ef8bf1e1fbf0d83d3846e`。仅源码检查和提交，未执行 Windows/MSVC、Cocos Win32 或 UI 故障注入测试。


## 2026-12-25：二次源码复核补充

- 修复宝箱结算后首次创建地图抛出异常时未恢复 UI 的问题；失败时移除遮罩、复位转场状态并显示地图级重试按钮。
- 篝火操作后的地图创建增加标准/未知异常捕获及转场重入保护；已提交的回血/删牌操作不会因重试而重复执行。
- 加强敌人特殊意图语义：咆哮回退必须是合法攻击；掘地/眩晕意图仅允许各自的合法字段，增加非法 JSON 负向用例。
- 提交 `19ce8fa162fc43a042b2a4593e13be70dacbde29`、`6f0373fd95ab16df42245a4b2f3557531cbfde88`、`6aafaef8485f64bd414e514d04e7d04bdb4084f6`。
- 未执行 Windows/MSVC 编译或测试；当前状态为源码已提交、待目标环境复测。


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
