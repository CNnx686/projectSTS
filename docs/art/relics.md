# 宝箱与遗物的图集索引

对应 [#56](https://github.com/CNnx686/projectSTS/issues/56)。内置 ImageGen 一次生成，保留原图 Alpha，未二次裁切。游戏从 [图集](../../Resources/art/ai/relics/treasures.png) 按行取 512 像素方格，每行三格。详见[随包来源与使用说明](../../Resources/credits/TREASURE_CREDITS.md)。

| 图格 | 对应物件 | 用途 |
| --- | --- | --- |
| 0 | 星锁宝箱 | 奖励底座 |
| 1 | 铁壁 · 蓝钢塔盾 | 宝箱及当前持有 |
| 2 | 淬毒 · 金蛇药瓶 | 宝箱及当前持有 |
| 3 | 余烬 · 熔火晶石 | 宝箱及当前持有 |
| 4 | 老练手套 · 黄铜护拳 | 哈耶克初始遗物 |
| 5 | 星空扑克牌 · 星月牌扇 | 莱恩利初始遗物 |

## 生成提示

```text
Use case: stylized-concept. Create ONE production-ready 3-column by 2-row game sprite atlas PNG, landscape 1536 x 1024 exactly, true transparent alpha background. Six equal SQUARE 512px cells aligned in a perfect grid without drawn boxes, no text anywhere. Each cell contains a single separate floating object, perfectly centered within its square with about 12% air padding on every side. All six objects entirely in frame. Transparent gutters, no frames, no lettering, no outer glows or floor shadows outside the objects. Iconic polished fantasy roguelike item art, rich jewel colors, strong graphic silhouettes, hand painted chunky shapes, engraved luminous brass bevels, deep dark blue outlines, bright warm highlights from above, painterly faceted shading, ornate medieval artifacts. Beautiful at small size on a very dark teal interface.
Top row from left to right:
1. An open and unlocked treasure coffer, three-quarter view, dark teal lacquered wooden slats, heavy gold ornate trim, lid swung up, spilling gold coins and intense amber light from inside, engraved four-point star on front lock. No loose coins outside.
2. A stout steel-blue kite shield with massive silver edges, gold rivets, thick sculptural fortress tower emblem, glowing cyan diamond inset.
3. A tilted round poison bottle, a cork stopper, luminous lime green liquid, tightly coiled engraved gold serpent around bottle neck, one drop on lip.
Bottom row left to right:
4. A single black cracked obsidian volcanic ember crystal with fiery orange core and vivid vermilion flame tongues rising out from the fissures, held in a sculpted bronze claw socket.
5. A clenched reddish brown leather gauntlet upright with hammered brass knuckle plates, detailed stitching, strapped wrist, fighter's glove.
6. A fan of three overlapping indigo-purple playing cards, gilded ornate edges and large glowing eight-point golden star, little stars and moon on the card backs. No letter or number.
Precise regular horizontal centers at 1/6, 3/6, 5/6. Vertical centers at 1/4 and 3/4. No character, no background, no UI, no watermark.
```
