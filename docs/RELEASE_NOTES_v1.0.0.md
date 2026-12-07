# Rainbow Six: Shadow Vanguard — Nintendo Switch 1.0.0

**English** · [中文](#中文)

The first release. Gameloft's *Tom Clancy's Rainbow Six: Shadow Vanguard*, the
Sony Ericsson **Xperia Play** release (1.1.6), running natively on the console:
the game's own 32-bit ARM engine under libnx32 and Mesa's nouveau driver. No
emulator, no Java VM.

### What works

* Boot, engine init, menus, HUD, language select
* Gameplay and missions, 60 fps at 1280x720
* Textures (the Xperia Play data set is ATC; decoded on the fly)
* Gameloft logo video (`LOGO.mjpeg`, included)
* Movement stick, camera stick, fire, aim, crouch, sprint, reload, grenade,
  weapon switching — all mapped onto the game's own on-screen HUD
* Sound: the engine's `AudioTrack` stream and its `GLMediaPlayer` sounds

### Install

1. Unpack `rainbowsix_shadow_vanguard_nx_sd_v1.0.0.zip` into the root of the SD
   card.
2. Put **your own** files next to the NRO in `sdmc:/switch/rainbowsix_shadow_vanguard_nx/`:
   * the Xperia Play 1.1.6 APK (any file name; it must contain
     `lib/armeabi-v7a/librainbowsix.so`, 6466208 bytes);
   * the game data as `gameloft/games/GloftR6HP/` (about 754 MB).
3. Start `rainbowsix_shadow_vanguard_nx.nro` from the Homebrew Menu. The first
   start installs the 32-bit program as its own HOME-menu icon.

No game content is included: the APK and its data are yours to supply.

### Controls

| Switch | Action |
|---|---|
| left stick | move |
| right stick | look |
| ZR | fire |
| ZL | aim / scope |
| B | sprint |
| A | crouch |
| Y | reload (tap the weapon icon) |
| R | grenade (tap the grenade icon) |
| D-pad left/right | change weapon (swipe the weapon icon) |
| D-pad up/down | change grenade (swipe the grenade icon) |
| touch screen | menus |

Every HUD coordinate is adjustable in `config.ini` under `[controls]`, so a
control that sits a few pixels off can be corrected without rebuilding.

### Notes

* Only the Xperia Play 1.1.6 APK is supported (other builds carry a different
  engine binary).
* Offline single-player: the market, GLLive and IGP integrations answer "not
  available".
* `debug.log` in the game folder records every start.

---

## 中文

首个正式版本。Gameloft《汤姆·克兰西之彩虹六号：暗影先锋》**索尼爱立信 Xperia Play
版（1.1.6）**，以游戏自带的 32 位 ARM 引擎**原生**运行在 Switch 上（libnx32 +
Mesa nouveau）。没有模拟器，也没有 Java 虚拟机。

### 已实现

* 启动、引擎初始化、菜单、HUD、语言选择
* 游戏本体与任务，1280×720 下 60 fps
* 贴图（Xperia Play 数据包是 ATC 格式，运行时解码）
* Gameloft logo 视频（`LOGO.mjpeg`，已随包提供）
* 左摇杆移动、右摇杆视角、开火、开镜、下蹲、冲刺、换弹、手雷、换枪——全部映射到
  游戏自己的屏幕 HUD 上
* 声音：引擎的 `AudioTrack` 流与 `GLMediaPlayer` 音效

### 安装

1. 把 `rainbowsix_shadow_vanguard_nx_sd_v1.0.0.zip` 解压到 SD 卡根目录。
2. 把**你自己的**文件放到 `sdmc:/switch/rainbowsix_shadow_vanguard_nx/` 里 NRO 旁边：
   * Xperia Play 1.1.6 版 APK（文件名随意，需内含
     `lib/armeabi-v7a/librainbowsix.so`，6466208 字节）；
   * 游戏数据，保持 `gameloft/games/GloftR6HP/`（约 754 MB）。
3. 从 Homebrew Menu 启动 `rainbowsix_shadow_vanguard_nx.nro`，首次启动会装成
   HOME 菜单图标。

发布包不含任何游戏内容，APK 和数据请自备。

### 操作

| Switch | 动作 |
|---|---|
| 左摇杆 | 移动 |
| 右摇杆 | 视角 |
| ZR | 开火 |
| ZL | 开镜 |
| B | 冲刺 |
| A | 下蹲 |
| Y | 换弹（点武器图标） |
| R | 手雷（点手雷图标） |
| 十字键左右 | 换枪（在武器图标上滑动） |
| 十字键上下 | 切手雷（在手雷图标上滑动） |
| 触摸屏 | 菜单 |

所有 HUD 坐标都在 `config.ini` 的 `[controls]` 里可调，控件偏几个像素改配置即可，
不用重新编译。

### 说明

* 只支持 Xperia Play 1.1.6 版 APK（其它版本的引擎二进制不同）。
* 单机离线：商店、GLLive、IGP 一律回答"不可用"。
* 每次启动都会在游戏目录写 `debug.log`。
