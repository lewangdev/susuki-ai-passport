# 做一个 3D 像素游戏

## 最省事的办法：说一句话

用 Claude Code 或 Codex 打开这个仓库，直接说想要什么：

> 我想要一个赛车游戏

> 我想要一个在樱花村里打怪的 RPG

助手会问你几个问题，**每次一个，都带着推荐的答案**，比如怎样算赢、开什么车、要不要倾斜设备来操控。不想细想就回答“都按你推荐的来”。问完它用几行话复述一遍，你点头之后，它会自己写代码、搭关卡、试玩、看画面、修问题，最后给你截图、玩法说明和固件。刷到设备之前它会再问你一次。

仓库里的《枫灯剑客》就是这样做出来的：一个没接触过这个仓库的助手，从“我想要一个 RPG 游戏”开始，问了五个问题，然后做完了整个游戏。其中的回答是测试时模拟的。

![枫灯剑客：标题、村庄、对话、战斗、点灯、决斗、胜利、失败、设置和暂停](maple-lantern.png)

做好之后继续用大白话改：“车再快一点”“晚上的灯太暗”“加一个会追我的敌人”。

助手按照 [make-game](../.agents/skills/make-game/SKILL.md) 里的步骤工作。如果它没有自己开始提问，就说“按 make-game 来做”；Claude Code 里也可以输入 `/make-game 我想要一个赛车游戏`。

下面是自己动手的做法。想弄懂游戏是怎么搭起来的，或者想亲手改，再往下看。

# 自己动手

跟着做一遍，你会得到一个能在 AI Passport 上运行的小游戏：有山坡、会转身的主角、夜里的灯，还能倾斜设备来转弯。每一步都能在电脑上看到结果，最后才刷机。

需要 Node 和 C 编译器，刷机还需要 ESP-IDF 5.5.3。

## 1. 新建，先让它自己玩一遍

```sh
./susuki new moon-garden
./susuki bench moon-garden --shot out/a.png --at 300
```

第二条命令不开窗口，由代玩程序玩到通关，打印 `PASS` 或 `FAIL`，并把第 300 个 tick（第 5 秒）的画面存成 `out/a.png`。在 macOS 上，`./susuki run moon-garden` 可以打开窗口自己玩。

游戏只有三个文件：

| 文件 | 内容 |
| --- | --- |
| `game.c` | 玩法，约 70 行 |
| `art.json` | 用到的物体、地面，以及关卡里每个字符的含义 |
| `meadow.txt` | 关卡，一个字符是一格 |

## 2. 改地形

打开 `games/moon-garden/meadow.txt`。上半部分是地面和物体，`heights` 后面是每格的高度。把中间几格改高，再看整张地面：

```sh
./susuki sheet moon-garden      # build/moon-garden/map-MEADOW.png 是地面，sheet.png 是每个物体
```

平地看起来就是平的。**有坡度，画面才有立体感。** 相邻格子差 1 是缓坡，差 2 是陡坡。

## 3. 放一个物体

在 `art.json` 的 `objects` 里登记，在 `legend` 里给它一个字符，再把字符写进关卡：

```json
"ROCK": { "id": "rock", "size": 2, "solid": 5 }
```

```json
"R": { "tile": "MEADOW", "object": "ROCK", "heading": 20 }
```

`./susuki art` 列出所有现成的物体，包括其他游戏里的。房屋要转开 15 到 20 度，这样能同时看到两面墙。

## 4. 让东西动起来

会动的物体在 `art.json` 里写 `"live": true`，引擎就会按任意角度实时绘制它。代码只有一句：

```c
su_draw(OBJ_HERO, 0, hero.x, hero.y, 0, hero.heading, su_frame(OBJ_HERO), SU_PLAIN);
```

它会自动贴着坡面，投下影子，并随朝向改变明暗。想要侧倾、点头或腾空，用 `su_draw_pose` 自己给出俯仰、侧倾和离地高度。《夜班邮差》的 `ride()` 是完整的例子。

两条规矩：`tick` 里改状态，`draw` 里只画；镜头 `su_cam` 也在 `tick` 里设置。

## 5. 打光

```c
su_sky(5, 0x2c2c6c, 0xffd49e);                  // 亮度 0 到 15，暗处的颜色，亮处的颜色
su_glow(hero.x, hero.y, 10, 40, 160);           // 在 draw 里：位置、高度、半径、强度
```

先把环境压暗，灯才看得出来。路灯这类固定的灯写在 `art.json` 的 `light` 里。

## 6. 用倾斜来操控

Motion 版有陀螺仪和加速度计。模板里已经接好了：

