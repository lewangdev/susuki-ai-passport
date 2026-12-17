# 美术与关卡

一个游戏的素材都写在 `games/NAME/art.json` 里，关卡是旁边的文本文件。`tools/pack.js` 把它们打成 `build/NAME/pack.bin`，并生成 `pack.h`，里面是代码要用的 `OBJ_*`、`LEVEL_*`、`MARK_*` 和 `COLOR_*`。`./susuki` 会在需要时自动打包。

## 物体 objects

```json
"LAMP": { "id": "lantern", "paints": [0, 1], "headings": 16, "solid": 5, "light": { "radius": 58, "strength": 210, "z": 18 } }
```

| 字段 | 含义 |
| --- | --- |
| `id` | `assets/objects.json` 里的名字。游戏自带的 `assets/` 优先 |
| `paints` | 用哪几种配色，默认 `[0]` |
| `headings` | 预先画多少个朝向，1 到 64 之间的 2 的幂，默认 64。常转动的用 64，树用 32，圆的东西用 8 或 16 |
| `solid` | 挡路的范围。数字是半径，`[16, 2]` 是半宽和半深，`true` 按最底层切片推算 |
| `light` | 自带灯光：半径、强度（0 到 240）和高度 |
| `sway` | 随风摆动的像素数，用于草。不能和动画同时使用 |
| `outline`、`shadow` | 设为 `false` 可去掉描边或影子 |
| `seeThrough` | 挡住主角时是否变透明。高于 24 层的默认会变 |
| `front` | 美术正面不朝下时，补上的角度 |

`./susuki sheet NAME` 会画出每个物体的八个朝向，并列出各自占多少空间。占用大致是 朝向数 × 动画帧数 × 配色数，整包上限 5 MB。

## 地面 tiles

```json
"ROAD": { "colors": ["#4b5063", "#525769"], "grain": 0.9, "patch": 32, "lane": "#e0cf9a", "edge": { "color": "#a9a7a6", "width": 3, "line": "#33384a" } }
```

- `colors` 从暗到亮，用噪声混合。`grain` 是颗粒感，`patch` 是色块大小（像素）。
- `edge` 处理与其他地面相接的边。`into` 让另一种地面自然侵入，`color` 画一条镶边，`wobble` 让边缘起伏。
- `lane` 给两格宽的路画虚线。`solid` 表示不能走，例如水。
- `group` 相同的地面之间不画边。
- `scatter` 按密度撒物体：`[{ "object": "GRASS", "perTile": 0.7 }]`。

## 关卡 levels 与图例 legend

关卡里一个字符是 32 × 32 像素的一格，`//` 开头的行是注释。图例说明每个字符的意思：

```json
".": { "tile": "MEADOW" },
"T": { "tile": "MEADOW", "object": "MAPLE", "paint": "any", "heading": "any" },
"S": { "tile": "PATH", "mark": "START", "heading": 90 }
```

`heading` 以度为单位，0 朝北，顺时针增加，物体默认 180（朝南）。`mark` 是代码用 `su_mark_find` 查找的位置。`su_cell(x, y)` 返回那一格的原始字符，所以同一个字符也能承载规则，例如《夜班邮差》用 `^v<>` 表示车道方向。`outside` 指定地图以外是什么。

## 其他设置

- `tilt` 是镜头俯角，默认 38 度。越小越接近平视，物体显得越高。
- `colors` 里的颜色会保留在调色板中，代码里用 `COLOR_名字`。

全部美术量化到 207 色，另有最多 32 种发光色和 16 种固定的界面色。

## 画新物体

`art/*.html` 是用代码画物体的页面，浏览器打开可以预览。复制一份到游戏目录，保留 `//CORE-START` 到 `//CORE-END`，换掉 `var OBJECTS = [` 里的内容，再导出到游戏自己的目录：

```sh
node tools/export.js --out games/NAME/assets games/NAME/art.html
```

没有在这里找到的物体会继续从公共的 `assets/` 读取。两个页面的物体要一次导出，写在同一条命令里，否则后一次会覆盖 `objects.json`。

《夜班邮差》是现成的例子：`games/night-post/art/street.html` 和 `houses.html` 里的 12 个物体由 Codex 编写，参考的是原项目 `art/` 的画法、配色和渲染图；神社、鸟居、树、草和石头仍是原项目的素材。

从零画新东西时可以参考 [sprite-stack-object](https://github.com/andthattoo/sprite-stack-object-skill)。
