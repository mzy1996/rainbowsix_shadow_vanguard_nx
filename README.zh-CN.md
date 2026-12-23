# 彩虹六号：暗影先锋 — Nintendo Switch

[English](README.md) | **中文** · **[下载](../../releases)** · [逆向记录](docs/RE_NOTES.md) · [更新日志](docs/CHANGELOG.md)

Gameloft《汤姆·克兰西之彩虹六号：暗影先锋》**索尼爱立信 Xperia Play 版（1.1.6）**
的非官方 Switch 移植。游戏自带的 32 位 ARM 引擎以 **AArch32 原生**运行在大气层上，
底下是 libnx32，图形走 Mesa 的 nouveau 驱动。没有模拟器，也没有 Java 虚拟机——
跑的就是游戏自己的代码。

```
64 位启动器 NRO  ──安装──▶  32 位游戏程序（ExeFS override）
      (libnx)                    libnx32 + 32 位 Mesa（nouveau）
```

`lib/armeabi-v7a/librainbowsix.so` 由 [android32 / dcr32](https://github.com/aks796/android32)
运行时装载运行——和隔壁《现代战争》《近地联盟》《兄弟连》等移植用的是同一套。
引擎期待的 Java 层由 C 实现应答：它的 `JNIEnv` 调用全部由一张方法表接住，资源读取、
音频、设备查询都靠它。

## 状态

版本 **1.0.0**，已实机通关验证。

| | |
|---|---|
| 启动、引擎初始化、60 fps | 正常 |
| 图形（nouveau，GLES 2） | 正常 |
| 贴图（Xperia Play 数据包的 ATC 格式） | 正常 |
| Gameloft logo 视频 | 正常（需要 `LOGO.mjpeg`，见下） |
| 菜单、HUD、语言选择 | 正常 |
| 游戏本体、任务 | 正常 |
| 左摇杆移动 / 右摇杆视角 | 正常 |
| 开火、开镜、下蹲、冲刺、换弹、手雷、换枪 | 正常 |
| 音频（引擎的 `AudioTrack` 流 + `GLMediaPlayer` 音效） | 正常 |
| 存档 | 引擎自己写在游戏目录里 |

已知限制：只支持 **1.1.6** 引擎（Xperia Play 版与 "HD Free" 版都带这个引擎，两者只差 24 字节）；其它版本引擎不同。这是
单机离线移植——商店、GLLive、IGP 这些服务一律回答"不可用"，和一台早已停服的手机上
的表现一致。

## 安装

1. 从 [Releases](../../releases) 下载 `rainbowsix_shadow_vanguard_nx_sd_v1.0.0.zip`，
   解压到 SD 卡根目录，使 `sdmc:/switch/rainbowsix_shadow_vanguard_nx/` 下有 NRO
   （以及压缩包里的 `LOGO.mjpeg`）。
2. 把**你自己的**游戏文件放到 NRO 旁边：
   - 游戏 APK：Xperia Play 版或 "HD Free" 版都行（两者引擎本体只差 24 字节），文件名随意，只要内含
     `lib/armeabi-v7a/librainbowsix.so`，6466208 字节）；
   - 游戏数据，保持手机上的目录名：`gameloft/games/GloftR6HP/`（约 754 MB）。
3. 从 Homebrew Menu 启动 `rainbowsix_shadow_vanguard_nx.nro`。首次启动会把它自己
   装成 HOME 菜单图标（大气层 ExeFS override）并直接启动，之后点图标即可。

```
sdmc:/switch/rainbowsix_shadow_vanguard_nx/
    rainbowsix_shadow_vanguard_nx.nro
    LOGO.mjpeg                        （可选，见下）
    <你的游戏>.apk
    gameloft/games/GloftR6HP/
        data/Res.array  data/2d.zip  data/3d.zip  data/3d_tga.zip
        data/texts.zip  data/audio.zip  data/Constants.bin  data/3d/ ...
```

APK 和数据请自备。本仓库与发布包都不含任何游戏文件。

## 操作

游戏的交互全部在屏幕上的 **HUD** 上，因此每个 Switch 按键都是一次"HUD 控件位置的
触摸"，坐标用引擎的 854×480 像素空间——和手机 Java 层转发的东西完全一致。

| Switch | 动作 | 对应的 HUD 控件 |
|---|---|---|
| **左摇杆** | 移动 | 左下移动摇杆，中心 (122, 376) |
| **右摇杆** | 视角 | 画面中间拖动，中心 (427, 240) |
| **ZR** | 开火 | 右侧子弹按钮 (712, 372) |
| **ZL** | 开镜 | 右下按钮 (828, 461) |
| **B** | 冲刺 / 掩体 | 下方中间按钮 (532, 461) |
| **A** | 下蹲 | 左下下蹲区域 (10, 472) |
| **Y** | 换弹 | 点右上武器图标 (798, 21) |
| **R** | 投掷手雷 | 点手雷图标 (774, 117) |
| **十字键左/右** | 切换武器 | 在武器图标上左右滑动 |
| **十字键上/下** | 手雷上/下切换 | 在手雷图标上上下滑动 |
| **触摸屏** | 菜单 | 直接透传 |

以上全部可在 `config.ini` 的 `[controls]` 里调整（`stick_x/y/r`、
`camera_x/y/r`、`fire_x/y`、`aim_x/y`、`sprint_x/y`、`crouch_x/y`、
`weapon_x/y`、`grenade_x/y`，以及 `deadzone`、`look_sensitivity`、
`invert_move_y`、`invert_y`）。哪个控件偏几个像素，改配置即可，不用重新编译；
`tools/hud_windows.py` 可以直接从截图里读出这些坐标。

其它设置：`[display] resolution`、`engine_width/height`、`fps`、
`swap_interval`；`[game] language`（`auto` 跟随主机语言）、`gpu_profile`；
`[debug] log_java_calls`、`boot_log_on_screen`。

## 构建

基于 **android32 v2.0.0** 构建，渲染器默认 Mesa；./package_dkgl.sh 可打出实验性的 deko3d 版本。需要 devkitPro（devkitARM + devkitA64）、MSYS2、`$(DEVKITPRO)/libnx32`，以及
`portlibs32/` 里的 32 位 Mesa（隔壁移植项目的 `deps/`、`portlibs32/` 里都有）。

```sh
./build.sh            # 32 位游戏程序（rainbowsix_shadow_vanguard_nx.nsp）
./launcher/build.sh   # 64 位启动器 NRO（launcher/*.nro）
./package.sh          # 两者 + dist/ 里的 SD 压缩包
```

`build.sh` 最后会自动跑产物检查（`tools/check_nso.py`、`tools/check_npdm.py`），
NSO/NPDM 有问题时构建直接失败，而不是等到机器上。

导入表是生成的：`tools/gen_needed.py` 从 APK 的库刷新
`tools/imports_needed.txt`，`tools/gen_imports_local.py` 生成
`source/imports.c`（本机没有 pyelftools 时的替代）。

## 实现要点

| 目录 | |
|---|---|
| `source/` | 移植层：启动序列、JNI 应答、GL、音频、输入、配置 |
| `launcher/` | 64 位 NRO，负责安装并启动 32 位程序 |
| `runtime/` | 本移植所基于的 android32/dcr32 运行时，vendored 于 **v2.0.0** |
| `tools/` | 构建、打包、校验，以及分析用的小工具（DEX 反汇编、ELF 字符串、HUD 测量） |
| `docs/` | 从 APK 和引擎里读出来的东西、移植状态，以及[运行库 v2 的实装情况](docs/RUNTIME.md) |

引擎被告知屏幕是 Xperia Play 的 854×480，移植层把窗口帧缓冲上的
`glViewport`/`glScissor` 放大 1.5 倍填满 1280×720（两者都是 16:9）。数据是 ATC
贴图，`source/r6_atc.c` 解码成 RGBA 再上传；手机上做这件事的是 Gameloft 注入的
`libStormGLOFT.so`，所以移植层不需要加载它。

声音有两条路径，都由 `source/r6_audio.c` 混到 audout：引擎自带的 Vox 混音器——
它自己打开 `android.media.AudioTrack` 并往里写 PCM（`getMinBufferSize`、
`<init>`、`write`、`release` 用环形缓冲应答）；以及它的 `GLMediaPlayer` 调用，
按需播放 `data/audio.zip` 里的 1668 个音效。

细节都在 `docs/RE_NOTES.md`：从 `classes.dex` 反汇编出来的启动序列、引擎字符串表里
的 JNI 方法名、数据目录结构、ATC 格式。

## LOGO 视频（可选）

手机上由 Java 层播放的 Gameloft logo，现在由移植层自己播：把 `LOGO.mjpeg` 放在
NRO 同目录即可。从你自己的游戏视频生成：

```sh
python3 tools/make_intro.py "LOGO_Gameloft_480x800.mp4" LOGO.mjpeg
```

（即 `data/video/` 里那个文件）。没有这个文件就直接进引擎；播放中按任意键或触摸跳过。

## 致谢

* [android32 / dcr32](https://github.com/aks796/android32) —— 32 位运行时。
* 本移植参照的兄弟项目：现代战争 2、兄弟连 2、近地联盟 1/2 —— 目录结构、JNI 模型、
  ATC 解码器与构建约定。
* Mesa（nouveau）、libnx32、libnx、devkitPro。
* `stb_vorbis`、`stb_image`（public domain）。

《汤姆·克兰西之彩虹六号：暗影先锋》及其素材版权归 Gameloft / Ubisoft 所有。本仓库
不含任何游戏文件；移植层自身代码为 MIT，见 [LICENSE](LICENSE)。