```c
if (in->can_tilt && (!asked || in->hit[SU_OK])) asked = su_tilt_center();
if (su_abs(in->tilt_x) > 6) hero.heading += SU_DEG(2.4) * in->tilt_x / 50;
```

- `su_tilt_center` 把当前的握姿记为水平，大约需要拿稳四分之一秒。
- `tilt_x` 是左右倾斜，`tilt_y` 是前后倾斜，范围都是 -100 到 100，约 30 度到满值。
- 标准版没有传感器，`tilt_x` 一直是 0。**游戏必须只用按键也能玩。**

有倒计时的游戏还要处理两件事：校准时停住时间，传感器中断时暂停。写法见《夜班邮差》的 `drive_on()` 和 `play()`。

在电脑上试体感：窗口里按 T，用鼠标代替倾斜；或者给 `bench` 加 `--motion`。

## 7. 标题页和设置

AI Passport 的几个陀螺仪游戏是同一种样子：大标题，主角站在中间跟着手晃，深色按钮里金色的是当前项，设置是一个窗口。引擎把这些都做好了：

```c
static su_menu menu = { .count = 2 };
static su_sway hand;                                // 每次进入标题页时清零
static bool in_settings;

// tick 里
if (in_settings) { if (su_settings_tick(in)) in_settings = false; }
else {
    su_sway_tick(&hand, in);                        // 自己学握姿，没学成会再试；没有传感器就不动
    int pick = su_menu_tick(&menu, in);
    if (pick == 1) { su_settings_open(NULL, 0); in_settings = true; }
}

// draw 里，su_world 之后
su_pose p = { hero.x, hero.y, 0, SU_DEG(140), 0, 0 };
su_sway_pose(&hand, &p);                            // 加上侧倾、俯仰和转身
su_draw_pose(OBJ_HERO, 0, &p, 0, SU_PLAIN);
if (in_settings) { su_dim(0, 0, SU_W, SU_H); su_settings_draw(); }
else { su_title(11, SU_WHITE, SU_RED, "月亮花园"); su_menu_draw(&menu, 107, (const char *const[]){ "开始", "系统设置" }); }
```

- 设置页有音量、亮度、息屏时间和返回。上下选择，确定开始调整，再按确定结束，长按确定随时退出。
- 改动立刻生效，离开时保存。这份设置和游戏存档分开放，游戏不用管，也不要自己去改音量。
- 游戏自己的选项用 `su_choice` 加进去，最多两行，例如《夜班邮差》的“操作：体感 / 按键”。
- `su_draw_pose` 要求物体在 `art.json` 里是 `"live": true`。

## 8. 加上英文

文字用 `SU_T` 写，中文在前，英文在后：

```c
su_strip(142, SU_GOLD, SU_T("找到四盏石灯", "Find 4 lamps"));
```

```sh
SU_LANG=en ./susuki bench moon-garden --shot out/en.png --at 300
SU_LANG=en ./susuki firmware moon-garden            # 产物在 build/moon-garden-en/
```

- 英文比中文宽，一行大约 16 个字母，画面上要重新看一遍。需要挪位置时用 `SU_EN ? 48 : 40`。
- 标题太长就分成两行，写法见《夜班邮差》的 `draw()`。
- 只要用了 `SU_T`，`./susuki test` 就会检查英文版里有没有漏翻的中文，并让代玩程序把英文版也玩一遍。

## 9. 让它检查自己

`autoplay` 替玩家操作，`done` 说明何时结束，`report` 写出必须成立的事：

```c
su_check("every lantern can be reached", found == lanterns && lanterns > 0);
```

尽早写好这三个函数。之后每次改关卡或数值，`bench` 会告诉你游戏还能不能通关。再用 `--seed` 换几种运气：

```sh
for s in 1 2 3 4 5; do ./susuki bench moon-garden --seed $s | grep -E "PASS|FAIL"; done
```

## 10. 放到设备上

```sh
./susuki firmware moon-garden
./susuki flash moon-garden /dev/cu.usbmodem1101     # 换成你的串口
```

刷机会替换设备上现有的玩法，先读 [device.md](device.md#刷机)。想知道真机帧率，编译由代玩程序操作的演示版：

```sh
SU_DEMO=1 ./susuki firmware moon-garden             # 产物在 build/moon-garden/demo/
```

串口每 10 秒打印一次帧率，以及地面、草、物体、车辆和输出各占多少时间。

## 接下来

- 想画自己的物体：[art.md](art.md#画新物体)
- 想知道立体感从哪里来、时间花在哪里：[pseudo-3d.md](pseudo-3d.md)
- 想看完整的游戏：[games/night-post](../games/night-post/game.c)
