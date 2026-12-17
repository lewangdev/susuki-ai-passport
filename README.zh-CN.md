<p align="center"><img src="docs/logo.svg" alt="Susuki" width="420"></p>

<p align="center"><a href="README.md">English</a> | 简体中文</p>

# Susuki for AI Passport

在 **FoloToy AI Passport** 上做 3D 像素风格游戏的示例仓库，包含引擎、一个最小模板和两个完整游戏。美术、关卡和玩法全是代码与文本文件，没有编辑器，适合和编程助手一起开发。同一份游戏代码在电脑和设备上运行，大部分问题不用刷机就能发现。

## 说一句话，做一个游戏

用 Claude Code 或 Codex 打开这个仓库，告诉它：

> 我想要一个赛车游戏

它会一次一个地问你几个问题，每个都带推荐答案，然后自己把游戏做完、测完，给你截图和固件。不需要会写代码。详见[教程](docs/tutorial.md)，想自己动手也在里面。

![夜班邮差的六个画面](docs/night-post.png)

*电脑渲染的《夜班邮差》画面，由仓库里的游戏代码生成。*

## 快速开始

电脑端需要 Node 和 C 编译器。试玩窗口只支持 macOS，其余命令在 Linux 上也应可用，但尚未在 Linux 上试过。

```sh
./susuki run night-post        # 打开窗口试玩：↑ 上键，↓ 下键，回车 确定，T 用鼠标模拟体感
./susuki new moon-garden       # 从模板新建一个游戏
./susuki bench moon-garden     # 不开窗口，由代玩程序通关，输出 PASS 或 FAIL
./susuki firmware moon-garden  # 编译固件，需要 ESP-IDF 5.5.3
```

默认是中文。在命令前加上 `SU_LANG=en` 就是英文版，例如 `SU_LANG=en ./susuki firmware night-post`，产物在 `build/night-post-en/`，不会覆盖中文版。

## 引擎提供什么

- **用 2D 像素做出的立体世界。** 镜头固定俯视 40 度，画面 240 × 320。车辆和角色由切片堆成，每一帧按朝向、俯仰、侧倾和离地高度重新合成，并按体素朝向计算明暗和高光。
- **有起伏的地面。** 山坡、道路、石板和水面连同阳光与影子在打包时画好。车会随坡抬头，冲过坡顶会腾空，影子留在地上。
- **会动的草木。** 风一阵阵吹过草地，草会被车压弯，树冠跟着同一阵风摆动。
- **不用排序的遮挡。** 每个像素都带高度，高的挡住低的。挡在主角前面的树会自动变成半透明。
- **光照。** 路灯、车灯、昼夜色调，用有序抖动过渡。
- **文本关卡。** 一个字母是一格地面，一个数字是那一格的高度。路沿、车道线和草丛自动生成。
- **中文像素字。** 只打包游戏里用到的字，缺字会在打包时报错。
- **中英文一份源码。** 文字写成 `SU_T("开始", "Start")`，编译时选语言，设置页也跟着换。
- **陀螺仪操控。** 陀螺仪负责跟手，加速度计负责不漂，开始时自动记住握姿。标准版没有传感器，自动改用按键。
- **三个键。** 电脑端复现设备上「一次只能识别一个键」和按键延迟。
- **声音。** 8 个音效声部、3 轨音乐和 1 个持续音，乐谱是一行文字。
- **统一的界面。** 标题、菜单、窗口和设置页是现成的。设置页可以调音量、亮度和息屏时间，调了立刻生效并单独保存，游戏还能加自己的选项。
- **会跟手的标题页。** Motion 版上，倾斜设备，标题页里的主角就跟着侧倾和转身；标准版上它自己慢慢转。
- **其他。** 碰撞、粒子、带校验的存档、自动息屏。

## 示例

| 游戏 | 内容 |
| --- | --- |
| [template](games/template/game.c) | 最小的完整游戏，约 70 行。在黄昏的草地上找到四盏石灯，可以用按键或倾斜来转弯 |
| [night-post](games/night-post/game.c) | 《夜班邮差》。从午后到午夜开车送完六封信，有山坡、车流、最好成绩、设置页和体感驾驶，标题页的车会跟着手动 |
| [maple-lantern](games/maple-lantern/game.c) | 《枫灯剑客》。一局一分多钟的小 RPG：和村长说话、打山贼、点亮石灯、决斗影首。由助手按“一句话做游戏”的流程做成 |
| [rivet-coast](games/rivet-coast/game.c) | 《铆钉海岸》。八关横跑射击：跳断口、趴下躲光束、修好打坏的炮台帮你开火，打倒八台巨型机器。从头到尾约 11 分钟 |

![铆钉海岸：标题和五场首领战](docs/rivet-coast.png)

《夜班邮差》里车会自己前进。Motion 版默认用体感：开始后拿稳片刻，再左右倾斜来转弯，屏幕底部的小标记显示方向盘的位置。在“系统设置”的“操作”里可以换成按键：上键向左转，下键向右转，以车头方向为准。两种操作都是按住确定刹车，停稳后继续按住就是暂停。标题页和暂停菜单都能进入系统设置，长按确定可以直接退出设置。

![标题页：平放、向右、向左、向前倾斜，以及设置页](docs/title-tilt.png)

## 了解更多

- [docs/tutorial.md](docs/tutorial.md)：一句话做游戏，或者自己从新建做到刷机
- [make-game](.agents/skills/make-game/SKILL.md)：助手提问和做游戏的步骤，可以按自己的习惯改
- [susuki.h](engine/include/susuki.h)：全部接口和注释
- [docs/pseudo-3d.md](docs/pseudo-3d.md)：怎样用 2D 像素做出 3D 效果，以及踩过的坑
- [docs/art.md](docs/art.md)：美术、地面和关卡怎么写
- [docs/device.md](docs/device.md)：固件、内存、性能和刷机
- [AGENTS.md](AGENTS.md)：给编程助手的说明

## 还没有做到的

- **车多时还到不了 30 帧。** 在一台 Motion 版上，《夜班邮差》行车时是 28 到 30 帧，四五辆车同时出现时约 26 帧，数据见 [docs/pseudo-3d.md](docs/pseudo-3d.md)。颜色、按键手感、音量和体感方向还需要有人逐项确认。
- 镜头不能旋转。关卡最大 40 × 48 格，实际受 5 MB 素材包限制：28 × 30 格的地面约占 2.3 MB。
- 只支持竖屏。没有网络和录音接口。

## 来源与许可

本项目由 [Susuki](https://github.com/Baylel-Games/susuki) 改造而来，沿用它的切片美术、素材导出工具和 5 × 7 字体，《夜班邮差》的车辆、房屋和草木由 Codex 参考原项目的画法新画，运行时为 AI Passport 重新编写。原来的桌面引擎（Rust、WebGPU）在改造前的提交 [c791459](https://github.com/lewangdev/susuki-ai-passport/tree/c791459) 里。代码使用 [MIT](LICENSE) 许可。

板级支持代码来自 [FoloToy/ai-passport](https://github.com/FoloToy/ai-passport)，同为 [MIT](port/passport/components/bsp/LICENSE)。中文字体是 [Fusion Pixel](https://github.com/TakWolf/fusion-pixel-font)，使用 [OFL 1.1](fonts/OFL.txt)。
