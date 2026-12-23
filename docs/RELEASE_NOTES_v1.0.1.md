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
  In addition, `Game_nativeIsSlideEnable` had been left at `1` ("Xperia Play
  slider open"), which caused `Hud::UpdateActions` (`0x28f150`) to discard
  HUD Event 0 after the Fire button animated. Setting `nativeIsSlideEnable(0)`
  enables both on-screen Fire (engine `712,372`, covering both on-foot and
  turret HUDs, single-shot and automatic hold) and `run_button` sprint, while
  ZL (`828,461`) stays independent so aiming and shooting work simultaneously.
* **Crouch no longer drags the left movement stick.** In `HUD1.array`,
  `move_dead_zone` (child #28, circle radius 81 around `70,250` after
  `MenuControl::Load`'s `+150` padding) comes after `crouch` (child #26,
  `83x99` box around `24,291`) and steals overlapping touches in
  `CollideTouchPoint`. Engine pixel `10,472` (`pos480 = 5,314`, distance
  `91.2 > 81`) hits `crouch` cleanly without touching `move_dead_zone`.
* **Runtime updated to android32 v2.0.0** (SaltyNX FPS/RES reporting, 5 s log
  flushing during play, C++ exception unwind fix, and optional experimental
  `deko3d` / `dkgl32` package with `texture` uniform shadowing fix).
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
* **开火和开镜是两个不同的按钮**——之前把它们压在同一点，开镜的按住把开火的点击吃掉
  了，所以 ZR 变成开镜。同时启动时遗留了 `Game_nativeIsSlideEnable(1)`（滑盖打开），
  导致 `Hud::UpdateActions`（`0x28f150`）在开火按钮播放按下动画后直接丢弃了 HUD
  Event 0。现已改为 `nativeIsSlideEnable(0)`，开火点设为 `712,372`（同时覆盖步战与
  机枪塔 HUD，支持单击点射与长按连发），并与 ZL 开镜（`828,461`）完全独立，可边开镜边射击。
* **左下角下蹲不再误拖动左摇杆。** `HUD1.array` 中 `move_dead_zone`（第 28 号子节点，
  经 `MenuControl::Load` `+150` 扩展后在 `70,250` 处形成半径 81 的圆形抓取区）排在
  `crouch`（第 26 号子节点，`24,291` 处 `83x99` 矩形）之后，`CollideTouchPoint` 会让后序
  子节点覆盖前序命中。现将下蹲点移至 `10,472`（`pos480 = 5,314`，距摇杆中心 `91.2 > 81`），
  100% 命中 `crouch` 且绝不触发左摇杆移动。
* **运行库同步升级至 android32 v2.0.0**（支持 SaltyNX 状态监视器显示帧率/分辨率、每 5 秒
  日志落盘、C++ 异常表修复，以及修复了 `texture` 采样器命名冲突的 `dkgl32` 实验包）。
* `debug.log` 不再被触摸日志刷屏：只记录前 24 次。

### 未改动

移动摇杆、视角摇杆、冲刺、开镜、换弹、手雷、换枪与 1.0.0 完全一致。

### 安装

把 `rainbowsix_shadow_vanguard_nx_sd_v1.0.1.zip` 解压到 SD 卡根目录，像之前一样
把自备的 APK 和 `gameloft/games/GloftR6HP/` 放到 NRO 旁边即可。
