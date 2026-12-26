# 《向尽头》前端美术清单

[任务 #38](https://github.com/CNnx686/projectSTS/issues/38) · [伴包来源说明](../../Resources/credits/ART_CREDITS.md) · [AI 使用报告](../ai/issue-38.md)

[![六张立绘、十六个图标、三种卡框与两张背景的实物拼图](preview.jpg)](preview.jpg)

[预览原图](preview.jpg)由 Python / Pillow 缩放下表成品，叠在深色底板上，标注名称与 ID 后导出 1440×1010 JPEG。拼图只用于展示，卡框下方为类别简写。游戏使用各自的 PNG。

## 场景如何取图

[ArtManifest.h](../../Classes/Views/ArtManifest.h) 提供按类别和逻辑 ID 查路径、创建图像节点两个操作。以下代码在 Cocos 主线程、渲染环境就绪后使用。

```cpp
using ArtManifest::Category;
auto art = ArtManifest::create(Category::Enemy, contentId, {156.f, 156.f});
art.node->setPosition(stageCenter);
stage->addChild(art.node);
// art.sprite 可为空。名称、血条和意图始终由上层独立绘制。
```

- `pathFor(Category::Enemy, "slime")` 返回 `art/ai/enemies/slime.png`。路径相对 FileUtils 的资源根，Win32 默认指向 EXE 同目录下的 `Resources`。无需切换工作目录。路径表不接受文件名、展示名、单位编号或目录拼接。空值、未登记或类别不符时返回空串。
- `create` 接收正宽高，返回中心锚点、固定大小、自动释放的容器及其所持的 Sprite 指针。立绘等比缩放、居中靠底，其他图等比居中。需要做动画时可移动容器，单独操作 Sprite 前先判空。背景宜用 16∶9，卡框宜用 2∶3。
- 找不到文件、读取或解码失败、纹理不可用时，`sprite` 为空。立绘与图标用带问号的深色框，卡框只画边线，背景保留深色底。文字、数值、交互不要挂在 Sprite 上，也不要随图片加载失败提前返回。
- 只缓存登记路径的失败结果，避免反复解码或刷屏。已加载的纹理由 Cocos 缓存管理，文件移除后再次创建也会检查绝对路径。未做运行时内容热更新，替换或补回图片后重启。

### 给 #39 与 #40 的映射

以 [GameData.h](../../Classes/adapters/GameData.h)、[BattleGameData.h](../../Classes/adapters/BattleGameData.h) 和 [EnemyView.cpp](../../Classes/Views/EnemyView.cpp) 为准。下表描述取图，不改数据 ID、事件或规则。

| 类别 | 调用方输入 | 图像 ID |
| --- | --- | --- |
| `Character` | 选角的 `Character::id`、单机 `RunState::character()->id`、联机 `CoopPlayer::characterId` | `hayek`、`lainly` |
| `Enemy` | 见下方 #37 契约 | `slime`、`skeleton_mage`、`rock_beast`、`gatekeeper` |
| `CardFrame` | `sts::Type` 的 `Attack`、`Skill`、`Power` | 依次为 `card_frame_attack`、`card_frame_skill`、`card_frame_power`，虽在 icons 目录，查表类别独立 |
| `Icon` | `BattleView` 的 `energy`、`drawCount`、`discardCount`、`exhaustCount` | `energy`、`draw_pile`、`discard_pile`、`exhaust_pile` |
| `Icon` | `sts::IntentKind` 的 `Attack`、`Defend`、`Buff`、`Debuff` | `attack`、`defend`、`buff`、`debuff` |
| `Icon` | `sts::IntentKind` 的 `Burrow`、`Stunned`、`Unknown` | `burrow`、`stun`、`unknown`，其中 `unknown` 是有图的未知意图 |
| `Icon` | `sts::EventKind::Block`、`EffectKind::Block` 或单位的 `block`、`persistentBlock` | `defend`，数值和临时盾、持久盾文字由 UI 区分 |
| `Icon` | 减益意图中 `status == "block" && stacks < 0`，或兼容标记 `"corrosion"` | `corrosion`，区分一般防御和腐蚀减盾 |
| `Icon` | 状态键 `strength`、`weak`、`poison`、`vulnerable` | 直接使用同名图标。开裂盾对应脆弱（破防），不表示腐蚀 |
| `Background` | 战斗舞台、通用暗色界面 | `battle`、`ambience` |

敌人须使用[后端 #37 契约](https://github.com/CNnx686/projectSTS/commit/ab7d467d8372b5506f300b6e412f51e115debd91)的 `enemyContentId(std::uint64_t, int) const`。接入时单机从对应的 GameData 实例调用 `data.enemyContentId(view.battleId, u.id)`，联机随同批快照调用 `notice.snapshot->enemyContentId(notice.battleId, u.id)`。快照缺失或查无键时传空串。不要跨批查询、猜测敌人顺序或根据翻译名反查。#38 不调用该接口，场景接入留给后续 PR。

## 来源与分发范围

《向尽头》前端依据「旧石关隘、暖铜光与石青影」的美术方向，通过 OpenAI 内置 ImageGen 以文字提示生成 10 张原画。六位角色与敌人分别生成，另有一张 4×4 图标图集、一张空心卡框和两张背景。日期取各源 PNG 的本地文件日期（UTC−05:00）。生成工具未提供具体模型版本。未输入外部图片。slaytheweb.cards 只供此前布局设计参考，本批未采用 Slay the Web 或现有游戏的贴图、音乐。

表中「项目随附」按 [OpenAI 使用条款（Content → Ownership of content）](https://openai.com/policies/terms-of-use/) 记录来源。在适用法律允许的范围内，用户与 OpenAI 之间的输出权利归用户，OpenAI 将其可能持有的输出权利转让给用户。项目拟将下表的处理后素材随本项目仓库、课程展示与游戏包提供，保留本说明。输出可能相似，不承诺独占或唯一，未声明 CC0。发布前仍须由项目方复核实际适用条款、授权范围及第三方权利，尚无人工法律审查结论。

## 处理与人工复核

以下 27 项均为本项目的原创 AI 定制素材。前端 Agent 核看生成结果，并以 Python / Pillow 自动完成表中操作。原画自带透明通道，未记录人工逐像素去背、修边、重绘或人工验收。立绘按 alpha ≥ 8 的包围盒外留 3 像素后等比缩小，宽高分别不超过画布的 93% 和 88%，脚线在距顶约 94% 处。图标按行列切分，去除多余透明边后放入 106×106 范围。三种卡框共用同一原画，攻击、技能框按灰度亮度重新着色并恢复原 alpha。请人工在实际显示尺寸复核边缘、锯齿、辨识度和卡框对文字的影响。

## 逐项清单

文件位置以项目或游戏目录为根。除背景外均为 RGBA PNG。工具列的 ImageGen 指 OpenAI 内置 ImageGen，处理列均为 AI 辅助脚本执行。

| 逻辑 ID | 文件 | 像素 | 用途 | 工具与生成日期 | 提示词摘要 | 自动处理 | 分发依据 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `hayek` | `Resources/art/ai/characters/hayek.png` | 512×768 | 战士·哈耶克 | ImageGen · 2026-12-26 | 朝右的老兵，铜甲、皮手套与低持重剑 | 裁透明边、等比缩放、保留 alpha、对齐脚线 | 项目随附 |
| `lainly` | `Resources/art/ai/characters/lainly.png` | 512×768 | 赌徒·莱恩利 | ImageGen · 2026-12-26 | 朝右的修长赌徒，石青长衣，手执三张铜牌 | 裁透明边、等比缩放、保留 alpha、对齐脚线 | 项目随附 |
| `slime` | `Resources/art/ai/enemies/slime.png` | 512×512 | 史莱姆 | ImageGen · 2026-12-26 | 朝左低伏的翡翠胶体，内嵌石片、余烬双眼 | 裁透明边、等比缩放、保留 alpha、对齐脚线 | 项目随附 |
| `skeleton_mage` | `Resources/art/ai/enemies/skeleton_mage.png` | 512×512 | 骷髅法师 | ImageGen · 2026-12-26 | 朝左骷髅，旧蓝兜帽、紫袍与琥珀骨杖 | 裁透明边、等比缩放、保留 alpha、对齐脚线 | 项目随附 |
| `rock_beast` | `Resources/art/ai/enemies/rock_beast.png` | 512×512 | 岩甲兽 | ImageGen · 2026-12-26 | 朝左四足岩兽，层叠板岩肩甲与暖色裂隙 | 裁透明边、等比缩放、保留 alpha、对齐脚线 | 项目随附 |
| `gatekeeper` | `Resources/art/ai/enemies/gatekeeper.png` | 768×768 | 首领·守门者 | ImageGen · 2026-12-26 | 朝左巨像，拱门双肩，胸口单盏琥珀灯 | 裁透明边、等比缩放、保留 alpha、对齐脚线 | 项目随附 |
| `energy` | `Resources/art/ai/icons/energy.png` | 128×128 | 剩余能量 | ImageGen · 2026-12-26 | 旋转的琥珀火球 | 图集 1 行 1 列，切分、裁边、等比居中 | 项目随附 |
| `draw_pile` | `Resources/art/ai/icons/draw_pile.png` | 128×128 | 抽牌堆 | ImageGen · 2026-12-26 | 青色叠牌与上箭头 | 图集 1 行 2 列，切分、裁边、等比居中 | 项目随附 |
| `discard_pile` | `Resources/art/ai/icons/discard_pile.png` | 128×128 | 弃牌堆 | ImageGen · 2026-12-26 | 紫色斜牌与下箭头 | 图集 1 行 3 列，切分、裁边、等比居中 | 项目随附 |
| `exhaust_pile` | `Resources/art/ai/icons/exhaust_pile.png` | 128×128 | 消耗堆 | ImageGen · 2026-12-26 | 烧裂的卡片 | 图集 1 行 4 列，切分、裁边、等比居中 | 项目随附 |
| `attack` | `Resources/art/ai/icons/attack.png` | 128×128 | 攻击意图 | ImageGen · 2026-12-26 | 斜向绯红剑刃 | 图集 2 行 1 列，切分、裁边、等比居中 | 项目随附 |
| `defend` | `Resources/art/ai/icons/defend.png` | 128×128 | 防御意图、格挡 | ImageGen · 2026-12-26 | 蓝灰金属圆盾 | 图集 2 行 2 列，切分、裁边、等比居中 | 项目随附 |
| `buff` | `Resources/art/ai/icons/buff.png` | 128×128 | 增益意图 | ImageGen · 2026-12-26 | 金色向上箭头 | 图集 2 行 3 列，切分、裁边、等比居中 | 项目随附 |
| `debuff` | `Resources/art/ai/icons/debuff.png` | 128×128 | 减益意图 | ImageGen · 2026-12-26 | 紫色分层下箭头 | 图集 2 行 4 列，切分、裁边、等比居中 | 项目随附 |
| `poison` | `Resources/art/ai/icons/poison.png` | 128×128 | 中毒 | ImageGen · 2026-12-26 | 绿色毒滴 | 图集 3 行 1 列，切分、裁边、等比居中 | 项目随附 |
| `vulnerable` | `Resources/art/ai/icons/vulnerable.png` | 128×128 | 破防（脆弱） | ImageGen · 2026-12-26 | 橙色开裂盾牌 | 图集 3 行 2 列，切分、裁边、等比居中 | 项目随附 |
| `stun` | `Resources/art/ai/icons/stun.png` | 128×128 | 眩晕意图 | ImageGen · 2026-12-26 | 成对金星 | 图集 3 行 3 列，切分、裁边、等比居中 | 项目随附 |
| `burrow` | `Resources/art/ai/icons/burrow.png` | 128×128 | 遁地意图 | ImageGen · 2026-12-26 | 带洞口的红灰石堆 | 图集 3 行 4 列，切分、裁边、等比居中 | 项目随附 |
| `strength` | `Resources/art/ai/icons/strength.png` | 128×128 | 力量 | ImageGen · 2026-12-26 | 铜色握拳 | 图集 4 行 1 列，切分、裁边、等比居中 | 项目随附 |
| `weak` | `Resources/art/ai/icons/weak.png` | 128×128 | 虚弱 | ImageGen · 2026-12-26 | 暗紫断剑 | 图集 4 行 2 列，切分、裁边、等比居中 | 项目随附 |
| `corrosion` | `Resources/art/ai/icons/corrosion.png` | 128×128 | 腐蚀、减盾 | ImageGen · 2026-12-26 | 绿色酸液滴落受损盾面 | 图集 4 行 3 列，切分、裁边、等比居中 | 项目随附 |
| `unknown` | `Resources/art/ai/icons/unknown.png` | 128×128 | 未知意图 | ImageGen · 2026-12-26 | 深银菱形与圆芯 | 图集 4 行 4 列，切分、裁边、等比居中 | 项目随附 |
| `card_frame_attack` | `Resources/art/ai/icons/card_frame_attack.png` | 256×384 | 攻击牌 | ImageGen · 2026-12-26 | 对称细铜边、斜面与角饰，框心透明 | 等比居中，保留透明度，亮度映射为赤红 | 项目随附 |
| `card_frame_skill` | `Resources/art/ai/icons/card_frame_skill.png` | 256×384 | 技能牌 | ImageGen · 2026-12-26 | 对称细铜边、斜面与角饰，框心透明 | 等比居中，保留透明度，亮度映射为石青 | 项目随附 |
| `card_frame_power` | `Resources/art/ai/icons/card_frame_power.png` | 256×384 | 能力牌 | ImageGen · 2026-12-26 | 对称细铜边、斜面与角饰，框心透明 | 等比居中，保留透明度，保留原暖铜色 | 项目随附 |
| `battle` | `Resources/art/ai/backgrounds/battle.png` | 1280×720 | 战斗舞台 | ImageGen · 2026-12-26 | 山隘废墟、石板地面，两侧灯火，中间留空 | 居中微裁、等比输出 RGB | 项目随附 |
| `ambience` | `Resources/art/ai/backgrounds/ambience.png` | 1280×720 | 通用氛围 | ImageGen · 2026-12-26 | 暮色拱门、侧边小径与石青雾，中央暗背景 | 居中微裁、等比输出 RGB | 项目随附 |
