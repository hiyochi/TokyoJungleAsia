# Tokyo Jungle Recomp __VERSION__（亚洲版支持 Fork）

本版本来自 Fork **hiyochi/TokyoJungleAsia**（基线：上游 TokyoJungleRecomp + ps3recomp），新增 PS3 亚洲版《东京丛林》静态重编译支持，并从 `dysasm/ps3recomp-ce` 移植了 HLE 差分追踪、7.1 声道下混/限幅和 GCM 时钟修复。

## 下载与使用（Windows 10/11 x64）

1. 下载下方的 **`__ZIP_NAME__`** 并完整解压到一个新文件夹（不要直接在压缩软件里双击运行 exe，也不要解压到嵌套多层临时目录）。
2. 准备好**你自己正版持有**的游戏拷贝（v1.00，不含 1.01 更新）：
   - **亚洲版**：PSN `NPHA80203` 或光盘 `BCAS20233`（解压后的游戏文件夹，含 `PARAM.SFO` 和 `USRDIR\EBOOT.BIN`；也支持外层含 `PS3_GAME` 的目录）。
   - 亚洲版 `EBOOT.BIN` 为光盘 SELF，**不需要 `.rap` 授权文件**，也没有 `tj.edat`。
   - 美版 PSN `NPUA80523` / 欧版 PSN `NPEA00275` v1.00 同样支持（需要对应 `.rap`）。
3. 双击解压目录里的 **`TokyoJungle.exe`**，选择游戏文件夹，点击 **Build the game** 即可在本机一键构建（压缩包已内置 zig / Python / CMake / Ninja / FFmpeg 和打完全部补丁的源码，**无需安装 Visual Studio、Git 或 winget**）。
4. 构建完成后点击 **Play**（或运行 `TokyoJungle.exe -play`）开始游戏。

**默认特点（亚版）**：繁体中文（`lang/CH`，可在设置里切换韩文 `lang/KO`）、微软正黑 + 韩文 Malgun 伴侣字体回退（无缺字方块）、原生 `○` 确认（键盘 `F`）、免 HDD 安装直接读取、`BCAS20233-AUTO-` 存档前缀。

> 如果你手上只有 **`.iso`** 镜像文件而不是解包文件夹：用解包工具（或仓库里的 `scripts/extract_iso.py`）提取其中的 `PS3_GAME` 文件夹，然后在启动器里选择该文件夹或它的父目录即可。详情见 `README.zh-CN.md`。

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
