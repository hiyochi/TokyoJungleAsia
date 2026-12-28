# Tokyo Jungle Recomp __VERSION__（亚洲版支持 Fork）

本版本来自 Fork **hiyochi/TokyoJungleAsia**（基线：上游 TokyoJungleRecomp + ps3recomp），新增 PS3 亚洲版《东京丛林》静态重编译支持，并从 `dysasm/ps3recomp-ce` 移植了 HLE 差分追踪、7.1 声道下混/限幅和 GCM 时钟修复。

## 下载与使用（Windows 10/11 x64）

1. 下载下方的 **`__ZIP_NAME__`** 并完整解压（不要直接在压缩软件里双击运行 exe）。
   zip 根目录直接是 `TokyoJungle.exe`、`source\`、`tools\`；比如把 zip 和 ISO 都放在 `E:\game\Tokyo Jungle`，可以解压到子目录 `app`（即 `E:\game\Tokyo Jungle\app\TokyoJungle.exe`）。
2. 准备好**你自己正版持有**的游戏拷贝（v1.00，不含 1.01 更新），**支持直接给 `.iso` 镜像，无需手动解包**：
   - **亚洲版**：PSN `NPHA80203` 或光盘 `BCAS20233`（`.iso` 镜像，或含 `PARAM.SFO` 和 `USRDIR\EBOOT.BIN` 的解包文件夹 / `PS3_GAME` 目录）。
   - 亚洲版 `EBOOT.BIN` 为光盘 SELF，**不需要 `.rap` 授权文件**，也没有 `tj.edat`。
   - 美版 PSN `NPUA80523` / 欧版 PSN `NPEA00275` v1.00 同样支持（需要对应 `.rap`）。
3. 图形界面（推荐）：双击 **`TokyoJungle.exe`**。启动器会自动发现它旁边（`gamedata\` 内也算）或**上一级目录**里的 `.iso` 和解包目录并自动填好；也可以点 **Game ISO or folder** 在菜单里选 **Choose a game ISO (.iso)…** 或 **Choose an extracted game folder…**。确认亚版显示 `License: not required` 后点击 **Build the game**（构建时自动解 ISO 到 `gamedata\`，压缩包已内置 zig / Python / CMake / Ninja / FFmpeg 和打好补丁的源码，**无需 Visual Studio、Git 或 winget**）。
4. 构建完成后点击 **Play**（或运行 `TokyoJungle.exe -play`）开始游戏。

也可以跳过界面直接用 PowerShell 一条命令从 ISO 构建（注意 **必须带 `-Bundled`、`-Root` 指向解压后的 zip 根目录**）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File "E:\game\Tokyo Jungle\app\source\tokyojungle\scripts\tj_build_all.ps1" `
  -Root "E:\game\Tokyo Jungle\app" -Bundled -Iso "E:\game\Tokyo Jungle\你的亚版镜像.iso"
```

**默认特点（亚版）**：繁体中文（`lang/CH`，可在设置里切换韩文 `lang/KO`）、微软正黑 + 韩文 Malgun 伴侣字体回退（无缺字方块）、原生 `○` 确认（键盘 `F`）、免 HDD 安装直接读取、`BCAS20233-AUTO-` 存档前缀。启动器窗口在简体中文版 Windows 上默认显示简体中文界面（可在 `launcher.ini` 的 `[launcher]` 段用 `ui_lang=en` 切回英文，与游戏内语言互不影响）。

**内置检查更新与一键自升级（独立解压包）：** 包含此功能的启动器会在窗口显示时后台检查本仓库正式版 Release，发现新版本后点击绿色 **立即升级 / Update now** 即可按 `SHA256SUMS.txt` 校验并自升级（保留存档、设置、已解包游戏数据与玩家 ISO/.rap；升级后按提示重新构建游戏）。也可运行 `TokyoJungle.exe --check-update` 手动触发。`--prepare` 与 Git 源码目录不会自升级；通过 RecompLauncher 下载（或收录进其游戏库）的安装始终交给 RecompLauncher 的“更新”页/自动更新管理——即使绕过 RecompLauncher 直接双击 `TokyoJungle.exe`，也会通过其 `library.json` 等记录识别并完全跳过自升级与联网检查（不显示升级按钮，仅留一行只读提示）。更早版本的启动器需先手动解压本包覆盖一次以获得自升级能力。

> 关于 RPCS3 解密：不传 `-Rpcs3` 时脚本只自动查找 `C:\Emulator\PS3\rpcs3.exe`、`%ProgramFiles%\RPCS3\rpcs3.exe` 和 `.build\rpcs3\rpcs3.exe`，找不到会自动从 GitHub 官方仓库下载便携 RPCS3 到解压目录的 `.build\rpcs3`（完全隔离，不碰你装在别处的模拟器）。命令行也可加 `-Rpcs3 <rpcs3.exe路径>` 指定现有的 RPCS3。详情见压缩包内 `source\tokyojungle\README.zh-CN.md`。

## 超宽屏与 Hor+ 视野扩展

超宽屏默认保持 16:9 画面比例，两侧留黑边。想看见左右两侧更多场景，可在启动器中选择宽于 16:9 的目标输出分辨率，勾选「Hor+ 视野扩展（实验性）」，再点击「开始游戏」保存。也可在 `launcher.ini` 的 `[video]` 段设置 `horplus=1`。

Hor+ 默认关闭。开启后，垂直构图和 3D 物体比例保持不变。已在亚洲版生存模式教程中实测 3440×1440 和 5120×1440，确认开场镜头平移时，小狗越过原 16:9 边界后仍然可见。其他关卡尚未全面验证。部分 HUD 仍居中显示，预渲染动画可能拉伸。

## SHA-256

```text
__SHA256__  __ZIP_NAME__
```

## 合规声明

此压缩包**不包含任何索尼版权内容**：不含游戏 `EBOOT`、`tj.edat`、文本、音视频、字体或 `.rap` 授权文件。游戏代码由玩家在自己电脑上使用自己的游戏文件即时重编译生成。

## 已知测试范围

已在 Windows 11 上对 `BCAS20233` v1.00（含文件名标注为 `NPHA80203.iso` 的亚版重打包盘，内部同为 `BCAS20233` v1.00）完成实机验证：启动到标题、开场 CG 繁中字幕、`○` 确认进入 Survival、生存模式 3D 实机约 60 FPS、繁体中文与韩文任务文字渲染、首次存档原子写入及干净退出。长时间跨年生存局、剧情模式通关和 v1.01 更新版未做测试。

---

**Commit:** `__COMMIT__`
**源码与文档（中文说明见 `README.zh-CN.md`）：** https://github.com/hiyochi/TokyoJungleAsia
