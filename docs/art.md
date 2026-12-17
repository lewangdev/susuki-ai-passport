# 美术与关卡

一个游戏的素材都写在 `games/NAME/art.json` 里，关卡是旁边的文本文件。`tools/pack.js` 把它们打成 `build/NAME/pack.bin`，并生成 `pack.h`，里面是代码要用的 `OBJ_*`、`LEVEL_*`、`MARK_*` 和 `COLOR_*`。`./susuki` 会在需要时自动打包。

## 物体 objects

```json
"VAN": { "id": "mail-van-hd", "live": true, "weight": 6 },
"LAMP": { "id": "lamp-post-hd", "light": { "radius": 66, "strength": 225, "z": 50 } }
```

一个体素对应屏幕上一个像素。世界单位是 2 像素，所以 46 × 80 的车在代码里约为 23 × 40。

| 字段 | 含义 |
| --- | --- |
| `id` | 素材的名字，`./susuki art` 列出全部。依次在游戏自己的 `assets/`、公共的 `assets/` 和其他游戏的 `assets/` 里找 |
| `live` | 会移动的东西设为 `true`。存下表面体素，运行时按任意姿态合成，`su_draw` 会让它贴着坡面 |
| `paints` | 用哪几种配色，默认 `[0]` |
| `size` | 放大倍数。公共 `assets/` 里的素材按半尺寸画，用 2 |
| `solid` | 挡路的范围，单位是世界单位。数字是半径，`[16, 2]` 是半宽和半深，0 表示不挡。默认用素材自带的 |
| `light` | 自带灯光：半径（世界单位）、强度（0 到 240）和高度（像素） |
| `sway` | 树顶随风摆动的大致像素数 |
| `turns` | 朝向为 `any` 时有几种，默认 4。越多越占空间 |
| `headings` | 不用 `live` 又要在代码里画的物体，预先画多少个朝向 |
| `weight` | 调色板更照顾它，用于主角 |
| `faces` | 只给 `live` 的物体用：它在游戏里只会朝向哪些角度，例如 `[168, 192]` 是始终面对镜头。看不到的体素不存，首领这类大家伙能省三到四成空间和绘制时间。在代码里转出这个范围会看到破洞 |
| `outline`、`shadow` | 设为 `false` 可去掉描边或影子 |
| `seeThrough` | 挡住主角时是否变透明。高于 44 层的默认会变 |

关卡里摆放的物体按用到的朝向各画一张，受光和影子都已画好。影子属于地面，用 `su_thing_hide` 藏起物体后仍会留下，会被捡走的东西应设 `"shadow": false`。带活动部件（parts）的素材不能用。

`./susuki sheet NAME` 会画出每个物体的八个朝向（`sheet.png`）和整张地面（`map-*.png`），并列出各自占多少空间。

## 地面 tiles

```json
"GRASS": { "style": "grass", "base": true, "long": 2, "flowers": 2, "scatter": [{ "object": "BUSH", "perTile": 0.12 }] },
"ROAD": { "style": "road", "layer": 2, "colors": ["#555b70", "#686e84"], "lane": "#f2dc9c", "curb": "#c9c1ae", "round": 22 }
```

- `style` 决定画法：`grass` 草地，`road` 道路，`paving` 石板，`water` 水面，`planks` 木板，`plates` 钢板（`rust` 锈色，`stripe` 黄黑边，`tread: false` 去掉防滑纹），`rails` 横向铁轨，`belt` 传送带（`left: true` 往左），`lava` 熔岩（`glow` 是三种发光色），其他值是普通泥土。
- `base` 是铺底的一种。其余按 `layer` 从小到大叠上去，`joins` 里列出的地面会直接画成这一种，用来连成一片；只想让两种地面挨着，就不要写。
- `round` 是转角半径，`inset` 向内收多少，`wobble` 让边缘起伏，单位都是像素。
- 草地用 `ramps` 里的 16 级色阶（`ramp` 指定名字，默认 `GREEN`），引擎靠它画出风吹过的明暗。`long` 是草的长度，1 到 3。
- `lane` 给两格宽的路画虚线，`curb` 画路沿。`solid` 表示不能走，例如水。
- `scatter` 按密度撒物体。

