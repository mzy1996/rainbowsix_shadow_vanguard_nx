# Rainbow Six: Shadow Vanguard — Switch 移植状态报告

> 版本 0.0.1 · 2026-12-07 · 对应产物 `dist/rainbowsix_shadow_vanguard_nx_sd_v0.0.1.zip`

## 一、一句话

游戏本体 `librainbowsix.so`（ARMv7，Xperia Play 1.1.6）以 **AArch32 原生**运行在
大气层上，Java 层由 C 实现应答，图形走 Mesa/Nouveau，音频走 stb_vorbis + 自写
WAV 解码 + audout。**构建可复现、产物结构已校验，尚未在实机运行。**

## 二、交付物

| 文件 | 作用 |
|---|---|
| `launcher/rainbowsix_shadow_vanguard_nx.nro` | 64 位 NRO，内含 32 位程序；首次启动把它装成转发器的 ExeFS override |
| `rainbowsix_shadow_vanguard_nx.nsp` | 32 位程序（`main`=NSO + `main.npdm`，`is_64_bit:false`） |
| `dist/rainbowsix_shadow_vanguard_nx_sd_v0.0.1.zip` | 上面两者的 SD 卡打包 + 说明 |

## 三、代码结构

```
source/
  port_config.h    版本/包名/数据目录/APK 角色表（纯宏：汇编器也包含它）
  r6_main.c        port_load（装库、路径修正）+ port_run（启动序列、主循环）
  r6_jni.c         90 余条 Java 应答（按类名 + 按方法名兜底）
  r6_gl.c          EGL/GLES2 上下文、viewport/scissor 缩放、ATC 传输、扩展串
  r6_atc.c         ATC（RGB/显式 alpha/插值 alpha）解码为 RGBA
  r6_audio.c       audio.zip 直读 + WAV/Ogg 解码 + 24 声部混音 + audout 泵
  r6_input.c       按键表、双触摸板合成、触摸屏透传
  r6_config.c      config.ini 选项表
  r6_libc.c        bionic fpos_t 与 libgcc 缺失符号
  imports.c        由 tools/gen_imports_local.py 生成（350 条导入中 145 条 gl* 由 GL 层服务）
  stb_vorbis.c     Ogg Vorbis 解码（public domain）
launcher/source/r6_launcher.c  启动前预检：数据目录 + 引擎版本
tools/           导入缓存/表生成、ELF32→NSO、NSO/NPDM 校验
runtime/         android32/dcr32（上游，未改）
```

## 四、已验证项（附方法）

| 项 | 证据 |
|---|---|
| 引擎识别 | `readelf --dyn-syms`：`librainbowsix.so` 6466208 B，SONAME `libgame.so`，导出 33 个 `Java_com_gameloft_android_ANMP_GloftR6HP_*` |
| 启动序列 | `classes.dex` 反汇编（自写 DEX 反汇编器 `work/tools/dex.py`）：`onSurfaceCreated` 依次 `nativeInit / GLResLoader.init / GLMediaPlayer.init / Game.nativeInit / nativeStart(1,w,h,Game.d)` |
| `nativeStart` 参数 | 反汇编 0x272430：`appInit(arg4, arg5, arg6)`，前两者进 `glitch::createDevice` 的 `dimension2d`，故为宽、高；`Game.d` = `getLanguage()` |
| JNI 方法名全集 | 引擎字符串表 0x56ae90–0x56b630（与 `GetStaticMethodID` 调用点一一对应），应答表覆盖全部 45 个名字 |
| 引擎全局/入口按符号取 | `so_try_find_addr_rx`：`JNI_OnLoad`、全部 native、`Game_nativeIs*` 均按名解析 |
| 导入 350/350 有落点 | `gen_imports_local.py`：179 shim + 26 passthrough + 145 gl* → 0 MISSING |
| 数据路径 | 引擎字符串 `/sdcard/gameloft/games/GloftR6HP`、`data/2d.zip`、`data/3d_tga.zip`、`data/texts.zip`、`data/Res.array`、`.../data/audio.zip`；本工作区数据目录与其完全一致 |
| 贴图 profile | `res/raw/data.txt` 指向 `...R800i_Ver205_ATC.zip`；`libStormGLOFT.so` 内含 ATC/PVRTC/S3TC/ETC 解码器，佐证 ATC |
| 音频模型 | `GLMediaPlayer.registerSoundFile` 的 Java 实现拼 `/sdcard/.../sounds/` 并把 `.wav` 改写为 `.ogg`；本数据包 `data/audio.zip` 为 1668 个 WAV，解码器两种都支持 |
| NSO 格式 | `tools/check_nso.py`：LZ4 块解码长度、SHA-256、与 ELF `PT_LOAD` 的 offset/vaddr/size 全部一致 |
| NSP 结构 | PFS0：`main`=NSO0、`main.npdm`=META |
| launcher 能装上并重定向 | `tools/check_npdm.py`：`program_id` 匹配 / `is_64_bit=0` / ACID 范围可改写 |
| 可复现构建 | `./build.sh && ./launcher/build.sh && ./package.sh` 一次通过 |

