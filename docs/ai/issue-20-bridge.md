# AI 使用报告及验证记录 · Issue #20 阶段 A 后端

2026-12-17 · [Issue #20](https://github.com/CNnx686/projectSTS/issues/20) · [冻结评论](https://github.com/CNnx686/projectSTS/issues/20#issuecomment-7793295360) · [联机交接](../coop-integration-notes.md) · [台账](usage-log/issue-20-bridge.md)

## 范围与人工复核

- 本次 PR 使用 `Refs #20`。基线为合并 #28 的 `deb714b`，首次联编为 `417c770`，分支为 `feat/20-a-core-bridge`。
- 使用 Codex 阅读仓库内的规则、接口与测试，生成临时内容源、真实战斗工厂、联机桥接、独立集成测试和本报告。全程使用本地编译器及本机 TCP 回环，不提交凭据、个人信息、存档和构建产物。
- 采用了 Codex 生成的上述改动。已按负责人补充要求区分角色防御，保留固定意图重载，将发送提交点限定在同一连接的有序队列，通知持有各自的不可变快照。非作者人工代码审查及终验尚待完成。
- 本次未修改 A 内核、场景或现有测试。B 的 JSON、客户端表现和两台设备的课程终验另行验证。

## 接入与约束

在前端包含 `adapters/DefaultContentSource.h`。单机可使用 `data(sts::makeBattleGameData()), run(*data)`。大厅以 `std::make_shared<Room>(sts::makeBattleGameData())` 持有目录，目录生命周期须长于引用它的 `CoopSession`。每次单机调用创建独立的 `BattleGameData`。同一只读内容源由 `sts::makeDefaultContentSource()` 共享，B 可在此切换到 JSON。联机沿用调用方的角色与展示目录，效果和遭遇取自内容源，A 校验卡牌 ID、费用、类型和目标一致。

| 规则 | 本次行为 |
| --- | --- |
| 角色和奖励池 | `hayek` 80 HP、10 张牌，13 通用和 3 专属。`lainly` 65 HP、9 张牌，排除 `strike` 后 12 通用和 4 专属。均为 3 点基础能量。 |
| 防御 | 按本轮联调确认，20 个设计加一个角色变体，共 21 个可查 ID。战士 `defend` 加 5，莱恩利 `lainly_defend` 每次加 4，可连锁。初始牌组各含对应 3 张，奖励池按角色替换，不额外增加权重。旧存档原有 ID 保持原义。 |
| 敌人 | 使用 A 的 Slime、SkeletonMage、RockBeast、Gatekeeper。1–2 行及无地图房间按种子选双史莱姆或单法师，3–4 行选法师加史莱姆或单岩甲兽。遵守威胁上限 3，未选推荐表中威胁 4 的双法师。精英固定岩甲兽加史莱姆，首领固定守门者。A 负责随机血量、意图和联机向上取整倍率。 |
| 遗物与能力 | 老练手套、星空扑克牌、铁壁、淬毒、余烬及 A 遗物别名均可查。能力只读日志。联机 `relic` 与 `power` 的 detail 可能是遗物或能力 ID，也可能为触发文本。 |
| 待规则方统一 | A 开战给铁壁 6 盾，各自首回合开始即清临时盾。轻击、星火、赌命按 A 和 §17.8 的固定伤害加随机伤害分段结算。本次不改 A 的处理顺序。 |

房主用 `startBattle(seed)` 进入规则遭遇，显式 `startBattle(seed, encounter)` 进入固定意图。每次成功开战从游标 0 读取，拒绝动作不改变版本或已发布快照。开场或更新依次发送 StartBattle 或 Snapshot、EventList，结算追加 BattleEnd 和 Room。单线程中间没有 pump。整批入队后提交快照和 `core.nextCursor`，入队失败立即关闭连接并清空未发送队列。后续写出失败或超时按断线处理，放弃活动战斗，保留最后已发布快照供展示。队列成功不保证对端已应用。显式 `leave()` 清空会话，已交付通知的快照保持有效。联机路径不访问单机存档。

客端收齐匹配的 battleId 和 revision 后才提交。对 `connection.poll()` 的每条 Started/Updated 使用 `notice.snapshot`、`notice.events`、`notice.gap`。普通 EventList 仍为前三个字段加每事件六字段，尾部可选布尔值缺省为 false。旧接收端仅能读普通批。发生缺口时先发完整 Snapshot，再发窗口事件和尾字段 1。例如 `["99","2","0","1"]` 要清空旧日志且不播旧动画，紧随其后的普通批单独处理。联机腐蚀意图为 `corrosion/+6`，单机为 `block/-6`。联机 `block_loss` 的金额为正值，`damage.absorbed` 汇总相邻扣盾，仅用于说明。

## 实测结果

Windows 本机，GCC 16.2.0 UCRT64、VS 2022 Community v143 x86、系统 ACP 936。三个构建组单独运行，A 保持断言启用。

| 构建 | A 独立程序 | C/D 原套件 | [定向集成程序](../../tests/StageABridgeTest.cpp) |
| --- | --- | --- | --- |
| GCC C++17 | 19/19 | 38/38 | 通过 |
| MSVC C++17 `/utf-8` | `run_a_tests.cmd` 19/19 | 38/38 | 通过 |
| MSVC C++17 默认 CP936 | 3/19，另 16 个编译失败 | 编译失败，未执行 | 编译失败，未执行 |

- GCC 上述命令无警告。MSVC `/utf-8` 的 A 日志无警告，C/D 及定向构建各有 11 条 SDK RapidJSON `json/document.h` 的 C4996（STL4015，C++17 弃用 `std::iterator`），均为 0 错误。
- 默认 CP936 的三个组均遇到未带 BOM 的 A 头文件。独立 `BattleTest.cpp` 首个错误为 `Classes/Power.h(25) C2001`（常量中有换行符），第 34 行同类错误，另有 C4819 和后续语法错误。仅 CardInstanceTest、CombatantInitTest、DeckTest 通过。原 C/D 联编记录 18 条 C4819、11 条 C4996、83 条错误，定向联编 26 条 C4819、11 条 C4996、119 条错误（均含级联）。未修改 A 解决编码问题。
- 定向程序通过公开 API 验证两个角色、两个池、21 个显示及结算 ID、五遗物、四类敌人、单机开战至奖励及存档。真实 Windows TCP 两端收到逐字段一致的事件。覆盖拒绝、腐蚀、5 点扣盾与 3 点实伤、65 HP 队友胜利复活至 32、旧报文、错版拒绝、提交后断线、单机存档字节不变。
- 种子 0，双人连锁叠盾，四敌各 16 段攻击触发单次动作超过 200 条日志，两端仅重载当前 200 条，下一批恢复增量。另用 TcpServer 发送空 gap 与下一正常批，同次 poll 返回版本 2 和 3 各自快照。预填 2047 条 Room 帧后 StartBattle 可入队而 EventList 失败，双方保留上场已发布状态。提交后关闭对端验证快照保留，未单独注入底层 Winsock 写错误。

## 复跑方法

在仓库根目录打开 VS 2022 x86 Developer PowerShell，将 `COCOS2DX_ROOT` 指向已有 3.17.2 引擎根目录，保证 GCC 在 PATH。以下把中间产物写入独立目录，各程序退出码 0 表示通过。默认 CP936 组单独去掉 `/utf-8` 重跑，以编译成功为执行前提。

```powershell
.\run_a_tests.cmd
$root = (Get-Location).Path
$sdk = Join-Path $env:COCOS2DX_ROOT external
$work = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid().ToString()))
$base = (Get-ChildItem Classes/adventure/*.cpp,Classes/net/*.cpp).FullName +
    @("$root/Classes/adapters/DefaultContentSource.cpp")
$cd = $base + @("$root/Classes/adapters/MockGameData.cpp") + (Get-ChildItem tests/test_*.cpp).FullName
$bridge = $base + @("$root/tests/StageABridgeTest.cpp")
$a = [regex]::Match((Get-Content run_a_tests.cmd -Raw), '(?s)for %%T in \((.*?)\) do call').Groups[1].Value.Trim() -split '\s+'
Push-Location $work.FullName
foreach ($test in $a) {
    g++ -std=c++17 -UNDEBUG "-I$root/Classes" "$root/tests/$test.cpp" -o "$test.exe" -lws2_32
    if ($LASTEXITCODE -eq 0) { & ".\$test.exe" }
    cl /nologo /std:c++17 /EHsc /UNDEBUG "/I$root/Classes" "$root/tests/$test.cpp" "/Fe:$test-cp.exe" ws2_32.lib
    if ($LASTEXITCODE -eq 0) { & ".\$test-cp.exe" }
}
foreach ($suite in 'cd','bridge') {
    $files = if ($suite -eq 'cd') { $cd } else { $bridge }
    g++ -std=c++17 -UNDEBUG -Wall -Wextra -Wpedantic "-I$root/Classes" -isystem $sdk @files -o "$suite-gcc.exe" -lws2_32
    if ($LASTEXITCODE -eq 0) { & ".\$suite-gcc.exe" }
    cl /nologo /std:c++17 /EHsc /UNDEBUG /W4 /utf-8 "/I$root/Classes" "/I$sdk" @files "/Fe:$suite-msvc.exe" ws2_32.lib
    if ($LASTEXITCODE -eq 0) { & ".\$suite-msvc.exe" }
}
Pop-Location
```

## 客户端链接依赖

在 `417c770` 的独立副本中保持原工程不变，将 `cocos2d` 联接到已有引擎，将已编译的 Win32 调试库置于 `proj.win32/Debug.win32`，从 `proj.win32` 运行以下命令。首次未指定工具集时引擎引用要求 v100（MSB8020），明确 v143 后进入链接。

```powershell
msbuild projectSTS.vcxproj /p:Configuration=Debug /p:Platform=Win32 /p:BuildProjectReferences=false "/p:SolutionDir=$PWD\\" /p:PlatformToolset=v143 /p:WindowsTargetPlatformVersion=10.0.26100.0 /p:CL_MPCount=4 /m:2 /nologo /v:minimal
```

原工程退出 1，15 个警告（临时构建目录 MSB8029、RapidJSON C4996、LNK4075），2 个链接错误。CoopSession.obj 中 RoomContent 构造函数引用 `sts::makeDefaultContentSource(void)` 时报 LNK2019，随后 LNK1120，仅此一个未解析符号。原因是工程已编入 CoopSession.cpp，尚未编入提供定义的 Classes/adapters/DefaultContentSource.cpp。工程维护人在同一 PR 补登记后须按组合提交复验。
