# Windows 工程维护约定

首次构建、启动和操作见 [README](../README.md)。本约定落实 [#49](https://github.com/CNnx686/projectSTS/issues/49)，沿用[架构分工](架构约定.md)。改动规则、接口或存档前先确认变更范围。

## 一项改动应该放在哪里

| 要做的事 | 修改位置 | 一起检查 |
| --- | --- | --- |
| 修改伤害、状态和抽牌结算 | `Classes/Battle.h`、`Combatant.h`、`Deck.h` 等核心头文件 | 战斗用例及事件顺序 |
| 增加牌、敌人、遗物或角色 | `Resources/` 中对应的数据与 Schema，解析器在 `Classes/content/` | ID 引用、异常配置、资源和署名 |
| 把战斗结果交给界面或联机方 | `Classes/adapters/` | 单机、房主、访客对同一批快照的解释 |
| 调整地图、奖励、检查点 | `Classes/adventure/` | 节点合法性、保存失败、读旧档 |
| 修改报文或连接 | `Classes/net/` | 旧版兼容、断线、超时、异常输入 |
| 调整布局、交互、声音 | `Classes/Scenes/`、`Classes/Views/`、`Classes/Audio/` | 小窗口、缺资源、退出和重入 |
| 修改 Windows 构建和入口 | `proj.win32/`、`setup_env.ps1`、`tools/` | 两种配置、运行库、资源和启动目录 |

VS 解决方案资源管理器的 `src` 按物理目录分组，根目录头文件保留在 `src`。原始示例在 `examples/cocos2d-x/`，保留作者声明。引擎、构建产物、临时存档和个人 IDE 配置不入库。

## 命名与修改边界

- 新增 C++ 类型、枚举项、文件主名使用 `PascalCase`。例如 `RunState.h` 与 `RunState.cpp`。纯头文件可以没有同名实现。Windows 入口、资源头沿用 `main.cpp`、`main.h`、`resource.h`。
- 方法、参数和局部变量使用 `lowerCamelCase`，私有字段以 `_` 结尾。保留引擎回调、既有公开符号、第三方接口的拼写。
- 共享模块沿用 `sts`、`sts::net` 等命名空间。路径大小写与版本库完全一致。现有目录名是接口的一部分，避免只改大小写。
- 独立测试程序用 `NameTest.cpp`，注册到 C/D 运行器的用例用 `test_topic.cpp`。例子见 `StageABridgeTest.cpp` 和 `test_stage_a_bridge.cpp`，两者属于不同入口。
- 数据键、存档字段、协议字段和资源路径保持原值。新增内容 ID 使用小写下划线，展示名与稳定 ID 分开。
- 新增源文件时，先在对应物理目录创建，再在 VS 对应筛选器使用「添加 → 现有项」。提交前同时核对 `.vcxproj` 和 `.vcxproj.filters`，头文件用 `ClInclude`，实现文件用 `ClCompile`。测试入口不得加入游戏可执行程序。

## 中文与注释

- C++ 使用 UTF-8 无 BOM、LF、4 空格，按 `.clang-format` 排版。Win32 两种配置和命令行测试都用 C++17、`/utf-8`。中文界面字符串沿用 `u8"请选择一个敌人。"`。
- PowerShell 5.1 对没有 BOM 的脚本可能按系统代码页读取。仓库内 `.ps1` 和 `.sln` 保留 UTF-8 BOM，Windows 工程和批处理使用 CRLF。批处理提示尽量使用 ASCII。
- 注释写清约束、失败语义、单位和容易误用的前提。中文、英文均可。保留许可证原文，避免整段注释掉的旧实现、临时调试输出和直接复述语句的注释。
- 发现乱码先比对 Git 中原始字节。用 VS 的「打开方式 → 带编码的源代码编辑器」选择正确编码，再另存为约定格式。已被问号替换的内容要从可信原文恢复。
- 例子取自单机清档流程。旧场景退出回调可能晚于下一次开局，这就是删除存档前要核对归属的原因。

```cpp
// 旧场景的退出回调可能晚于新开局，清档前必须再次核对角色和地图种子。
if (!slotOwner) {
    return true;
}
```

## 提交前检查

在 PowerShell 的仓库根目录执行。第一条只依赖 Git 和 Python，第二组还需要 Visual Studio 的 C++ Clang 工具或单独安装的 clang-format 19。以下路径以 Community 版为例，其他版本替换安装目录。

```powershell
python -X utf8 tools/check_source.py
$fmt = "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\Llvm\x64\bin\clang-format.exe"
python -X utf8 tools/check_source.py --clang-format $fmt
git diff --check
git diff --cached --check
```

检查程序核对 UTF-8、BOM、常见乱码标记、源码命名、VS 清单、工具集和编译选项。它无法识别所有可解码的乱码，也无法判断注释是否描述了正确行为。请人工抽读变更过的中文和界面文字。

排版以 clang-format 19.1.5 为基准，保留包含顺序、字符串和注释段落。只改一个文件时可执行 `& $fmt -i Classes/net/TcpClient.cpp`。全量写入用 `python -X utf8 tools/check_source.py --clang-format $fmt --write`，随后复查差异并再执行只读检查。示例和 SDK 不参与项目排版。

在 VS 2022 的 x86 开发者命令提示符下执行 `run_tests.cmd`。如需单独复现，可依次运行以下命令。

| 命令 | 范围 |
| --- | --- |
| `run_a_tests.cmd` | A 战斗内核独立程序 |
| `run_cd_tests.cmd` | C/D 流程、存档、网络和桥接 |
| `run_b_tests.cmd` | B 内容与异常配置 |
| `run_cd_tests.cmd --stage` | 独立的 Stage 桥接、跨版与数值边界 |

修改构建时请分别执行 README 中的 Debug 和 Release 命令，检查可执行文件旁的资源是否与本次提交一致。引擎附带的调试运行库只用于开发机。候选包使用 [独立打包校验](issue-37-enemy-content-id.md)，不随包复制调试运行库。
