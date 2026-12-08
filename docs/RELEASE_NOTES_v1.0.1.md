# Rainbow Six: Shadow Vanguard — Nintendo Switch 1.0.1

**English** · [中文](#中文)

Fixes for the controls, nothing else changed.

### Fixed

* **Touch pointer ids are allocated the way Android allocates them.** Every
  action had a fixed id of its own (fire 10, aim 11, sprint 12 ...), and the
  engine keys its touch slots off that id — a real MotionEvent numbers fingers
  from 0. Those touches were ignored, and the ones that did land were read
  against another control (pressing B nudged the movement stick). Ids now come
  from the lowest free slot and are released when the touch lifts.
* **Fire** is the big control at the bottom right — the same one that scopes
  when held. The port had been tapping an empty part of the play area; ZR taps
  that control now, ZL holds it to aim. The crosshair is only the view.
* **Crouch**: a four-frame tap was too short for the engine to see as a press.
  A holds the bottom-left control now.
* `debug.log` no longer fills with touch spam: the first 24 events only.

### Unchanged

The movement stick, the camera stick, sprint, scope, reload, grenade and
weapon switching behave exactly as in 1.0.0.

### Install

Unpack `rainbowsix_shadow_vanguard_nx_sd_v1.0.1.zip` into the SD card root and
copy your own APK and `gameloft/games/GloftR6HP/` next to the NRO, as before.
The APK and its data are still yours to supply.

---

## 中文

只修控制，其余不变。

### 修复

* **触摸指针 id 改为和 Android 一样分配。** 之前每个动作都用了固定 id（开火 10、
  开镜 11、冲刺 12……），而引擎是按指针 id 索引触摸槽的，真实的 MotionEvent 指针
  id 从 0 开始编号。于是这些触摸被忽略，能落下的也被当成别的控件读（按 B 会让移动
  摇杆偏移）。现在 id 从最小空闲槽分配、抬起时归还。
* **开火**在右下角那个大按钮上——也就是按住开镜的同一个。之前把它点在了游戏空白的
  区域；现在 ZR 点击该按钮开火，ZL 按住它开镜。准心只是视角。
* **下蹲**：4 帧的点击太短，引擎不认；现在 A 按住左下控件。
* `debug.log` 不再被触摸日志刷屏：只记录前 24 次。

### 未改动

移动摇杆、视角摇杆、冲刺、开镜、换弹、手雷、换枪与 1.0.0 完全一致。

### 安装

把 `rainbowsix_shadow_vanguard_nx_sd_v1.0.1.zip` 解压到 SD 卡根目录，像之前一样
把自备的 APK 和 `gameloft/games/GloftR6HP/` 放到 NRO 旁边即可。
