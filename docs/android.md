# 《向尽头》Android 横屏试玩端

[主文档](../README.md) · [设计决策](adr/052-android.md) · [进度 #52](https://github.com/CNnx686/projectSTS/issues/52)

## 在手机上安装

使用 `projectSTS-arm64-v8a-debug.apk`，目标为 Android 8.0（API 26）及以上的 ARM64 设备。x86 包仅供支持 32 位 x86 的模拟器使用。试玩包为调试签名，未上架。先核对来源和 SHA-256，无需复制桌面版 DLL 和资源目录。

可把 APK 传到手机后用文件管理器点开安装，根据系统提示为本次安装授权。安装后打开「向尽头」。

本批试玩版为 0.6-dev（版本码 6）。从同一签名的 0.1-dev、0.2-dev、0.3-dev、0.4-dev 或 0.5-dev 更新时，直接打开 APK 并选择更新。若系统提示签名冲突，请先保留旧应用和存档。请直接更新，避免卸载丢失进度。

在地图轻点可达的宝箱，查看遗物与效果，轻点「领取遗物」或「跳过」。持有的遗物可在左侧角色栏点开查看，详情不消耗节点。

进入主菜单「设置 → 胜负演出」，点四个场次可切换角色和结局。可用「返回设置」退出。调低游戏音量后重播，或切换到后台再回来，检查声音是否平顺。预览不触发结算和存档清理。

开发者也可以用 ADB 安装。打开自己设备的 USB 调试并连接，在配置好 platform-tools 的终端中运行。用首条命令列出的设备号替换 SERIAL，确认 ABI 列表包含 arm64-v8a。

```powershell
adb devices
adb -s SERIAL shell getprop ro.product.cpu.abilist
adb -s SERIAL install -r .\projectSTS-arm64-v8a-debug.apk
adb -s SERIAL shell am start -n com.cnnx686.projectsts.debug/com.cnnx686.projectsts.GameActivity
```

此版用于功能试验。Android 10 x86 模拟器曾出现一次启动崩溃和一次长时间黑屏，重新打开后可用。组长确认此前手机版与 Windows 已完成一场联机并回厅。新版整章、发现和重连仍需跨机验收。

如果提示签名不一致，请索取同一开发签名的包。直接卸载会清除进度。

## 试玩路线

1. 横放手机，使用单指轻点操作。长按画布上的按钮会取消本次点击。点「新游戏」，轻点左或右角色，再点「确认开局」。
2. 在地图上长按节点查看路线，松开收起。轻点有可前往标记的节点进入。长屏可能留边。
3. 长按手牌放大阅读，轻点打出。攻击牌先选牌再点敌人，再点原牌或使用返回键取消选靶。观察能量、护盾、敌人意图和回合。
4. 遇到奖励或篝火按屏幕提示操作。单机进度使用检查点，退出后点「继续游戏」。不具备任意战斗帧续玩或跨设备同步功能。
5. 在单人地图点左侧「背包」，在整章地图点「我的背包」。只在选路时可喝药，队友背包仅供查看。长按节点预览去向，房主轻点可达节点出发。
6. 联机双方使用相同内容版本。一方创建房间，另一方点附近房间或手动输入 IPv4。选角并准备后由房主选择单场或整章。使用 TCP 17853 和 UDP 17854。手机保持前台，同一可信局域网内短时掉线可自动重试。详见[双人联机](../README.md#双人联机)。

## 在 Windows 上构建

安装 Git、Python 3.10+、JDK 21、Gradle 8.13 和 Android SDK。使用 Android Gradle Plugin 8.11.1、compileSdk 36、targetSdk 35，SDK 管理器中选择以下组件。

| 组件 | 版本 |
| --- | --- |
| Android SDK Platform | 36 |
| Android SDK Build-Tools | 35.0.0 |
| Android SDK Platform-Tools | 包含 adb |
| NDK (Side by side) | 27.3.13750724 |
| CMake | 3.22.1 |

从仓库根目录启动 PowerShell，将示例路径改为自己的安装目录。使用同一版 Cocos2d-x 3.17.2 和完整 v3-deps-158。若已安装完整引擎，跳过下载步骤，直接指向含有 cocos 和 external 的目录。仅含 Win32 库的引擎不适用。

```powershell
$env:JAVA_HOME = 'D:\Android\Jdk21'
$env:ANDROID_HOME = 'D:\Android\Sdk'
$env:Path = "$env:JAVA_HOME\bin;D:\Android\Tools\gradle-8.13\bin;$env:ANDROID_HOME\platform-tools;$env:Path"
.\tools\prepare_engine.ps1 -Destination D:\STS-Android-SDK
$env:COCOS2DX_ROOT = 'D:\STS-Android-SDK\engine'
.\proj.android\build_android.ps1
```

输出在 `proj.android/out/arm64-v8a/projectSTS-arm64-v8a-debug.apk`。模拟器在构建命令末加 `-Abi x86`。若模拟器只报告 x86_64，请改用支持 x86 的镜像或 ARM64 手机。两架构共用 Gradle 中间目录，应依次构建。首次需要下载插件并编译引擎，缓存完整后可加 `-Offline`。内存紧张时加 `-Jobs 2`。

脚本先运行 CMake 和 Ninja，再由 Gradle 将 JNI 库、引擎的 Java 和 AIDL、共享资源装入 APK。直接在 Android Studio 点击运行前，须先构建原生库。脚本会检查签名、原生库架构和资源，以下命令可单独复核。

```powershell
$apk = 'proj.android/out/arm64-v8a/projectSTS-arm64-v8a-debug.apk'
& "$env:ANDROID_HOME\build-tools\35.0.0\apksigner.bat" verify $apk
python -X utf8 proj.android/check_apk.py $apk arm64-v8a
Get-FileHash $apk -Algorithm SHA256
```

链接参数参考 [Android 对 16 KB 页的说明](https://developer.android.com/guide/practices/page-sizes)。ELF 对齐检查不能代替设备实测。

## 首轮验收清单

| 入口 | 在手机上检查的结果 |
| --- | --- |
| 安装及冷启动 | 图标可启动，横屏菜单中文完整，音量可调，无调试信息遮挡 |
| 新游戏与地图 | 两名角色可以分别选中，长按路线松开仍在原位置，轻点才进节点 |
| 战斗 | 长按看牌不耗能，轻点选靶后返回可取消，选中敌人仅结算一次 |
| 切换应用 | 回到前台不重复出牌，画面及音频恢复，来电或锁屏后可操作 |
| 单机进度 | 在地图退出再打开，继续游戏回到检查点，联机不改写单机进度 |
| 联机 | 手机和 PC 分别担任房主，验证发现和手动入房、选角、准备、出牌、用药、领奖、重连原房、回厅与过期退出 |
| 设备差异 | 在长屏和挖孔屏上确认顶栏、底部手牌与系统手势区，检查发热、耗电和持续帧率 |

这是建议的验收路线，各项实际验证范围见[本批报告](ai/issue-52.md)。
