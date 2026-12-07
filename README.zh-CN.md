# Rainbow Six: Shadow Vanguard — Nintendo Switch

**[English](README.md) | [中文](README.zh-CN.md)**

Gameloft《彩虹六号：暗影先锋》**Xperia Play 版（1.1.6）** 的非官方 Switch 移植。
游戏自带的 32 位 ARM 引擎以 **AArch32 原生**运行在大气层上，底下是 libnx32，
图形走 Mesa/Nouveau 驱动。没有模拟器，也没有 Java 虚拟机。

```
64 位启动器 NRO  ──安装──▶  32 位游戏程序（ExeFS override）
      (libnx)                    libnx32 + 32 位 Mesa（nouveau）
```

`lib/armeabi-v7a/librainbowsix.so` 由 [android32 / dcr32](https://github.com/aks796/android32)
运行时装载运行——和隔壁《现代战争》《近地联盟》兄弟连等移植用的是同一套运行时。
引擎期待的 Java 层由 C 实现应答（`source/r6_jni.c` 的方法表），音频、资源读取、
设备查询都靠它。

## 状态

**已构建、产物结构已校验，尚未实机运行。** 32 位 NSP 通过了运行时自带的
NSO/NPDM 检查，启动器能把它装成转发器的 ExeFS override。首次实机可能出问题
的地方列在 [docs/RE_NOTES.md](docs/RE_NOTES.md)（共五处）。

## 需要准备

* Xperia Play 1.1.6 版 APK：其中必须有 `lib/armeabi-v7a/librainbowsix.so`
  （6466208 字节）。
* 对应的游戏数据：`gameloft/games/GloftR6HP/` 整个目录（约 754 MB）。
* 已装大气层、能启动 NRO 的机器（sphaira / hbmenu）。

APK 和数据自备，本仓库不含任何游戏文件。

## SD 卡布局

```
sdmc:/switch/rainbowsix_shadow_vanguard_nx/
    rainbowsix_shadow_vanguard_nx.nro                 启动器（本移植）
    <你的游戏>.apk            文件名随意；启动器会显示认出了什么
    gameloft/games/GloftR6HP/ 游戏数据，保持手机上的原样
        data/Res.array  data/2d.zip  data/3d.zip  data/3d_tga.zip
        data/texts.zip  data/audio.zip  data/Constants.bin  data/3d/ ...
```

## 构建

需要 devkitPro（devkitARM + devkitA64）、MSYS2、`$(DEVKITPRO)/libnx32`，以及
`portlibs32/` 里的 32 位 Mesa（隔壁移植的 `deps/`、`portlibs32/` 里就有）。

```sh
./build.sh            # 32 位游戏程序（rainbowsix_shadow_vanguard_nx.nsp）
./launcher/build.sh   # 64 位启动器 NRO（launcher/rainbowsix_shadow_vanguard_nx.nro）
./package.sh          # 两者 + dist/ 里的发布 zip
```

`build.sh` 最后会自动跑产物检查（`tools/check_nso.py`、`tools/check_npdm.py`），
NSO/NPDM 有问题时构建直接失败，而不是等到机器上。

导入表是生成的：`tools/gen_needed.py` 从 APK 的库刷新
`tools/imports_needed.txt`，`tools/gen_imports_local.py` 生成
`source/imports.c`（两者是本机没有 pyelftools 时的替代）。

## 操作

移植层“扮演”手机：告诉引擎这是一台滑盖打开、双触摸板都在的 Xperia Play，
然后送手机自己的输入事件。

| Switch | 动作 | 手机上的事件 |
|---|---|---|
| **左摇杆** | 移动（左触摸板） | 带触摸板标志的触摸，中心 (170, 360) |
| **右摇杆** | 视角（右触摸板） | 带触摸板标志的触摸，中心 (640, 240) |
| **十字键** | 方向 | 键值 19–22 |
| **A / B / X / Y** | ✕ / ○ / □ / △ | 96 / 97 / 99 / 100（默认按 Switch 标签；`xperia` 可换成手机的位置） |
| **L / ZL** | 瞄准 | `BUTTON_L1` (102) |
| **R / ZR** | 开火 | `BUTTON_R1` (103) |
| **+ / −** | Start / Select | 108 / 109 |
| **摇杆按下** | Back / Menu | 4 / 82 |
| **触摸屏** | 菜单、屏幕按键 | 直接透传，换算到 854x480 |

全部可在 `config.ini` 的 `[controls]` 里调：`look_mode`（`pad` 摆位置、`drag`
拖动）、`look_sensitivity`、`invert_y`、`deadzone`、`pad_radius`、两个触摸
中心 `move_pad_x/y`、`look_pad_x/y`，以及 `button_layout`（`xperia` /
`nintendo`）。

引擎的键盘处理（`notifyKeyPressed`）只认十字键、L1/R1、Back、Menu 这几个键值，
其余按键按手机的原样送过去；如果实机发现映射不对，改 `source/r6_input.c`
里的一张表即可。

## 实现要点

| 目录 | |
|---|---|
| `source/` | 移植层：启动序列、JNI 应答、GL、音频、输入、配置 |
| `launcher/` | 64 位 NRO，负责安装并启动 32 位程序 |
| `runtime/` | 本移植所基于的 android32/dcr32 运行时（vendored） |
| `tools/` | 构建、打包、校验、导入表脚本 |
| `docs/` | 逆向记录：从 APK 和引擎里读出来的东西 |

引擎被告知屏幕是 Xperia Play 的 854x480，移植层把窗口帧缓冲上的
`glViewport`/`glScissor` 放大 1.5 倍填满 1280x720（两者都是 16:9）。
数据是 Adreno 的 **ATC** 贴图 profile，`source/r6_atc.c` 解码成 RGBA 再上传；
手机上做这件事的是 Gameloft 注入的 `libStormGLOFT.so`，本移植不需要它。
引擎的声音有两条路径，都由 `source/r6_audio.c` 混到 audout：一条是
`GLMediaPlayer`（按需解码 `data/audio.zip` 里的 1668 个音效），另一条是引擎
自带的 Vox 混音器——它自己打开 `android.media.AudioTrack` 并往里写 PCM，
移植层用环形缓冲应答了 `getMinBufferSize` / `<init>` / `write` / `release`。


## LOGO 视频（可选）

手机上由 Java 层播放的 Gameloft logo，现在由移植层自己播：把 `LOGO.mjpeg`
放在 NRO 同目录即可。从你自己的游戏视频生成：

```sh
python3 tools/make_intro.py "LOGO_Gameloft_480x800.mp4" LOGO.mjpeg
```

（即 `data/video/` 里那个文件）。没有这个文件就直接进引擎；播放中按任意键或
触摸可跳过。播放器在 `source/r6_intro.c`，与 MC2BP_NX / nova_nx 用同一个
MJPG 容器。
## 致谢

* [android32 / dcr32](https://github.com/aks796/android32) —— 32 位运行时。
* [mc2bp_nx](../MC2BP_NX)、[bia2_nx](../bia2_nx)、[nova2_nx](../nova2_nx) ——
  目录结构、JNI、ATC、构建约定。
* Mesa（nouveau）、libnx32、libnx、devkitPro。
* `stb_vorbis`（public domain）。

《彩虹六号：暗影先锋》及其素材版权归 Gameloft / Ubisoft 所有。本仓库不含
任何游戏文件；移植层自身代码为 MIT，见 [LICENSE](LICENSE)。
