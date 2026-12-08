Rainbow Six: Shadow Vanguard — Nintendo Switch (rainbowsix_shadow_vanguard_nx) 1.0.0
====================================================================================

Unofficial port of Gameloft's Tom Clancy's Rainbow Six: Shadow Vanguard, the
Sony Ericsson Xperia Play release (1.1.6). The game's own 32-bit ARM engine
runs natively on the console. Nothing of the game is in this package.
Gameloft《彩虹六号：暗影先锋》Xperia Play 版（1.1.6）的非官方 Switch 移植；
游戏自带的 32 位 ARM 引擎原生运行。本包不含任何游戏文件。

--------------------------------------------------------------------------------
1. WHAT YOU NEED / 需要准备
--------------------------------------------------------------------------------

* The game's APK: the Xperia Play 1.1.6 build or the "HD Free" one -- both
  carry the same engine (24 bytes apart). It must contain
  lib/armeabi-v7a/librainbowsix.so, 6466208 bytes. Copy it to
  sdmc:/switch/rainbowsix_shadow_vanguard_nx/ (any file name).
  游戏 APK：Xperia Play 1.1.6 版或 "HD Free" 版都行（同一个引擎，只差 24 字节），
  其中必须有 lib/armeabi-v7a/librainbowsix.so（6466208 字节），放到
  sdmc:/switch/rainbowsix_shadow_vanguard_nx/，文件名随意。

* The game's data, keeping the phone's own folder name, so that
    sdmc:/switch/rainbowsix_shadow_vanguard_nx/gameloft/games/GloftR6HP/
  holds data/Res.array, data/2d.zip, data/3d.zip, data/3d_tga.zip,
  data/texts.zip, data/audio.zip, data/Constants.bin, data/3d/, ...
  (about 754 MB).
  游戏数据，保持手机上的目录名，约 754 MB，见上面的路径。

--------------------------------------------------------------------------------
2. INSTALL / 安装
--------------------------------------------------------------------------------

  1. Unpack this zip into the root of the SD card, so that
     sdmc:/switch/rainbowsix_shadow_vanguard_nx/ holds
     rainbowsix_shadow_vanguard_nx.nro (and LOGO.mjpeg).
     把本压缩包解压到 SD 卡根目录。

  2. Copy your APK and the game data next to the NRO.
     把 APK 和游戏数据放到 NRO 旁边。

  3. Start rainbowsix_shadow_vanguard_nx.nro from the Homebrew Menu. The first
     start installs the 32-bit program as its own HOME-menu icon (an
     Atmosphere ExeFS override) and starts it; from then on the icon is the
     way in.
     从 Homebrew Menu 启动 .nro。首次启动会装成 HOME 图标（大气层 ExeFS
     override）并直接启动，之后点图标即可。

--------------------------------------------------------------------------------
3. CONTROLS / 操作
--------------------------------------------------------------------------------

  left stick        move          movement stick    左摇杆  移动
  right stick       look          camera area       右摇杆  视角
  ZR                fire                            开火
  ZL                aim / scope                     开镜
  B                 sprint                          冲刺
  A                 crouch                          下蹲
  Y                 reload        weapon icon       换弹
  R                 grenade       grenade icon      手雷
  D-pad left/right  change weapon (swipe the weapon icon)   换枪
  D-pad up/down     change grenade (swipe the grenade icon)  切手雷
  touch screen      menus                           菜单

  Every position is adjustable in config.ini under [controls]
  (stick_x/y/r, camera_x/y/r, fire_x/y, aim_x/y, sprint_x/y, crouch_x/y,
  weapon_x/y, grenade_x/y; plus deadzone, look_sensitivity, invert_move_y,
  invert_y). 所有坐标都在 config.ini 的 [controls] 里可调。

--------------------------------------------------------------------------------
4. SETTINGS / 设置
--------------------------------------------------------------------------------

  config.ini is written on the first start / 首次启动生成 config.ini：
    [display] resolution 720,1080,auto   engine_width/height   fps   swap_interval
    [game]    language auto|en|de|fr|it|es|jp|ru|zh     gpu_profile
    [controls] (see above / 见上)
    [debug]   log_java_calls   boot_log_on_screen

--------------------------------------------------------------------------------
5. LOGO VIDEO / 开场 LOGO
--------------------------------------------------------------------------------

  LOGO.mjpeg plays the Gameloft logo before the engine starts. Any button or a
  touch skips it. Without the file the engine starts straight away. To build
  your own from your copy of the game's video:
      python3 tools/make_intro.py "LOGO_Gameloft_480x800.mp4" LOGO.mjpeg
  LOGO.mjpeg 在引擎启动前播放 Gameloft logo，按任意键或触摸可跳过；没有该文件
  则直接进引擎。可用上面的命令从你自己的游戏视频重新生成。

--------------------------------------------------------------------------------
6. TROUBLESHOOTING / 排查
--------------------------------------------------------------------------------

  sdmc:/switch/rainbowsix_shadow_vanguard_nx/debug.log is written every start.
  The lines [boot], [r6], [cfg] hud, [stick], [input] touch, [gl], [audio] say
  where a start stopped or which control missed.
  每次启动都会写 debug.log；[boot]、[r6]、[cfg] hud、[stick]、[input] touch、
  [gl]、[audio] 这些行能看出停在哪、哪个控件没命中。

  "game data: MISSING" on the launcher screen means the folder above is not
  where the port expects it. 启动器显示 game data: MISSING 就是数据目录不对。

--------------------------------------------------------------------------------
7. CREDITS / 致谢
--------------------------------------------------------------------------------

  android32 / dcr32 by aks796 (the runtime every 32-bit Gameloft port shares);
  libnx32, libnx, devkitPro; Mesa and the nouveau driver; stb_vorbis, stb_image
  (public domain). Rainbow Six: Shadow Vanguard is (c) Gameloft / Ubisoft; this
  package contains none of it. The port's own code is MIT.