## 关卡 levels 与图例 legend

关卡里一个字符是 32 × 32 世界单位的一格，`//` 开头的行是注释。图例说明每个字符的意思：

```json
".": { "tile": "MEADOW" },
"T": { "tile": "MEADOW", "object": "MAPLE", "paint": "any", "heading": "any" },
"S": { "tile": "PATH", "mark": "START", "heading": 90 }
```

`heading` 以度为单位，0 朝北，顺时针增加，物体默认 180（朝南，正对镜头）。房屋转开 15 到 20 度能同时露出两面墙，立体感强得多。一格里放几个物体，就用 `"objects": [{ "object": "CHEST" }, { "object": "CHEST_OPEN" }]` 代替 `object`，宝箱、灯和门的两种状态都这样做，用 `su_thing_hide` 切换。`mark` 是代码用 `su_mark_find` 查找的位置。`su_cell(x, y)` 返回那一格的原始字符，所以同一个字符也能承载规则，例如《夜班邮差》用 `^v<>` 表示车道方向。

地图之后写一行 `heights`，再写同样大小的一片数字，就是每格的高度，单位是 `hill` 像素，默认 12。相邻格子之间平滑过渡。房屋周围的格子高度要一致。想让车飞起来，就让路上的一格比两边高 2。

### 很长的关卡

整张地面每格要 2.6 KB，长关卡放不下。可以把它写成几段，重复着用：

```
plan AABCZ
strip A
~===~
……共 8 行，然后是 heights 和 8 行高度
strip B
……
```

`plan` 从南（起点）往北写每一段的顺序，最多 16 段。每段 8 格高，正好一屏，只存一次。所有段的第一行和最后一行必须一样，而且不放物体，这样任意两段都能接上，打包时会检查。`art.json` 里要写 `"tilt": 38.6821875`。段里的标记会随着每次重复各出现一次。

`crop` 是左右两边镜头拍不到的像素，不存进包里，必须是 8 的倍数。`steep` 大于 1 时，高低之间不再是缓坡，而是码头边那样的陡坎。

关卡多的时候，`levels` 里可以写成 `{ "file": "a.txt", "base": "SEA", "legend": { … } }`，让每一关有自己的图例和铺底。《铆钉海岸》的八关都是这样做的。

关卡至少 4 × 8 格，镜头不会拍到地图以外，边上三格最好种树。

## 其他设置

- `tilt` 是镜头俯角，默认 40 度。
- `ramps` 是草地色阶，从暗到亮写 2 到 5 个颜色。
- `colors` 里的颜色会保留在调色板中，代码里用 `COLOR_名字`。

全部美术量化到 207 色，另有最多 32 种发光色和 16 种固定的界面色。

## 画新物体

`art/*.html` 是用代码画物体的页面，浏览器打开可以预览。复制一份到游戏目录，保留 `//CORE-START` 到 `//CORE-END`，换掉 `var OBJECTS = [` 里的内容，再导出到游戏自己的目录：

```sh
node tools/export.js --out games/NAME/assets games/NAME/art.html
```

没有在这里找到的物体会继续从公共的 `assets/` 和其他游戏里找。两个页面的物体要一次导出，写在同一条命令里，否则后一次会覆盖 `objects.json`。

用 `node tools/view.js OUT.png games/NAME/assets ID` 查看八个朝向的实际效果，加 `--night` 看夜景。只画材质和固有色，不要自己画明暗，受光由打包工具和引擎计算；屋檐、窗框、轮拱这类真实的凹凸才会产生立体感。

《夜班邮差》是现成的例子：`games/night-post/art/` 的 `vehicles.html`、`buildings.html` 和 `nature.html` 里共 23 个物体由 Codex 编写，参考的是原项目 `art/` 的画法。

从零画新东西时可以参考 [sprite-stack-object](https://github.com/andthattoo/sprite-stack-object-skill)。
