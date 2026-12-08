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
* **Fire and aim are two different buttons** — they were being pressed on one
  point, and the aim hold swallowed ZR's tap, so ZR scoped instead of shooting.
  Fire is the bullet-marked button on the right (engine 729,375); aim is the
  ring of arrows round a dot at the bottom right (828,461).
* **Crouch** now presses the position the HUD layout file gives for it, converted
  from its 480x320 space to this screen (engine 43,437), and holds rather than
  taps. The same conversion is what put Fire on 729,375, and it matches the
  button measured off a screenshot.
* `debug.log` no longer fills with touch spam: the first 24 events only.

### Unchanged

The movement stick, the camera stick, sprint, scope, reload, grenade and
weapon switching behave exactly as in 1.0.0.

### Crouch note

If A still drags the movement stick to the bottom left, that corner may be the
stick's own grab area rather than a button: turn on [debug] touch_probe, tap
the icon on the touch screen, and debug.log will print the exact engine pixel
it lands on.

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
* **开火和开镜是两个不同的按钮**——之前把它们压在同一点，开镜的按住把开火的点击吃掉
  了，所以 ZR 变成开镜。开火是右侧那个子弹图标的按钮（引擎 729,375），开镜是右下角
  四个箭头围一个点的圆环（828,461）。
* **下蹲**改为按 HUD 布局文件记录的位置（其 480x320 设计空间换算到本屏为
  43,437），并且用按住而不是点击。开火的 729,375 也是同一套换算得出的，与截图
  量出来的位置一致。
* `debug.log` 不再被触摸日志刷屏：只记录前 24 次。

### 未改动

移动摇杆、视角摇杆、冲刺、开镜、换弹、手雷、换枪与 1.0.0 完全一致。

### 下蹲说明

如果 A 仍然会把移动摇杆拽到左下角，那个角可能就是摇杆自己的抓取区、而不是按钮：
打开 \[debug] touch_probe\，用手指点一下那个图标，\debug.log\ 会打印它落在哪个
引擎像素上。

### 安装

把 `rainbowsix_shadow_vanguard_nx_sd_v1.0.1.zip` 解压到 SD 卡根目录，像之前一样
把自备的 APK 和 `gameloft/games/GloftR6HP/` 放到 NRO 旁边即可。
