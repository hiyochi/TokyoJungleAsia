# Tokyo Jungle Recomp __VERSION__（亚洲版支持 Fork）

本版本来自 Fork **hiyochi/TokyoJungleAsia**（基线：上游 `sumeriangod/TokyoJungleRecomp` + `ps3recomp`，当前共 **24 个补丁**），在保留美版（`NPUA80523`）与欧版（`NPEA00275`）支持的基础上，新增亚洲版支持、画质与超宽屏增强、原生启动器升级、F3 作弊菜单、Recomp Achievements 接入以及 `ps3recomp-ce` 独立修复。

## 本版更新（__VERSION__）

- **作弊期间 Recomp Achievements 会话自动记为 Casual**：当成就桥在 RecompLauncher（`RL_SESSION`）或 Test Mode（`RL_ACH_TEST`）下激活时，任何实际修改作弊开关/移速倍率的操作、或成功执行一次 **立即补满生命与饱食**，都会通过 `rl_ach_casual("cheats")` 把当前会话标记为 Casual（由 15 ms 作弊工作线程发送、每进程去重一次）。重复设置相同值、非法参数或菜单里补满失败不会误触发。Casual 后解锁弹窗与进度照常记录，但不计入 Ranked 积分和排行榜；本次会话内不可撤销，重启游戏即可恢复 Ranked。未通过 RecompLauncher 启动的独立游玩完全不受影响。
- **线上成就托管列表修复（网站侧已生效）**：解决亚版无白金杯导致金杯（PS3 奖杯 `id 0`，King of the Jungle）被平台按惯例省略的问题。托管列表用 `"native"` 字段映射保留已有列表 ID `1–12`（不动已有玩家进度），新增 `"id": 13, "native": 0` 代表金杯，并恢复剧情真结局 `type: "win"` 与在线奖杯 `bonus: true`；线上 `can_beat` 已恢复正常。仓库附带对应的托管上传 JSON（`tools/achievements/ps3-hosted-list.json`）及映射测试。
- **升级后需要一次引擎重建，但跳过 Python 提升**：本版改动了 `src/` 下手写 C++ 代码，引擎指纹随之更新；补丁、提升脚本与游戏 ELF 未变，因此 `lift` 子指纹不变，会自动跳过耗时的 PPU/SPU Python 提升，只走本地 Ninja 增量编译与链接，明显快于首次 15–30 分钟的全量构建。存档、设置、已解包游戏和缓存均保留。

## 相比上游的主要变更

