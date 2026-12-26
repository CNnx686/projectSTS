# 敌人内容 ID 与候选包校验

2026-12-26 · [#37](https://github.com/CNnx686/projectSTS/issues/37) · [#38 前端资源约定](https://github.com/CNnx686/projectSTS/issues/38) · [验证记录](ai/issue-37.md)

## 调用契约

`sts::GameData`、`BattleGameData`、`BattleView`、`CoopBattleHost`、`CoopBattleSnapshot`、`sts::net::CoopSession` 和 `sts::net::CoopSnapshot` 提供同一个只读查询。

```cpp
std::string enemyContentId(std::uint64_t battleId, int unitId) const;
```

- 单机按当前 `data.enemyContentId(view.battleId, unit.id)` 查询。保存了旧视图时可直接用 `view.enemyContentId(view.battleId, unit.id)`。
- 联机处理 `Started` 或 `Updated` 时，用 `notice.snapshot->enemyContentId(notice.battleId, unit.id)`。同一轮 `poll()` 可能给出多批通知。每批都有独立的只读快照，包含该版本的键，包括 `gap` 和结算批次。
- 纯重绘用本次渲染的快照。会话入口只查最后完整发布的一批。主动离房清空当前状态，被动断线保留最后发布的快照。旧通知不随之后的轮询、换局或离房变化。
- 未开战、战斗编号为 0 或不匹配、玩家、未知实例、旧包、无键的固定遭遇都返回空串。已死亡敌人仍属于当前快照。空串或不认识的内容键由前端清单选占位，禁止把对端输入直接拼成路径。

`DefaultContentSource` 从当前目录的 `EnemyDefinition::id` 取值，将其放入 `CoreEncounterEnemy::enemyContentId`。适配器成功开战时一并提交实例号、展示名和键。失败不覆盖已发布状态。UI 和协议层均不需要根据名字、位置、随机种子或敌人种类猜键。自定义内容源可提供任意新键。原 B 加载器已有的目录、顺序和规则限制不变，图片不参与加载、开战或存档验证。

## 协议决策记录

[W3 基线](https://github.com/CNnx686/projectSTS/tree/fccf8d9fb1bb8a980b7c94054ba166b26987b44f) 的 `Reader::done()` 拒绝剩余字段。单敌后若有字段，旧读者先把它解析为 1–3 个额外敌人的数量。新增消息类型也会被旧 `NetProtocol` 拒绝。每帧负载 3 字节至 1 MiB、至多 4096 个字段，队列上限为 4 MiB 和 2048 帧。普通 `Reader::str` 上限为 256 字节。保留这些检查。

采用访客单向声明读取能力。旧房主接受恰好一个非空 Hello 字符串，读完便丢弃。新访客发送单字段 `Player 2|enemyContentId/1`，新房主只在完全匹配时启用扩展，关闭连接时清除能力。单向传输无需额外确认帧。旧客及其他 Hello 继续收到原格式。

新房主可在 `StartBattle` 和 `Snapshot` 的完整旧布局后追加一个 `enemyContentId/1` 标记，随后按本帧敌人顺序写每个实例的一个字符串。无键时可省略整个扩展。混合遭遇保留空字段，发送端将超过 256 字节的可选键降为空串，不截断。接收端逐个读取并严格要求读完，拒绝未知标记、少字段、多字段或超长输入。每帧重新构建映射，缺键不会沿用上批。仅在配对的 `EventList` 通过战斗号和版本校验后发布。其余消息格式不变。

| 房主 | 访客 | 访客观察到的结果 |
| --- | --- | --- |
| 旧 | 旧或新 | 正常同步，新访客查到空串 |
| 新 | 旧 | 使用旧布局，房主本地保留键 |
| 新 | 新 | 当前遭遇的键或空串 |

### 发布前的数值校验

声明能够读内容 ID 不会提高数值上限。区间生命值在战斗内核抽样后才乘 1.8 并向上取整，持久盾也会多次累积。房主在第一帧入队前，使用客端的快照和事件读法校验计算后的整批数据。双方沿用下列边界。

- 生命上限为 1–1,000,000，当前生命不超过上限。临时盾和持久盾分别为 0–1,000,000。每单位状态至多 512 项，力量下限为 −3，其他状态非负，上限均为 1,000,000。
- 每批至多 256 个事件。来源和目标在 −1 到最后一个敌人编号之间，数值范围为 −1,000,000 到 1,000,000，仅力量减益允许负数。吸收值为 0–2,000,000。事件和快照的战斗号、版本必须相同。
- 发生越界时，房主按已有断开流程放弃内核战斗，返回或通知 `BadResult`。本次不发布事件，不推进发布游标。客端观察到连接关闭。双方保留各自最后完整发布的快照，初始失败时没有新快照。旧局无法继续出牌或结束回合，重新建房后首批从版本 1、事件游标 0 开始。原版房主未包含这项修复。

### 独立复测

从仓库根目录，在 x86 Native Tools 命令提示符执行。需要 Python 3.12+、Git、本地可读的 W3 提交、原样 SDK 和 PATH 中的 UCRT64 GCC。驱动各自链接两棵树的真实生产代码，使用临时目录和本机 TCP 动态端口，不打开游戏窗口。每种新旧组合各跑两场，每场核对开战和两端轮流结束回合共三个版本。另由 Python 独立组帧检查旧读者拒绝扩展和新读者拒绝四种非法尾部。

```bat
set "COCOS2DX_ROOT=D:\projectSTS-dependencies\cocos2d-x-cocos2d-x-3.17.2"
python tests\coop_interop.py --compiler cl
python tests\coop_interop.py --compiler g++
```

每次还会测试两种非法事件和八组数值边界。新房主分别搭配旧客和新客，区间生命取 555554–555555 或 555556–555557，持久盾取两次遁地的合计 1000000 或 1000001。区间配置只写入临时副本。独立 `StageABridgeTest.cpp` 另检查失败后同一对会话退出并重开的行为。

## 制作候选包

正式校验需要 #38 的 `Resources/art/ai/characters/{hayek,lainly}.png`、`Resources/art/ai/enemies/{slime,skeleton_mage,rock_beast,gatekeeper}.png` 及 `Resources/credits/ART_CREDITS.md`。这六个路径与 [#38](https://github.com/CNnx686/projectSTS/issues/38) 的 ArtManifest 和素材清单约定同步维护。其余图标、背景和署名子目录自动纳入。

1. 在新的构建目录检出目标提交，按 [README](../README.md) 准备原样引擎。确保起始时没有旧 `proj.win32/Release.win32` 输出。工程现有 `xcopy /D /E /I /F /Y` 递归复制，但不会移除旧文件，也可能跳过时间戳较早的替换文件。复用脏输出时校验器报出差异并退出 1。请在空输出目录重建，保留已有发布包。
2. 安装 Python 3.12+、Pillow 和 pefile。设置 `UV_DIR` 为含已复核的 x86 Release `uv.dll` 和 `libuv-LICENSE.txt` 的只读目录。来源及校验见 [W3 记录](ai/issue-20-final-frontend.md)。SDK 原装 DLL 依赖调试 CRT，只在独立候选包中替换并附许可。脚本固定校验两种 DLL 和许可的摘要，不改 SDK。
3. 在仓库根目录执行以下命令。将 `CANDIDATE` 设为已有父目录下的新路径。各步须退出 0。按需用 `--source` 指向目标源码的 Resources，用 `--win32` 指向对应 Release.win32。

```bat
msbuild proj.win32\projectSTS.sln /t:Rebuild /p:Configuration=Release /p:Platform=Win32 /m:1
set "UV_DIR=D:\sts36-fe-ec9f\Release-candidate"
set "CANDIDATE=D:\Release-candidate-%RANDOM%-%RANDOM%"
python tools\package_release.py --candidate "%CANDIDATE%" --uv-dir "%UV_DIR%"
python tools\package_release.py --candidate "%CANDIDATE%" --verify-only
```

脚本逐文件比较源码、Win32 输出、候选包的完整 Resources 相对路径和 SHA-256，分别打开六张 PNG 校验结构并解码像素。缺失、多余、损坏、链接和不合规的运行库均导致失败。候选包只带资源、根目录的程序及 DLL 和 libuv 许可。校验 x86 与普通、延迟导入中的调试 CRT。制作时使用目标同级的唯一临时目录，全部通过后改名。拒绝覆盖，失败仅清理本次临时目录。`--verify-only` 独立复核现成目录，无需提供替换件。依赖符号完整性、实机启动、图片视觉边缘和许可人工核查仍属发布验收。

### 无正式素材时的隔离测试

```bat
python -B tests\test_release_package.py --win32 proj.win32\Release.win32 --uv-dir "%UV_DIR%"
```

夹具只在临时目录构造 1×1 测试像素和署名文本，使用真实 Win32 二进制和工程相同的复制参数。测试新增、更新、删除、旧文件残留、损坏、缺图、CRC 正确但像素截断、错误 libuv 和已有候选包保护。夹具通过仅证明流程生效。合入 #38 的候选树仍须执行上面的正式校验。