## 五、未验证 / 风险（按可能性排序）

1. **GL 路径选择**：`getGPUInfo` 返回 2（Adreno 类）会触发 `customizeSoure`
   改写两个布尔量——判断是 ES2 着色器路径。若实机首帧的 `[gl]`/`[egl]` 日志
   显示固定管线调用失败，改 `[game] gpu_profile=0`。
2. **viewport 缩放**：引擎被告知 854x480，移植层把帧缓冲 0 上的
   `glViewport`/`glScissor` 放大 1.5 倍。若 HUD 错位，把
   `[display] engine_width/height` 设为 1280x720（引擎改按窗口布局）。
3. **双触摸板坐标**（`r6_input.c` 的四个常量）是按手机触摸板在屏内的位置估的，
   首次实机八成要微调。
4. **JNI 应答覆盖面**：按类名表 + 按方法名兜底；缺口会以 `[jni]` 行或
   `call through a bad method ID` 出现。
5. **音频文件名**：`registerSoundFile` 传来的名字带不带扩展名都试；
   找不到的 id 会打印 `[audio] sound N "..."`。
6. **开场视频**：Java 原本在引擎启动前跳到 `MyVideoView` 播 Gameloft logo；
   移植层直接进引擎。若首帧停在 logo 等待，再加视频播放器。
7. **许可证检查**：`Game_nativeInit` 末尾会 `ALicenseCheck_SetRMS_PATH(...)`
   并 `ALicenseCheck_InitLicense(env, class)`，手机上读 RMS 并问 Java 要设备信息。
   移植层应答了已知的设备方法（Sony Ericsson / R800i），文件写到 `<root>/data/`；
   若检查拒绝，日志会在首帧前给出它的提示。

## 六、首次实测步骤

1. SD 卡按 `dist/README.txt` 第二节布局放好（NRO、APK、
   `gameloft/games/GloftR6HP/`）。
2. sphaira → Homebrew → `rainbowsix_shadow_vanguard_nx` → Install Forwarder。
3. HOME 点图标。启动器会先显示数据/引擎检查，然后把 32 位程序装成 override 并启动。

需要回传：

- 屏幕照片（任何阶段，哪怕是黑屏）
- `sdmc:/switch/rainbowsix_shadow_vanguard_nx/debug.log` 前 100 行
- 若崩溃：`sdmc:/atmosphere/crash_reports/` 最新一份

## 七、按日志定位的路线图

| 最后看到 | 说明 | 下一步 |
|---|---|---|
| 只有 launcher 控制台 | 32 位程序没起来 | 查 forwarder 安装、NPDM、大气层 32 位支持 |
| `[r6] data:` 之后停 | 数据目录或装载问题 | 看 `[path]` 行与实际文件 |
| `constructors` 停 | 引擎静态构造卡住 | 反汇编定位，或跳过可疑构造 |
| `JNI_OnLoad` 之后停 | JNI 环境 | 看 `[jni]` 与 bad method ID |
| `renderer nativeInit` 之前停 | EGL 没起来 | 看 `[egl]` 与 nouveau |
| `[r6] engine started` 之后黑屏 | 渲染/贴图 | `[gl]` 行、ATC 解码计数 |
| 进游戏但无声 | 音频 | `[audio]` 行与找不到的文件名 |