- **亚洲版 v1.00 完整支持（`NPHA80203` PSN / `BCAS20233` 光盘）**：免 `.rap` 授权文件、无 `tj.edat`、免 HDD 安装直接读取、`BCAS20233-AUTO-` 原子存档、原生 `○` 确认（键盘 `F`，可用 `enter_button=1` 切回 `×`）。
- **中日韩字体与渲染质量修复**：繁中（`lang/CH`）与韩文（`lang/KO`）优先微软正黑 + `malgun.ttf` 伴侣补字，无缺字方块；新增 Windows GDI TrueType Hinting、EM 高度缩放、字重映射与 Alpha Gamma 校正（`TJ_FONT_HINTING` / `TJ_FONT_GAMMA`）。
- **输出分辨率解耦与超宽屏（含实验性 Hor+）**：支持独立设置目标输出分辨率（显示器原生、720p/900p/1080p/1440p/4K 与 21:9 预设）及 Catmull-Rom 双三次 / **AMD FSR 1**（EASU + RCAS）重采样；超宽屏默认保持 16:9 黑边（`fit`），可选开启实验性 Hor+ 视野扩展（SPU 几何剔除与顶点投影共用水平缩放）。
- **可选高画质渲染增强（第 22 个补丁 `tj-hq-enhancements.patch`，默认关闭/中性）**：强制各向异性过滤（2×–16×）、Mipmap LOD Bias（含 `auto`）、`SMAA_PRESET_ULTRA`、独立 RCAS 锐化与色彩调校（`postfx_ps`；F1 新增 **额外锐化** / **色彩调校**）、阴影贴图放大（1×/2×/4×）、离屏 RT 安全放大（1×–3×）、10-bit 交换链（`R10G10B10A2_UNORM`，失败自动回退 `RGBA8`，已修复跨格式拷贝问题）以及运行时 DDS 纹理哈希导出 / 替换（DXT1/3/5、RGBA8、BGRA8、DX10 BC7）。
- **启动器与游戏内菜单升级**：
  - 支持直接选择或自动发现 `.iso` 光盘镜像（内置 `extract_iso.py` 自动解包到 `gamedata\`）。
  - 启动器与游戏内 F1/F2 菜单支持**简体中文 / 英文双语**（简体中文 Windows 默认中文，`ui_lang=en` 可切回英文）。
  - **F3 独立作弊菜单**（第 24 个补丁 `tj-cheat-menu.patch` + `post_lift.py` 帧内移速钩子，中英双语）：无限生命、永不饥饿、无限体力、**移动速度（1x–2x，`0.1x` 步进，仅玩家角色、走碰撞不穿墙、不影响 NPC 与音频）**、强力攻击、零毒性，以及“立即补满生命与饱食”动作；所有作弊仅本次运行有效、退出自动重置，不写配置或存档。
  - **60 Hz 帧节奏平滑修复与垂直同步源可选（`[video] vblank_source`）**：2K/4K 内部分辨率下可选 VBlank 计时源（`auto` / `qpc` / `display`），默认 `auto` 在 **60 Hz 及非 60 整数倍（如 144 Hz）** 显示器上使用稳定的 **QPC 60 Hz 节拍**，修复无边框 DWM 合成下 `WaitForVBlank` 显示器锁定导致的帧间隔抖动与 50 ms 看门狗回退；**120/240 Hz 等 60 整数倍高刷屏**自动使用显示器节拍锁定并启用 `TJ_PRESENT_PHASE=1`。RecompLauncher 同步提供 Advanced → VBlank Sync Source 选项。
  - 主界面新增 **画质增强…** 弹窗（集中管理上述 10 项参数，支持方向键、恢复默认、取消回滚）。
  - 内置实时日志查看器（自动刷新，取代外部记事本）；从启动器启动游戏时隐藏控制台窗口。
  - **主界面 FSR 1 快捷预设开关行为修正（不再劫持或偷偷落盘）**：勾选 FSR 1 快捷框不再直接绕过保存流程把 `smoothing` 写进 `launcher.ini`（按 Esc / Quit 退出曾会残留半截修改），统一改为内存暂存、点 Play / 确定才保存；勾选后手动选「窗口模式」不再被启动时强行改回全屏；取消勾选只恢复目标输出为「跟随内部渲染」，不再把用户当前滤镜强改回 SMAA；打开启动器时勾选状态按真实 `output_res` 与 `smoothing` 推导，不再因 F1 改过滤波而显示错误的勾。
  - 独立解压包支持检查更新与 SHA-256 校验一键自升级（RecompLauncher 托管安装自动交给 RecompLauncher 管理）。
  - **检查更新防 HTTP 403 与可选 `GH_TOKEN` 认证**：默认检查最新版本优先走网页 `github.com/hiyochi/TokyoJungleAsia/releases/latest` 的 **302 跳转 Location 解析 tag**（不走 REST API，**不占每 IP 60 次/小时未认证额度**，避免共享代理/VPN 出口 IP 额度耗尽导致 403），再按 tag 拼官方 `github.com/.../releases/download/<tag>/` 下载与 `SHA256SUMS.txt` 地址；跳转方式失败（非用户取消）时回退原 REST API JSON 检查，并支持读取 `GH_TOKEN` / `GITHUB_TOKEN` 作为 `Bearer` 认证（5000 次/小时额度）。token 头严格限定仅在 HTTPS `api.github.com` 发送，绝不带往 `github.com` 下载/CDN/回环地址，也不写日志；403/401 等非 200 错误日志会记录 `x-ratelimit-remaining` 与 GitHub `message` 便于诊断。另修复了 `WINHTTP_DISABLE_REDIRECTS` 设在 session 句柄被 WinHTTP 忽略导致自动跟随跳转的问题（改设在 request 句柄上）。
  - **智能增量更新（内容指纹 + 跨升级缓存保留）**：引擎新旧判断从「整个仓库 Git 提交号」改为只对真正影响引擎二进制的输入（`patches/`、`src/` 手写代码、`scripts/*.py` 转换脚本、`third_party`、`CMakeLists.txt`、ps3recomp 固定提交、区域、游戏 ELF 等）计算 SHA-256 指纹（`scripts/tj_engine_fingerprint.ps1`），bundled 构建写入 `engine\version.txt` 并由启动器 `engine_current()` 实时核对：**只改启动器 UI、README 或发布说明的版本更新后秒过、不再重编译引擎**（含 RecompLauncher 的 `prepare` / `already_built`）。确实改了引擎输入时：仅 `src/` 等编译期代码变化会**跳过 Python PPU/SPU 提升**，直接用保留在 `.build\engine-build` 的 Ninja 缓存增量重编译；`generated` 通过目录联接持久放在 `<DataRoot>\.build\generated`，自升级整体替换 `source\` 时不再丢失（删除链接时绝不跟随链接删除目标内容，兼容 PS 5.1）。指纹脚本只用 .NET 原生 API（不依赖 `Get-FileHash` 等模块命令），从 PowerShell 7 / CI 环境调用 Windows PowerShell 5.1 时同样稳定。显式 `--rebuild` 仍保留全量清理重建语义。注意：从本机制之前的旧版本（如 v0.5.2）首次升级到本版本时，会执行一次全量构建以迁移到持久缓存并记录内容指纹，此后即可享受增量更新。
- **RecompLauncher 完整支持与成就系统（实验性）**：`recomplauncher.json` 已全面迁移至 `{data}`（`recompdata`）便携目录（保留 `saves` 原顺序无缝兼容迁移），支持 `.iso`、Redump 正版校验徽章、完整的 `keeps_copy` 重建（`folders.game`、`start.args` 不再依赖源 ISO、修复 `already_built()` 在删除源 ISO 后误判）、`prepare.options` 显式 RPCS3 下载许可勾选与 SHA-256 强制校验、PowerShell / 日志 UTF-8 输出、托管模式下禁用崩溃弹窗与原生 GUI 回退，将本地游戏路径拆至不同步的 `local-paths.ini`，并暴露全部画质增强参数及纹理目录快捷入口；接入 **Recomp Achievements**（原生 13 奖杯多语言上报）、**Rich Presence** 与**排行榜分数上报**（仅在 `RL_SESSION` / `RL_ACH_TEST` 下激活）。
- **音频、GCM 与调试工具（移植自 `dysasm/ps3recomp-ce`）**：ITU-R 7.1 声道下混 + 1 ms 峰值限幅（消除大音量爆音）、WASAPI 打开失败清理重开、`cellGcmGetLastFlipTime` 微秒时钟单位修复、默认 GCM FIFO 字大小、`cellSail` 回调 `userParam` 回传修复，以及可选 HLE / 系统调用 JSONL 追踪与 RPCS3 差分对比工具（`tools/hle_trace/`）。

## 下载与使用（Windows 10/11 x64）

**RecompLauncher 商店一键安装（推荐）**：已在 RecompLauncher 上架为 [Tokyo Jungle Recomp (Asia)](https://recomplauncher.com/game/tokyojungleasia)（作者 `hiyochi`，目录 ID `tokyojungleasia`）。在商店页 Set Up、按提示选择你自己的 v1.00 游戏拷贝即可，更新与云存档由 RecompLauncher 管理。下方 zip 适合不使用 RecompLauncher 的独立安装玩家。

1. 下载下方的 **`__ZIP_NAME__`** 并完整解压（不要直接在压缩软件里双击运行 exe）。
   zip 根目录直接是 `TokyoJungle.exe`、`source\`、`tools\`；比如把 zip 和 ISO 都放在 `E:\game\Tokyo Jungle`，可以解压到子目录 `app`（即 `E:\game\Tokyo Jungle\app\TokyoJungle.exe`）。
2. 准备好**你自己正版持有**的游戏拷贝（v1.00，不含 1.01 更新），**支持直接给 `.iso` 镜像，无需手动解包**：
   - **亚洲版**：PSN `NPHA80203` 或光盘 `BCAS20233`（`.iso` 镜像，或含 `PARAM.SFO` 和 `USRDIR\EBOOT.BIN` 的解包文件夹 / `PS3_GAME` 目录）。无需 `.rap` 授权文件，无 `tj.edat`。
   - **美版 / 欧版**：PSN `NPUA80523` / `NPEA00275` v1.00（需对应 `.rap`）。
3. **图形界面（推荐）**：双击 **`TokyoJungle.exe`**，确认自动识别（或手动选择 `.iso` / 解包目录）后点击 **Build the game / 构建游戏**（内置 zig / Python / CMake / Ninja / FFmpeg 与打好补丁的源码，**无需 Visual Studio、Git 或 winget**）。
4. 构建完成后点击 **Play / 开始游戏**（或运行 `TokyoJungle.exe -play`）。

也可以用 PowerShell 一条命令从 ISO 构建（**必须带 `-Bundled`、`-Root` 指向解压后的 zip 根目录**）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File "E:\game\Tokyo Jungle\app\source\tokyojungle\scripts\tj_build_all.ps1" `
  -Root "E:\game\Tokyo Jungle\app" -Bundled -Iso "E:\game\Tokyo Jungle\你的亚版镜像.iso"
```

> 关于 RPCS3 解密：不传 `-Rpcs3` 时脚本只自动查找 `C:\Emulator\PS3\rpcs3.exe`、`%ProgramFiles%\RPCS3\rpcs3.exe` 和 `.build\rpcs3\rpcs3.exe`，找不到会自动从 GitHub 官方仓库下载便携 RPCS3 到解压目录的 `.build\rpcs3`（完全隔离，不碰你装在别处的模拟器）。也可加 `-Rpcs3 <rpcs3.exe路径>` 指定现有 RPCS3。详见压缩包内 `source\tokyojungle\README.zh-CN.md`。

## 画质增强与超宽屏说明

- **画质增强**：点击启动器主界面右侧的 **画质增强…**（`Quality…`）按钮按需开启，或直接编辑 `launcher.ini`。所有新增参数默认关闭/中性，不影响默认画质与性能；游戏内按 **F1** 可实时调节 **额外锐化** 与 **色彩调校**。
- **垂直同步源调节与性能开关提醒**：60 Hz 显示器默认 `vblank_source=auto` 已自动走 QPC 平滑节拍；如需手动指定可在 `launcher.ini` 的 `[video]` 写 `vblank_source=qpc`（纯软件 60 Hz 节拍）或 `vblank_source=display`（旧版显示器垂直同步锁定，适合 120/240 Hz 屏），重启游戏生效。另请**不要手动关闭 `TJ_TEXTURE_WRITE_WATCH`**（启动器默认开启为 `1`）：关闭后干净纹理快照无法复用，实测 3D 场景会跌到约 20–23 FPS。
- **超宽屏与 Hor+**：超宽屏默认保持 16:9 比例并两侧留黑边（`fit`）。选择宽于 16:9 的目标输出分辨率后，勾选「Hor+ 视野扩展（实验性）」并点击「开始游戏」保存（或设置 `[video] horplus=1`）即可扩大水平视野。部分 HUD 仍居中显示，预渲染动画可能拉伸。
- **DLC 导入与移动目录修复（同步上游 v0.3.4 / v0.3.5）**：设置窗口底部新增 **DLC** 按钮，可导入你自己的 `.pkg`（每个包旁需放同名 content ID 对应的 `.rap`），解密结果放在 `engine\dlc`（RecompLauncher 数据模式下为 `<data>\engine\dlc`），不改原游戏目录、追加 DLC 不重编译。从本版之前的旧构建升级后，请先运行一次 `TokyoJungle.exe --rebuild` 让运行时带上 `TJ_DLC_DIR` 支持。RecompLauncher 下按住 **Shift** 启动已构建的游戏可打开本窗口使用 DLC 按钮；导入日志在 **Logs -> dlc.log** 查看。另外，移动或重命名整个游戏文件夹后 CMake 缓存目录失配已会自动清理重建。

## SHA-256

```text
__SHA256__  __ZIP_NAME__
```

## 合规声明

此压缩包**不包含任何索尼版权内容**：不含游戏 `EBOOT`、`tj.edat`、文本、音视频、字体或 `.rap` 授权文件。游戏代码由玩家在自己电脑上使用自己的游戏文件即时重编译生成。

## 已知测试范围

- 已在 Windows 11 上对 `BCAS20233` v1.00（含文件名标注为 `NPHA80203.iso` 的亚版重打包盘）验证：启动到标题、开场 CG 繁中字幕、`○` 确认进入 Survival、生存模式 3D 实机约 60 FPS、繁中与韩文任务文字渲染、首次存档原子写入及干净退出。
- 已在亚洲版生存模式教程验证 Hor+（3440×1440 与 5120×1440），开场镜头平移时小狗越过原 16:9 边界后仍可见；其他关卡尚未全面验证。
- 已实机验证全套高画质增强组合（相对路径 `gamedata\NPHA80203`、`scale=2`、`output_res=monitor`、`aniso=16`、`lod_bias=auto`、`shadow_scale=2`、`backbuffer_10bit=1`、`smaa_ultra=1`、`post_sharp=25`、`color_grade=1`），稳定 60.00 FPS、无 D3D12 错误并干净退出；`offrt_scale=2` 与 `tex_dump` / `tex_replace` 实机交互及长时间生存局仍待进一步验证。
- 已实机验证 F3 作弊菜单及作弊效果：无限生命、零毒性、永不饥饿标志位与 1x / 1.5x / 2x 移动速度倍率均按预期生效，菜单正常开关且游戏干净退出。
- 已实机 A/B 验证 `vblank_source`：1080p 60 Hz 显示器、2K 内部 + 1080p FSR 1 输出下，QPC 节拍游玩段稳定 59–60 FPS（优于 `display` 锁定）；120/240 Hz 高刷下的 `auto` 分支已通过单元测试，但未在高刷屏实机测试。另实测关闭 `TJ_TEXTURE_WRITE_WATCH` 会导致贴图快照复用失效、帧率跌至约 20–23 FPS，默认保持开启。
- 智能增量更新：引擎内容指纹规则（启动器/文档改动不改变指纹、`src/` 改动不改变 Lift 指纹、提升脚本/补丁/ELF/区域变化正确改变指纹）、启动器 `engine_current` 的指纹/旧提交回退判断及 PS 5.1 Junction 迁移与链接删除语义均有自动化测试覆盖；跨版本全流程升级重建耗时变化视玩家磁盘与改动范围而定。
- FSR 1 快捷预设修正：点击只改内存不写盘（重载/Esc 无残留）、Play/确定保存、窗口模式不被覆盖、F1 改滤镜后勾选状态准确、取消不覆盖用户滤镜，均通过包含真实 `launcher.ini` 读写的 C 模拟点击测试覆盖（未单独做人工 GUI 点击实测）。
- 检查更新防 403：302 tag 解析（含相对 Location、异常跳转拒绝、取消传播）、tag 拼地址完整下载与 SHA-256 校验、token 域名/HTTPS 隔离判定、模拟 403 限流头与消息诊断均通过本地 HTTP 测试服务器与 C harness 覆盖；另在真实 GitHub 网络上验证了默认 `update_check_latest` 302 主路径返回当前最新 tag，以及伪造 token 触发 API 401 `Bad credentials`（证明请求头确实送达且错误解析正常）。
- 剧情模式通关和 v1.01 更新版未做测试。

---

**Commit:** `__COMMIT__`
**源码与文档（中文说明见 `README.zh-CN.md`）：** https://github.com/hiyochi/TokyoJungleAsia
