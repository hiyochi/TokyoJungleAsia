# Tokyo Jungle Recomp（东京丛林重编译版）

**简体中文** | [English](README.md)

<p align="center"><a href="https://recomplauncher.com/game/tokyojungleasia"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a></p>

<p align="center"><i>上方徽章直达本 Fork 自己的 RecompLauncher 商店条目（支持亚版，也支持美/欧 v1.00）。不想装 RecompLauncher、想独立解压运行时，请使用本仓库 <a href="https://github.com/hiyochi/TokyoJungleAsia/releases/latest">GitHub Releases</a> 的一键构建包。</i></p>

> **关于本 Fork（TokyoJungleAsia）**：本仓库是上游
> [sumeriangod/TokyoJungleRecomp](https://github.com/sumeriangod/TokyoJungleRecomp) 的衍生版本（维护者 `hiyochi`），在完整保留美版/欧版支持的基础上新增
> **亚洲版（`NPHA80203` PSN / `BCAS20233` 光盘）** 支持、**直接 ISO 解包与免 `.rap` 构建**、**GitHub Actions 预编译一键构建包**（[Releases 直达](https://github.com/hiyochi/TokyoJungleAsia/releases/latest)，`v0.1.1` 起一键包和启动器均可直接吃 `.iso`），并移植了
> [dysasm/ps3recomp-ce](https://github.com/dysasm/ps3recomp-ce) 的独立音频/GCM 修复与 HLE 差分调试工具。下方正文保留原版说明结构并融入了本 Fork 特性；英文原版结构说明见 [README.md](README.md)（含英文版 [About this fork](README.md#about-this-fork-tokyojungleasia) 总表）。

《东京丛林》（**Tokyo Jungle**，PS3，2012）的原生 Windows 移植版，通过
[ps3recomp](https://github.com/sp00nznet/ps3recomp) 进行**静态重编译（static recompilation）**。游戏的 PowerPC 代码（PPU）和
18 个 SPU 程序会被翻译成 C/C++ 并在你的电脑上编译；原生运行时替代 PS3 系统软件、声音和输入处理，PS3 图形（RSX）在
Direct3D 12 上运行。**运行时没有任何模拟器代码**。

![Tokyo Jungle running natively, the title screen](assets/title-screen.gif)

- **美版与欧版 PSN**：支持北美版与欧洲版，包含欧版的 13 种语言（意大利语、法语、德语、西班牙语等），启动器可选语言。
- **亚洲版（本 Fork 新增）**：支持亚洲 PSN 版（`NPHA80203`）与亚洲光盘版（`BCAS20233`）v1.00，提供繁体中文与韩文文本、
  CJK 系统字体回退加韩文 Hangul 伴侣字库补字；**无需 `.rap` 授权文件，也没有 `tj.edat`**。
- **60 FPS、2K 与 4K，支持 FSR 1 超分**：支持 SMAA、FXAA 或 **AMD FSR 1**（EASU 空间超分 + RCAS 锐化）平滑/超分，自带帧率计数器。
- **接入 Recomp Achievements（实验性）**：在 [RecompLauncher](https://recomplauncher.com) 下启动时上报游戏**原生 PS3 奖杯**（共 13 个），弹出成就提示并支持排行榜积分档案的 Beaten/Mastered 记录（详见[Recomp Achievements](#recomp-achievements实验性)）。
- **PC 操控**：键盘、鼠标按键、Xbox 手柄与 PlayStation 手柄（DualSense / DualShock 4）均可使用，游戏内可改键；
  菜单会显示你的按键而非 PS3 按键。
- **更安全的存档**：单次存档失败不会破坏上一份存档（事务式写入）。
- **免 HDD 安装直接运行与原生亚版行为**：`PS3_HDD_GAME_ALIASES` 与 VFS 映射把 `/dev_hdd0/game/NPHA80203` 和
  `/dev_hdd0/game/BCAS20233` 都映射到解包根目录，光盘跳过硬盘安装直接读取资源；原生 `○` 确认（键盘 `F`）、`BCAS20233-AUTO-`
  存档前缀（原子防坏档）、只读 `fsync` 修复与 SDK `cellMsgDialog` 语义修复（避免 `DIALOG_NOT_OPENED` 循环）。
- **直接 ISO 构建与免 `.rap` 安装界面**：启动器本身（`v0.1.1+`）就能直接选 `.iso` 文件并自动发现旁边的 `.iso`（支持启动器同级、上一级目录及解包子目录），
  直接读取 ISO 内的 `PARAM.SFO` 显示亚版标识并点亮 **Build the game**（显示 `License not required`）；构建时自动用自带纯标准库 `scripts/extract_iso.py` 把 `PS3_GAME` 解到 `gamedata\<ISO 名>`。
  `tj_build_all.ps1` 支持 `-Iso`（或自动扫描 `-Root` 根目录 ISO）与 `-Game <目录或 .iso>`，自动识别 `PS3_GAME` 外层父目录并更新 `launcher.ini`。
- **GitHub Actions 预编译一键构建包**：本仓库 [Releases](https://github.com/hiyochi/TokyoJungleAsia/releases/latest) 发布自带源码、24 个补丁与便携工具链的
  压缩包（不含游戏数据），发版前 CI 自动做版权黑名单扫描、Python 隔离导入与内置 zig 编译自检。
- **独立移植的音频与 GCM 修正**：修复了 8 声道下混硬削波导致的爆音，修正了 `cellGcmGetLastFlipTime` 微秒时钟单位，回传了 SAIL 回调丢失的 `userParam`，
  并附带可选开启的 HLE/系统调用追踪与 RPCS3 差分对比工具（`tools/hle_trace/`）。

《东京丛林》曾是 PS3 数字版独占游戏，原开发工作室已解散，PS3 商店也已停止服务。上游项目最初是
[sp00nznet](https://github.com/sp00nznet) 发起的移植版 [SilvioDiaz/tokyojungle](https://github.com/SilvioDiaz/tokyojungle)
的分支，后由 `sumeriangod` 独立发展；本 Fork 在此基础上继续开发亚洲版支持。详见[致谢](#致谢)。

> **AI 参与说明**：上游项目的改动（欧版支持、启动器、4K、游戏内选项、SMAA 与构建流程）由 AI 代理（Claude）编写、
> 人类指导并实机测试。本 Fork 的亚洲版适配与 CE 移植部分同样由 AI 代理编写并进行了自动化与实机验证。

> **你需要自备正版游戏。** 本仓库不包含任何游戏数据：不含《东京丛林》的代码、素材、文本或授权文件。你需要把启动器指向
> 自己合法拥有的游戏拷贝，所有生成物都在你本机产生。切勿上传或分享 `engine` 目录、`EBOOT.ELF`、`tj.edat` 或 `generated/`。

## 立即游玩

你需要 Windows 10/11（64 位）、约 10 GB 可用空间，以及**你自己的** v1.00（不含 1.01 更新）游戏拷贝：

- **美版 PSN（`NPUA80523`）或欧版 PSN（`NPEA00275`）**：需要对应的 `.rap` 授权文件。
- **亚洲版（`NPHA80203` PSN 或 `BCAS20233` 光盘）**：光盘版 `EBOOT.BIN` 是光盘 SELF，通过 RPCS3 解密时**不需要 `.rap`**，
  且资源直接位于 `USRDIR/DATA` 下，**没有 `tj.edat`**。

> **亚版 ISO 的常见误区**：网上名为 `NPHA80203.iso` 的文件有些是重打包的光盘镜像，其内部 `PARAM.SFO` 的 `TITLE_ID` 仍然是
> `BCAS20233`（`APP_VER = 01.00`）。本项目同时接受 `NPHA80203` 和 `BCAS20233`，统一归入 `TJ_REGION=AS` 处理；
> 只要解密出的 `EBOOT.ELF` SHA-256 匹配（见 [docs/GAME_INPUT_HASHES.md](docs/GAME_INPUT_HASHES.md)）即可。

**亚版请使用本 Fork 的构建产物**，不要下载上游预编译压缩包。上游
[Releases 页面](https://github.com/sumeriangod/TokyoJungleRecomp/releases) 上的 `TokyoJungle-Recomp-<version>-Windows-x64.zip`
只支持美/欧版。

### 商店一键安装：通过 RecompLauncher（推荐，最省事）

在 RecompLauncher 商店中搜索 **Tokyo Jungle Recomp (Asia)**，或直接打开本 Fork 的商店页
<https://recomplauncher.com/game/tokyojungleasia>，点击 Set Up 后按提示选择你自己的 v1.00 游戏拷贝（亚版直接选 `.iso` 或解包目录，无需 `.rap`）即可。
认准作者是 `hiyochi`：商店里另有上游的 `tokyojungle`（SilvioDiaz）和 `tokyojunglerecomp`（sumeriangod）条目，不要用它们装亚版。
安装、更新、设置页修改与云存档都由 RecompLauncher 管理。不想安装 RecompLauncher 时，再用下面的独立压缩包方式。

### 方式一：下载本 Fork 的 GitHub Release 一键构建包（独立运行、无需装编译环境）

到本仓库的 [Releases 页面](https://github.com/hiyochi/TokyoJungleAsia/releases/latest) 下载最新版（`v0.1.1` 及更新版本）的
`TokyoJungle-Recomp-<version>-Windows-x64.zip` 和 `SHA256SUMS.txt`。下载后可在 PowerShell 用下面命令核对哈希，
并与 `SHA256SUMS.txt` 内容比对：

```powershell
(Get-FileHash -Algorithm SHA256 .\TokyoJungle-Recomp-*.zip).Hash.ToLowerInvariant()
```

这个 zip 由 GitHub Actions 调用仓库自带的 `scripts/make_release.ps1` 自动打包，内部包含启动器 `TokyoJungle.exe`、
已打好全部补丁的源码（`source\`）以及便携版 zig / Python / CMake / Ninja / FFmpeg（`tools\`），**不含任何游戏数据**，
也**不需要安装 Visual Studio、Git 或 winget**。

**目录结构提示**：zip 根目录直接就是 `TokyoJungle.exe`、`source\`、`tools\`（没有统一的顶层外壳文件夹）。
如果你把 zip 和 `.iso` 放在同一个目录（例如 `E:\game\Tokyo Jungle`），推荐解压到它的子文件夹 `app`（Windows 右键
“全部解压”默认生成的同名子文件夹也可以，把下面路径里的 `app` 换成那个文件夹名即可）：

```powershell
Expand-Archive -LiteralPath "E:\game\Tokyo Jungle\TokyoJungle-Recomp-*.zip" -DestinationPath "E:\game\Tokyo Jungle\app"
```

接下来**二选一**：

#### 方式 1A：双击 `TokyoJungle.exe` 走图形界面（`v0.1.1+` 可直接选 `.iso`）

1. 双击 `app\TokyoJungle.exe`。
2. 在 **Game ISO or folder** 处：
   - **已经自动填好了**：启动器会自动查找它旁边的解包游戏目录（包括 `gamedata\<子目录>`），以及**它同级或上一级目录**里的
     `.iso` 文件——上面这种“ISO 在 `E:\game\Tokyo Jungle`、`TokyoJungle.exe` 在 `app\`”的摆法会被直接找到。
   - 没自动填或想换文件：点该按钮，在弹出菜单里选 **Choose a game ISO (.iso)…**（直接选镜像，无需手动解包）或
     **Choose an extracted game folder…**（选含 `PARAM.SFO` 和 `USRDIR` 的目录、`PS3_GAME` 或其父目录）。
   - 识别后下方提示会显示 `Asian disc release (BCAS20233). ISO: extracted automatically on build.`。
3. 亚版 **License** 显示 `License: not required for this release`（无需 `.rap`），直接点 **Build the game**。构建脚本会自动把
   ISO 解包到 `app\gamedata\<ISO 名>` 再编译（首次约 15–30 分钟，视 CPU 而定，窗口会显示当前进度）。
4. 完成后自动进入启动器设置页，选好分辨率和语言（繁體中文 / 한국어）点 **Play**（也可运行 `TokyoJungle.exe -play`）。
   以后再次双击 `TokyoJungle.exe` 会直接用上次构建的目录启动，不需要重新选 ISO。

> **如果你看到的是简体中文界面**（简体中文版 Windows 默认就是）：上面第 2–4 步对应的界面文字是——按钮 **游戏 ISO 或目录**（菜单项 **选择游戏 ISO 镜像 (.iso)…** / **选择已解包的游戏目录…**）、**授权文件** 一栏显示“无需授权文件”、按钮 **构建游戏**（日志按钮叫 **构建日志**），完成后点 **开始游戏**。界面语言与游戏内文字语言互不影响，切换方法见[启动器](#启动器)一节。

#### 方式 1B：在 Release 解压包上直接用 PowerShell 一条命令构建（跳过界面与手动解 ISO）

在任意 PowerShell 窗口执行（路径换成你的实际位置）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File "E:\game\Tokyo Jungle\app\source\tokyojungle\scripts\tj_build_all.ps1" `
  -Root "E:\game\Tokyo Jungle\app" -Bundled -Iso "E:\game\Tokyo Jungle\Tokyo Jungle (Asia) (Zh,Ko).iso"
```

- **在 Release 解压包里运行必须带 `-Bundled`**：它让脚本使用 zip 自带的 `tools\` 与已打好补丁的 `source\ps3recomp`，绝不调用
  winget / Git。漏掉 `-Bundled` 会误入下面的“源码开发者模式”，试图用 winget 安装 VS Build Tools、LLVM 并用 Git 拉 `ps3recomp`。
- **`-Root` 必须指向解压后的 zip 根目录**（即包含 `tools\` 和 `source\` 的那个文件夹，例如上面的 `app`）：构建出的 `engine\`、
  `TokyoJungle.exe` 和 `launcher.ini` 都放在 `-Root` 里。构建完成后双击 `-Root` 下的 `TokyoJungle.exe` 即可游玩。
- `-Iso` 传 `.iso` 路径；也可以用 `-Game` 传 `.iso`、已解包目录或 `PS3_GAME` 目录。
- **RPCS3 说明**：不传 `-Rpcs3` 时，脚本只检查 `C:\Emulator\PS3\rpcs3.exe`、`%ProgramFiles%\RPCS3\rpcs3.exe` 和 `.build\rpcs3\rpcs3.exe`，
  找不到就自动从 GitHub 官方仓库下载一份便携 RPCS3 到 `.build\rpcs3`（隔离运行，不会碰你装在别处的模拟器，但需能访问 GitHub）。
  若传 `-Rpcs3 "D:\path\to\rpcs3.exe"` 复用你现有的 RPCS3，RPCS3 解密时会在它自己的目录写 `log\` 和 `dev_hdd0\` 日志目录；
  不想动主模拟器目录的话，可先把 RPCS3 复制到 `app\.build\rpcs3` 再传 `-Rpcs3` 指过去，或者直接不传 `-Rpcs3`。

### 方式二：从 Git 源码直接用 ISO 一键构建（仅限克隆仓库的开发者）

> 仅适用于 `git clone` 出来的源码仓库（带 `.git`）。**不要**在 Release 解压包的 `source\tokyojungle` 里不带 `-Bundled`
> 运行这条命令——一键包的命令行用法请看上面的方式 1B（见[立即游玩](#立即游玩)一节）。

在仓库根目录直接执行（把 ISO 路径换成你的亚版镜像路径）：

```powershell
powershell -ExecutionPolicy Bypass -File scripts\tj_build_all.ps1 `
    -Root (Get-Location) -Iso "NPHA80203.iso" -Rpcs3 "D:\path\to\rpcs3.exe"
```

- `-Iso` 也可以省略：脚本会自动扫描根目录下的 `.iso` 文件。
- `-Rpcs3` 接受 `rpcs3.exe` 完整路径或所在目录；用于解密（亚版无需 `.rap`）。若你想完全隔离现有模拟器，也可指定副本。
- `-Ps3Recomp <目录>` 可指定 `ps3recomp` 源码目录（默认使用仓库旁边的 `../ps3recomp`）。
- `-Rebuild` 强制重新执行全部提升与编译步骤。
- 脚本使用 `scripts/extract_iso.py`（仅用 Python 标准库）把 ISO 中的 `PS3_GAME` 解包到 `gamedata\<ISO 文件名>`（自动跳过
  `PS3_UPDATE` 主机固件目录，不会碰根目录里可能夹带的第三方 PKG），识别区域并写入 `launcher.ini` 的 `game=` 路径。
- 已解包目录也可以用 `-Game <路径>` 传入：支持 `.iso` 文件本身、任意名字的解包根目录、`PS3_GAME` 目录本身，或包含 `PS3_GAME` 的父目录。
- 构建完成后，仓库根目录会生成 `TokyoJungle.exe` 和 `engine\`（游戏本体）。

然后：

1. **启动 `TokyoJungle.exe`**（不带参数）。
2. 如果进入设置界面：**Game ISO or folder** 可直接选 `.iso` 或解包后的游戏目录（里面有 `PARAM.SFO` 和 `USRDIR`；也可以选 `PS3_GAME` 或其外层父目录），
   启动器会自动显示识别出的版本（例如 `Asian disc release (BCAS20233).`）。
3. **License**：亚版显示 `License not required`（按钮显示 `License not required` 且不可点），直接跳到第 4 步。
   美/欧版会自动在游戏目录、上级目录、`TokyoJungle.exe` 同级目录或 RPCS3 的 `exdata` 目录中查找 `.rap`：
   `UP9000-NPUA80523_00-TOKYOJUNGLE00001.rap`（美）或 `EP9000-NPEA00275_00-00000020120613AR.rap`（欧）。
4. 点击 **Build the game** 并等待。首次构建约 **5–30 分钟**，窗口会显示当前步骤。完成后出现正常的
   [启动器窗口](#启动器)，选好分辨率点击 **Play** 即可。

**更新版本（独立 Release 包内置检测更新与一键自升级）：** 启动器窗口显示时，`TokyoJungle.exe` 会在后台异步检查
GitHub 仓库 `hiyochi/TokyoJungleAsia` 的最新正式版 Release（不阻塞游戏启动；在 `launcher.ini` 的 `[launcher]` 段设
`check_updates=0` 可关闭自动检查）。检查最新版本时**默认优先请求网页版 `https://github.com/hiyochi/TokyoJungleAsia/releases/latest` 的 HTTP 302 `Location` 跳转解析版本 tag**（该网页跳转不走 GitHub REST API，**不消耗每 IP 60 次/小时的未认证 API 额度**，能有效避免共享代理/VPN 节点出口 IP 额度耗尽导致的 `HTTP 403`），并按 tag 拼出官方 `github.com/.../releases/download/<tag>/` 的 zip 与 `SHA256SUMS.txt` 地址。若网页跳转方式失败（用户取消除外），回退到原 REST API JSON 检查，并自动读取环境变量 **`GH_TOKEN` 或 `GITHUB_TOKEN`**（优先 `GH_TOKEN`）作为 `Authorization: Bearer` 兜底认证（token 限流额度 5000 次/小时）。**安全限制**：token 头只会在 `HTTPS` 且主机严格等于 `api.github.com` 的请求上发送，重定向到 `github.com` 网页/下载或 CDN（`objects.githubusercontent.com` 等）以及本地回环测试地址一律不带 token，也绝不写入日志或错误信息；同时修复了 WinHTTP `WINHTTP_DISABLE_REDIRECTS` 原来设在会话句柄上被忽略、由 WinHTTP 自动跳转的问题（现设在请求句柄上由手动循环接管跳转）。若回退 API 仍返回非 200，`logs/launcher-update.log` 会记录 `x-ratelimit-remaining` 值及 GitHub 返回的错误 `message`（例如 `HTTP 403 (x-ratelimit-remaining=0): API rate limit exceeded...`），方便一眼区分限流与封禁。发现更高的正式版本号后，底部 **检查更新** 按钮会变成绿色的 **立即升级**，上方状态行显示新版本号。
点击确认后，启动器会下载官方发行 zip、按官方 `SHA256SUMS.txt` 做 SHA-256 校验、解压到 `.build\` 暂存目录，再只替换发行包管理的条目
（`source`、`tools`、`TokyoJungle.exe`、`recomplauncher.json`、`LICENSE`、`THIRD-PARTY.txt`、`version.txt`，任一步失败自动回滚已替换文件），
完成后自动重启新版启动器。升级过程有进度窗口，下载、校验和解压阶段可随时取消。存档（`engine\savedata`）、`launcher.ini`、
`controls.ini`、着色器缓存、`gamedata\`（已解包 ISO）、玩家的 `.iso` / `.rap` 文件和 `.build` 缓存都不会被动。重启后新启动器会发现
`engine` 的引擎输入内容指纹是否与当前发行版一致：纯启动器/文档更新会直接跳过重建，引擎代码或补丁变了才进入构建页重编译，存档和设置保留。开启了“下次直接启动”的玩家可运行
`TokyoJungle.exe --check-update` 强制打开窗口并立即检查更新，也可在窗口中随时点击 **检查更新** 手动检查。升级日志写入 `logs\launcher-update.log`。
自升级只针对手动解压的独立 Release 包：带 `.git` 的 Git 源码目录与 `--prepare` 无窗口模式都不会覆盖升级（`--prepare` 在解析完参数后直接执行构建，连自升级初始化都不运行）。
**通过 RecompLauncher 下载（或被收录进其游戏库）的安装，升级始终交给 RecompLauncher 管理**：既能从 `RECOMPLAUNCHER` 等环境变量识别，也会持久读取 RecompLauncher 的
`library.json`（普通安装 `%APPDATA%\com.recomplauncher.app\library.json`；便携版 `<目录>\data\library.json`，含正在运行的便携版进程；并辅以默认 `<盘符>:\Recomp Library` 目录与
`.recomplauncher-game-update` 交换目录兜底）。因此即使用户绕过 RecompLauncher 直接在资源管理器里双击 `TokyoJungle.exe`，也不会发出任何检查更新网络请求、不会覆盖它的受管文件，
界面不显示升级按钮，只保留一行只读小字提示去 RecompLauncher 升级（RecompLauncher 自带自动更新开关、原子替换、保留存档与设置，并在 tag 更新后自动重跑 `prepare` 重建；本启动器的 `already_built`
也额外核对 `engine\version.txt` 里的引擎输入内容指纹，只有引擎相关输入变了才重编译）。老版本启动器（尚不包含此功能）需要先手动解压新版覆盖一次；之后的新版本即可在界面内一键自升级。Git 源码目录仍用 `git pull` 更新。
纯命令行玩家也可运行 `.\TokyoJungle.exe -play` 按上次设置直接启动游戏。

**通过 [RecompLauncher](https://recomplauncher.com)：** 本 Fork 的 `recomplauncher.json` 声明仓库为 `hiyochi/TokyoJungleAsia`，已通过官方 `recomplauncher.json` JSON Schema 校验，并按官方 SDK 提供完整支持（`start.opens = "game"` 直进游戏）：

- **游戏拷贝输入与正版验证**：`game` 输入支持直接选 **`.iso` 光盘镜像**或已解包游戏目录 / `PS3_GAME`（RecompLauncher 侧检查 ISO 根目录 `PS3_DISC.SFB`、文件夹 `USRDIR/EBOOT.BIN` 与 Title ID），`.rap` 为可选项且亚版完全不需要。`game` 还带有 `dumps` 已知正版校验项（取自 Redump <http://redump.org/disc/87385/>：亚洲版光盘 `BCAS20233` / `BCKS 10217`、v01.00、绿色 `[!]` 多次原版 dump 认证，大小 `2,342,518,784` 字节、CRC32 `f6765a66`）：选择匹配的 `.iso` 时设置阶段会完整读一遍核对并显示 **verified 徽章**（不匹配的拷贝仍可正常安装游玩，只是不显示该徽章）。`--game={input:game}` 与 `--rap={input:rap}` 都是单参数形式，选错的目录/`.rap` 会输出 `wrong-input <id> <原因>` 让设置页回到对应行重选。
- **直进游戏（Full Support）**：`start` 带 `-play` 和 `"opens": "game"`，从 RecompLauncher 按 Play 总是跳过启动器自己的窗口直接进游戏（即使 *Settings Window* 设为 *Show* 也不会多弹一次窗口）；想单独开启动器窗口，直接从开始菜单/资源管理器双击 `TokyoJungle.exe` 即可。
- **免原盘启动与重建（`keeps_copy`）**：`.iso` 自动解包到安装目录的 `gamedata\` 并写入 `launcher.ini`，构建后删掉原始 `.iso` 也能正常按 Play；游戏版本更新后 `prepare` 重新构建时，不带 `-Game` 的脚本也会自动从 `launcher.ini` 的 `[paths] game=` 或 `gamedata\` 子目录找到保留的已解包目录（已构建且版本一致时输出 `progress 1 Already built` 立即返回）。
- **RecompLauncher 页面可直接改的设置**：内部分辨率、窗口/全屏、目标输出分辨率（含 1080p/1440p/4K 及 21:9 的 2560×1080、3440×1440）、平滑与超分（Off 双三次 / FXAA / SMAA / **FSR 1**，对应官方「Upscalers and DLSS」要求）、FSR 1 **锐度滑块**（选 FSR 1 时可用）、帧率显示、跳过片头、音量、游戏文本语言、**启动器与 F1/F2 菜单语言**（`launcher/ui_lang`）、按键提示、振动、键盘按键绑定（直接读写 `engine/controls.ini` 的 `[keyboard]` 段，与 F2 菜单同步），以及 Advanced（高级）分组下的超宽画幅策略（黑边/拉伸）与 Hor+ 实验视野开关。游戏内 F1 改的选项也会回读到 RecompLauncher 设置页。
- **退出码与日志**：`exit_codes` 对常见的退出码 1（未构建好、CPU 不支持 SSSE3 等启动失败）给出可读提示；`folders.logs` 指向 `logs\`，崩溃报告可自动附带最新日志；`mods: false` 避免商店侧挂上不适用的 Mod 标签页。
- **商店收录状态**：本 Fork 已正式上架 RecompLauncher 商店，条目为 [Tokyo Jungle Recomp (Asia)](https://recomplauncher.com/game/tokyojungleasia)（目录 ID `tokyojungleasia`，`pc-catalog-web.json` 中 `repo` 为 `hiyochi/TokyoJungleAsia`）。直接在商店页安装即可使用 Easy Setup、按 Play 直进游戏、商店页设置、云存档/备份与版本更新；升级与重建全部由 RecompLauncher 管理。商店里的 `tokyojungle`（`SilvioDiaz`）与 `tokyojunglerecomp`（`sumeriangod`）仍是上游的独立条目，装亚版请认准 `tokyojungleasia`。

**如果出错：** 点击 **Build log**（构建问题）或 **Logs**（运行问题）查看日志，参考[故障排查](#故障排查)。
仍未解决可到[本 Fork 的 Issues](https://github.com/hiyochi/TokyoJungleAsia/issues) 反馈并附上日志：构建问题附 `build.log`，
运行问题附 **Logs** 打开的日志文件。

<details>
<summary><b>构建过程具体做了什么</b></summary>

1. 检查/获取构建工具（zig C/C++ 编译器、Python、CMake、Ninja、FFmpeg 用于解码影片）。
2. 固定使用 `ps3recomp` 提交 `d7fff845aca42b5083791801a01d150f5f0ec18c`，按顺序打上 `patches/ps3recomp/` 中的 24 个补丁。
3. 用 **你的** RPCS3 解密 `EBOOT.BIN`（以及美/欧版的 `tj.edat`）。解密后的 `EBOOT.ELF` 必须与已验证哈希逐字节一致
   （见[哈希清单](docs/GAME_INPUT_HASHES.md)）。从 RecompLauncher 构建时解密后的 `tj.edat` 放在 `engine\`，不改动原游戏目录。
4. 把 PPU 代码和 18 个 SPU 程序重编译为 C/C++（含后处理 Hook、SPU 循环融合），再用 clang/zig 编译链接为原生程序。
5. 在目标目录留下 `TokyoJungle.exe`（启动器）和 `engine\`（游戏）。

`.build` 里存放解密缓存、持久化的 `generated`（源码目录里的 `generated` 是指向 `.build\generated` 的目录联接）和 `.build\engine-build` Ninja 编译缓存，**建议保留以享受增量构建**；删除它不会让游戏无法启动（`engine\` 已独立生成），只是下次构建时需要全量重新生成并编译。亚版没有 `tj.edat`，原解包目录完全不会被修改。

</details>

## 启动器

构建好游戏后，`TokyoJungle.exe` 会在启动游戏前打开一个窗口，上方显示你游戏自带的 `PIC1.PNG` 封面：

| 选项 | 说明 |
|---|---|
| **内部渲染分辨率** | 1280×720（×1，最轻量）· 2560×1440（×2，2K）· 3840×2160（×3，4K；仅在未开启重采样输出且屏幕达 4K 时列出）。这是游戏内部实际绘制的尺寸。 |
| **目标输出分辨率（重采样）** | `<` `>` 选择器切换（支持鼠标左右半区点击和键盘左右方向键）：`跟随内部渲染（不重采样）`（默认，旧行为）· `显示器原生分辨率（1:1）` · `1280 × 720 (720p)` · `1600 × 900 (900p)` · `1920 × 1080 (1080p)` · `2560 × 1080 (21:9)` · `2560 × 1440 (1440p / 2K)` · `3440 × 1440 (21:9)` · `3840 × 2160 (4K)`。超宽目标默认保持原画面比例（两侧纯黑边，不拉宽人物），在 `launcher.ini` 的 `[video]` 加 `output_aspect=stretch` 可改为拉伸铺满。窗口和全屏模式都可用（窗口模式下窗口客户区会自适应屏幕工作区，交换链仍保持精确的目标输出尺寸）。保存在 `launcher.ini` 的 `[video] output_res`。 |
| **Display（显示模式）** | 窗口 · 全屏 |
| **Language（语言）** | 取决于拷贝自带语言：美版（英/法/西/葡）；欧版 13 种语言；**亚版为繁體中文（`lang/CH`）和 한국어（`lang/KO`）**。默认匹配你的 Windows 显示语言（亚版中文 Windows 自动选繁体中文）。 |
| **Show the FPS counter（显示帧率）** | 左上角显示 FPS；游戏内按 **F1** 选项菜单也可切换，两处设置互通。 |
| **Skip the intro（跳过开场）** | 直接进入标题画面，跳过 logo 和片头动画；游戏内 **F1** 菜单也有此项。 |
| **Start the game directly next time（下次直接启动游戏）** | 跳过启动器窗口。启动时按住 **Shift** 可再次显示该窗口。 |
| **FSR 1 输出到屏幕原生分辨率（一键快捷预设）** | 勾选时把目标输出设为 `显示器原生分辨率`、窗口模式切为全屏、Smoothing 预设为 `FSR 1`——全部只改内存中的当前设置，**只有点 Play / 确定保存时才写入 `launcher.ini`**，按 Esc / 退出（Quit）退出不会留下任何改动。取消勾选只把目标输出恢复为 `跟随内部渲染`，**不会把你的 Smoothing 滤镜硬改回 SMAA**，也不会阻止你之后再选手动窗口模式。勾选状态在打开窗口时按真实的 `output_res` 与 `smoothing` 推导（例如游戏内 F1 已把滤波改成 SMAA 时不会误显示为勾选）。如果你想独立指定任意输出尺寸，直接用上面的 **目标输出分辨率（重采样）** 选择器并配合 F1 滤波即可。 |
| **Saves** · **Logs** | **Saves（存档）** 打开存档目录（独立版为 `engine\savedata`，RecompLauncher 数据模式下为 `{data}/savedata` 即 `recompdata\savedata`）；**Logs（日志）** 在启动器内置日志界面直接查看日志（默认 `logs\stdout.log`，可切换 `build.log` / `stderr.log` / `dlc.log` 标签，也可点“打开目录”用资源管理器打开日志目录）。 |
| **DLC** | 导入你自己的 DLC `.pkg` 内容包（可多选），不修改游戏目录、不重新编译游戏。详见下方 [DLC](#dlc)。 |
| **Updates（检查更新 / 立即升级）** | 检查 GitHub 是否有更新的正式版；有新版本时变为绿色 **立即升级**，经 SHA-256 校验后一键自升级独立 Release 包（见上文“更新版本”）。 |

窗口内按 Enter 开始游戏，Esc 退出，Tab 切换按钮焦点。

**启动器界面语言（中文 / 英文）**：简体中文版 Windows 上默认显示简体中文界面（如 `开始游戏`、`构建游戏`、`游戏 ISO 或目录`），其他语言 Windows 上默认显示英文界面（`Play`、`Build the game`、`Game ISO or folder`）。这与游戏内的 **Language**（文本显示语言）相互独立。想手动切换启动器界面语言，在 `launcher.ini` 的 `[launcher]` 段加 `ui_lang=zh`（中文）或 `ui_lang=en`（英文），默认是 `ui_lang=auto`（跟随系统）；也可临时设置环境变量 `TJ_UI_LANG=zh` 或 `TJ_UI_LANG=en`（优先级高于 `launcher.ini`）。修改后重开启动器生效。RecompLauncher 自身的安装界面文字仍由 `recomplauncher.json` 决定（英文），不受此项影响。

命令行参数（方便做 Steam 快捷方式）：`-play` 按已保存设置直接启动，`-2k` 强制 2560×1440，`-4k` 强制 3840×2160 全屏（需 4K 显示器），`-fullscreen` 强制全屏，`--check-update` 强制打开启动器窗口并立即检查版本更新。

### DLC

设置窗口底部（Saves / Logs 同一行）的 **DLC** 按钮可一次选择多个 `.pkg` 包。每个 `.pkg` 旁边都必须有它**对应的 `.rap` 授权文件**，文件名由包内 content ID 决定（美版 DLC 为 `UP9000-...`，欧版为 `EP9000-...`，亚版为 `HP9000-NPHA80203_...`）。如果玩过 RPCS3，授权文件在 RPCS3 的 `dev_hdd0\home\00000001\exdata` 目录里。

启动器用 RPCS3 解出包内的 `dlcNNNN.edat`，写入 `engine\dlc`（RecompLauncher 的 `recompdata` 数据模式下为 `<RECOMPLAUNCHER_DATA>\engine\dlc`）；运行时（`tj-edat-file.patch` 的 `TJ_DLC_DIR`）优先从这里读取，没有导入的文件仍回退读取原游戏目录。原游戏目录不会被修改，追加 DLC 也不会触发重编译；想去掉某个 DLC，删掉该目录下对应文件即可。上游实测过把北美 Homo Erectus DLC 放进欧版游戏，导入器对全部 21 个 DLC 文件名和解密后文件头做校验。

- **从旧版首次升级后**：`TJ_DLC_DIR` 位于打过补丁的 ps3recomp 运行时里，请先运行一次 `TokyoJungle.exe --rebuild` 重编译游戏引擎（之后再加 DLC 就不用重编译了）。
- **通过 RecompLauncher 启动时**：点 Play 仍然直接进游戏（`-play`）。游戏已构建好的前提下，**从 RecompLauncher 启动游戏时按住 Shift**，即可打开本启动器的设置窗口并点击 **DLC** 按钮。
- **日志与 RPCS3 下载**：导入过程写入 `dlc.log`（数据模式下在 `logs\dlc.log`，独立模式在 `TokyoJungle.exe` 旁），可在 **Logs -> dlc.log** 标签实时查看。DLC 导入会跳过主游戏目录/授权检查与 Git 更新；在 RecompLauncher 环境下只使用 `.build\rpcs3` 里的便携 RPCS3，除非你已明确授权下载 RPCS3。

### 分辨率、重采样通道与抗锯齿

游戏内部场景以 PS3 的 1280×720 按整数倍绘制：×1（1280×720）、×2（2560×1440）或 ×3（3840×2160）。内部渲染本身没有非整数倍，但**渲染后重采样通道**（`tj-fsr1.patch` + `tj-output-resample.patch`）把交换链 backbuffer 的尺寸（目标输出分辨率）与内部渲染尺寸解耦，管线为：

`内部场景（整数倍 1280×720） → 离屏显示面 → 重采样通道（FSR 1 / SMAA / FXAA / Catmull-Rom 双三次） → 目标输出 backbuffer（任意常见分辨率） → 屏幕`

- **支持的目标输出分辨率**：启动器提供 跟随内部（不重采样）、显示器原生 1:1、720p（1280×720）、900p（1600×900）、1080p（1920×1080）、21:9（2560×1080）、1440p/2K（2560×1440）、21:9（3440×1440）、4K（3840×2160）预设。手写配置或环境变量还支持**任意分辨率**（包括 16:10 的 1920×1200 等）：
  - `launcher.ini`：`[video] output_res = 1920x1080`（或 `monitor` / `internal`），也可写 `output_width` / `output_height` 整数或 `output_monitor=1`；
  - 环境变量（优先级高于 ini）：`TJ_OUTPUT_RES=1920x1080`（`monitor`/`native` 表示显示器原生，`internal`/`off` 显式关闭），或 `TJ_OUTPUT_WIDTH=1920` + `TJ_OUTPUT_HEIGHT=1080`，或 `TJ_OUTPUT_MONITOR=1`。
  - 所有重采样输出模式都需要 `TJ_DISABLE_MLAA=1`（启动器默认已设置）并禁用捕获类诊断环境变量。
- **滤波方式怎么选**：由游戏内 **F1 → 抗锯齿与超分（Smoothing）** 决定，四种模式都会输出到目标 backbuffer（全幅或超宽内部画幅）：`FSR 1`（EASU 空间超分 + RCAS 锐化，放大首选）、`SMAA`（在内部尺寸做抗锯齿后采样到输出尺寸）、`FXAA`、`Off`（**Catmull-Rom 双三次重采样**，4 次双线性采样近似，适合纯缩放超采样或不想加锐化时使用）。
- **超宽屏输出**。在启动器中选择显示器原生分辨率或超宽预设，例如 `3440x1440`。下列模式都可以配合 F1 平滑设置使用。
  - **默认 `fit`（保持比例加黑边，零伪影）**：不设额外选项（或写 `output_aspect=fit`）。16:9 画面等比居中到 `2560×1440`（3440 宽时每侧精确 440 像素纯黑边），人物和建筑不拉伸，无接缝。游戏画面历史读取仍用未后处理的内部显示面。
  - **`output_aspect=stretch`（拉伸铺满，扩视野不变）**：写 `output_aspect=stretch`（或环境变量 `TJ_OUTPUT_ASPECT=stretch`）。画面横向拉满全屏，但 3D 物体和 2D 文字都会被拉宽（不推荐）。
  - **Hor+ 视野扩展（实验性）**。勾选目标输出分辨率右侧的开关，点击「开始游戏」保存。也可以在 `launcher.ini` 的 `[video]` 下设置 `horplus=1`。非空环境变量 `TJ_HORPLUS` 优先。默认关闭，输出画幅宽于 16:9 时才生效，无需另设 `output_aspect`。
    - 水平视野扩大，垂直构图和 3D 物体比例保持不变。内部渲染分辨率固定时，水平方向的采样密度会降低。
    - 已修复教程开场镜头平移时小狗在原 16:9 边界提前消失的问题。部分 HUD 仍居中显示，预渲染动画可能拉伸。遇到这些问题可关闭 Hor+ 并使用 `fit`。
- **组合举例**：内部 `1280×720` + 目标 `1920×1080` + `FSR 1`（1.5 倍超分 Quality 比例）；内部 `2560×1440` + 目标 `1920×1080` + `FSR 1` 或 `Off` 双三次（2K 超采样缩到 1080p）；内部 `3840×2160`（×3）+ 目标 `1920×1080`（开启重采样后 4K 内部不再受显示器必须 4K 的限制）。

| 你的显示器 | 推荐选择 | 原因 |
|---|---|---|
| 1080p（开 FSR 1） | 分辨率 2560×1440 + 开启 **AMD FSR 1** | 内部 1440p 超采样，再经 FSR 1 缩到 1080p 原生输出（比 DXGI 默认拉伸更干净，无鬼影）。 |
| 1080p / 4K 屏（开 FSR 1，轻载） | 分辨率 1280×720 + 开启 **AMD FSR 1** | 内部只画 720p，用 FSR 1（720p→1080p 正好 1.5 倍线性，即 FSR 官方 Quality 比例）超到屏幕原生分辨率。 |
| 1080p（不开 FSR 1） | 2560×1440 | 以 1440p 渲染后交给系统/交换链缩小到屏幕（超采样）。 |
| 4K | 3840×2160 | 全屏 4K，像素点对点。 |
| 显卡较弱（如笔记本核显） | 1280×720 + FSR 1 | 内部渲染负载最轻，画面锐度仍比纯拉伸好。 |

**旧路径的 4K 限制与重采样例外：** 当目标输出为 `跟随内部渲染`（不重采样）时，4K（×3）仅限物理像素达到 3840×2160 的显示器，因为它走的是旧的整数倍交换链路径。只要设定了重采样目标输出（选择 `显示器原生`、任意 `WxH` 预设，或设 `TJ_OUTPUT_RES` / `output_res` 等），交换链本身就是目标输出尺寸，内部 ×3 不再受显示器物理尺寸限制（例如 `launcher.ini` 里 `scale=3` 内部 4K 超采样输出到 1080p）。

**平滑与锐度**（游戏内 **F1**）：Smoothing 有 `Off`、`FXAA`、**`SMAA`**（默认）和 **`FSR 1`** 四种；选 `FSR 1` 时还可调下一项 **Sharpening**（`0%`/`25%`/`50%`/`75%`/`100%`，默认 `50%`，对应 RCAS 锐度 2.0～0.0 stops，保存到 `launcher.ini` 的 `[game] sharpness`）。另外新增 **额外锐化（Extra sharp）**（在 SMAA / FXAA / Off 下叠加独立 RCAS 锐化，`[game] post_sharp`）与 **色彩调校（Color grade）**（`关闭` / `鲜艳` / `通透` / `自定义`，`[game] color_grade`）。FSR 1 若初始化失败会自动回退 FXAA。`SMAA`、`FXAA` 替代了 PS3 原生的 MLAA（移植版跳过了 MLAA，因为它是单帧最耗时的环节）。

**垂直同步节拍来源（`vblank_source`）**：当内部渲染分辨率高于 720p（`[video] scale=2` 或 `3`）时，模拟 60 Hz VBlank 的计时来源由 `launcher.ini` 的 `[video] vblank_source` 控制（也可在 RecompLauncher 的 **Advanced → VBlank Sync Source** 设置，启动游戏时生效；`scale=1` 引擎本就默认使用 QPC 节拍，不受此项影响）：

- **`auto`（默认）**：在 **60 Hz 以及非 60 整数倍刷新率**（如 59、75、144 Hz）显示器上使用 **QPC 有理数 60 Hz 计时**；仅在 **120 / 180 / 240 Hz 等 60 整数倍高刷屏**上使用显示器节拍锁定（`TJ_VBLANK_SOURCE=display` + `TJ_PRESENT_PHASE=1`，按 `divisor` 对齐 Present）。
- **`qpc`**：始终使用 QPC 60 Hz 计时。
- **`display`**：始终使用 `IDXGIOutput::WaitForVBlank` 显示器垂直同步驱动 VBlank（v0.5.1 及以前在 `scale > 1` 时的行为）。

默认从 `display` 改为 `auto`（60 Hz 走 QPC）来自实机 A/B 测试：在 RTX 3060 Ti / i5-12600KF / 1080p 60 Hz 显示器、内部 2560×1440 + 目标 1080p + FSR 1 无边框组合下，`display` 模式的无边框 `Present(1,0)` 经 DWM 合成，与 `WaitForVBlank` 节拍不同相，实测 `present→complete` 中位耗时约 11.8 ms（QPC 约 2.8 ms），帧间隔在 13–20 ms 间交替，并偶发触发 50 ms 看门狗回退（`fallback_no_tick_50ms`），游玩时 FPS 在 51–60 间波动；切到 QPC 后游玩段基本稳定 60 FPS（P95 帧间隔由 19.7 ms 降至 17.5 ms）。测试方法与数据见 [docs/TESTING.md](docs/TESTING.md)。

**不要手动关闭纹理写监视（`TJ_TEXTURE_WRITE_WATCH`）**：启动器默认开启它（值为 `1`）用于复用未修改过的干净纹理快照；若设为 `0` 关闭，渲染器无法凭写标记证明贴图未变，会退化为对贴图逐字节比对与拷贝，实测 3D 场景直接跌到 20–23 FPS。

**可选高画质增强参数（默认关闭，零额外开销）：** 在 `launcher.ini` 或环境变量中按需开启：强制 16× 各向异性过滤（`[video] aniso=16` / `TJ_ANISO`）、Mipmap LOD Bias（`[video] lod_bias=auto` / `TJ_LOD_BIAS`）、SMAA Ultra 预设（`[game] smaa_ultra=1` / `TJ_SMAA_ULTRA`）、阴影贴图放大（`[video] shadow_scale=2` / `TJ_SHADOW_SCALE`）、离屏 RT 安全放大（`[video] offrt_scale=2` / `TJ_OFFRT_SCALE`）、10-bit 交换链（`[video] backbuffer_10bit=1` / `TJ_BACKBUFFER_10BIT`）及 DDS 纹理导出/替换（`tex_dump` / `tex_replace` / `tex_dir`）。完整说明见 [docs/TECHNICAL.md](docs/TECHNICAL.md) 与 [patches/ps3recomp/README.md](patches/ps3recomp/README.md)。

**为什么有 FSR 1，但没有 DLSS / FSR 2 / FSR 3：**
- **DLSS 与 FSR 2 / FSR 3 都是时域算法**，依赖逐像素运动矢量（Motion Vectors）、相机投影矩阵抖动（jitter）和深度/曝光等输入。PS3 游戏的 RSX 指令流与渲染后端并不产出这些数据，直接接到呈现层后处理会产生严重鬼影和拖影，尤其在快速转向镜头和大片 alpha 测试的草丛/毛发上。
- **DLSS 还依赖 NVIDIA NGX SDK 与专有的 `nvngx_dlss.dll`**，受 NVIDIA 单独许可约束，不能作为 MIT 代码随意内置分发；FSR 2/3 也需要引入完整的 FidelityFX SDK / 计算管线与运动矢量基础设施。
- 因此本移植选择了官方开源（MIT）的 **AMD FSR 1**：纯单帧**空间**超分（EASU）+ 自适应锐化（RCAS），**不需要运动矢量、不需要外部 DLL、A 卡 / N 卡 / 核显通用**，对草丛这类 alpha 测试材质没有时域拖影。若你是 RTX 显卡且还想尝试其他驱动层放大，也可自行在 NVIDIA App 中开启 NIS / DSR（与本功能相互独立）。

![Grass at the PS3's 720p (left) and in 2K mode (right)](assets/grass-720p-vs-2k.png)

*左：PS3 原生 720p。右：2K 模式。*

## 操控与按键

键盘、鼠标侧键、Xbox 风格手柄和 PlayStation 手柄（DualSense 与 DualShock 4，USB 或蓝牙连接）都能使用。游戏内按 **F2**
（或手柄 **Back + Start**）可改键；修改保存在 `engine\controls.ini`（RecompLauncher 数据模式下为 `{data}/controls.ini`）并立即生效。

**F1** 打开游戏内选项菜单：帧率计数器、抗锯齿与超分（Off/FXAA/SMAA/FSR 1）、锐度（FSR 1 锐度）、按键提示图标、手柄振动、主音量、跳过片头动画和退出到桌面；**F2** 打开按键设置页（共 24 项动作的中英文动作名与改键）。修改立即生效（F1 选项记入 `launcher.ini`，F2 按键记入上述 `controls.ini`）。

**F3** 打开独立的**作弊菜单（Cheat）**页（与 F1/F2 共用覆盖层，中英双语，F3 打开/切换/再按关闭，手柄可用 LB/RB 翻页、十字键选择、A/左右键修改；F3 不会被绑定为游戏按键）。菜单打开期间同样屏蔽游戏输入，但游戏本身不暂停（请先用 Start 暂停）。选项：
- **无限生命**：生命低于上限时自动补回最大生命（不会降低临时增益后的更高生命）。
- **永不饥饿**：自动将饱食度（胃容量 `+0x188`）补满至上限（`+0x18C`）；**不启用 `NeverSubFood` 开关**（该调试开关会跳过猎物扣量导致猎物吃不完），猎物与食物仍正常消耗、正常加卡路里。
- **无限体力**：开启游戏内置 `NeverStaminaOut` 开关，体力不耗尽。
- **移动速度**（`1x` 到 `2x`，`0.1x` 步进共 11 档）：通过 `post_lift.py` 注入在角色移动更新函数（`func_0006A4EC`）速度合成点（`loc_0006A660`）的帧内钩子，只缩放玩家结构体位移公式里的速度标量，走原有碰撞检测（不穿墙），不影响 NPC、全局时钟或音频。
- **强力攻击**：开启游戏内置 `StrongMode` 开关（攻击基础伤害提升至约 10 万）。
- **零毒性**：将毒性值（Toxicity）保持在 `0`。
- **立即补满生命与饱食**（动作项，连按两次确认执行）：即使不开启上面的开关，也可立即把当前生命与饱食回满一次。

所有作弊**仅在本次运行内有效、默认全部关闭**，不写 `launcher.ini` 也不写存档配置，退出游戏自动失效；开启期间请谨慎存档（作弊可能导致生存年份类奖杯更容易获得）。**Recomp Achievements 公平规则**：当成就桥激活（`RL_SESSION` 或 `RL_ACH_TEST`）时，任何实际改变作弊值的操作（开关切换或移速倍率修改）以及成功执行一次 **立即补满生命与饱食** 都会通过 `rl_ach_casual("cheats")` 把**当前会话标记为 Casual**（由 15 ms 作弊工作线程发送，每进程去重只发一次；重复设相同值、菜单里空指针补满失败或非法参数不会触发）。Casual 后解锁和弹窗照常保留，但不计 Ranked 积分/排行榜；Casual 在本次会话内不可撤销，想要干净的 Ranked 记录请重启游戏。后端位于 `src/tj_cheats.cpp`（生命/饱食/毒性通过每 15 ms 的 `vm_read/write` 维护，移速倍率由帧内 `tj_move_speed_mult` 钩子按玩家指针判定返回；跨美/欧/亚区通过固定 TOC 槽解析全局变量并做范围校验），界面补丁为 `tj-cheat-menu.patch`，测试见 `tests/test_cheat_menu.py`。

**游戏内菜单支持中文 / 英文双语**：默认跟随启动器的 `[launcher] ui_lang`（`zh`/`en`/`auto`）和 Windows 系统语言（简体中文 Windows 自动显示简体中文，其他系统默认英文）；也可在 `launcher.ini` 里设 `ui_lang=zh` 或 `ui_lang=en`，或设置环境变量 `TJ_OVERLAY_LANG=zh` / `TJ_OVERLAY_LANG=en` 单独指定游戏内菜单语言（优先级 `TJ_OVERLAY_LANG` > `TJ_UI_LANG` > `ui_lang` > 系统语言）。中文模式使用微软雅黑 + UTF-16 绘制，英文模式保持原有 `Segoe UI` 外观不变。

### Recomp Achievements（实验性）

本移植接入了 [Recomp Achievements](https://github.com/elripalda/RecompAchievements)（RecompLauncher 官方成就系统，官方库固定提交 `493eca89`，收录于 `third_party/recomp-achievements/`）：

- **方式：PS3 原生奖杯（`source: "native"`, `console: "ps3"`）**：游戏本身会调用索尼 `sceNpTrophyUnlockTrophy`。我们在 `src/tj_achievements.cpp` 用 `ps3_hle_register_ctx` 包装 NID `0x8CEEDD21`（解锁）和 `0x1197B52C`（上下文注册）并**原样透传给 `ps3recomp` 原函数**，不改 `ps3recomp` 补丁数。亚洲版奖杯包（`TROPHY.TRP`）含 **13 个非白金奖杯**（1 金、3 银、9 铜；注意 **id 0 是金杯 King of the Jungle，没有白金奖杯**，不会误把 id 0 过滤掉）。
- **名称与多语言**：`src/tj_trp.h` 在运行时解析玩家自己游戏目录里的 `TROPDIR/*/TROPHY.TRP`（纯 UTF-8 SFM XML 段），按游戏语言（`TJ_SYSTEM_LANGUAGE` 或 `launcher.ini` 的 `game/language`）取繁中（`TROP_10`）、韩文（`TROP_09`）、日文（`TROP_00`）或英文（`TROP.SFM`）标题与描述，通过 `rl_ach_native_define` 发给 RecompLauncher。因此即使官方线上列表尚未发布，RecompLauncher 也能立即显示成就名并弹出解锁提示。
- **旧存档与 Ranked/Casual 公平规则**：每个进程在奖杯上下文注册后读取 ps3recomp 保存的奖杯 JSON，用 `rl_ach_native_earlier` 把**已经解锁过**的奖杯一次性上报（RecompLauncher 一律记为 Casual，绝不冒充本次实时解锁）；此后游戏新解锁才用 `rl_ach_native` 实时上报。奖杯存储目录由启动器设为 `<存档目录>\trophies`（RecompLauncher 数据模式下为 `{data}/savedata/trophies`，独立版为 `engine\savedata\trophies`），位于 `recomplauncher.json` 的 `saves`（`{data}/savedata`）内，随云存档/备份一起同步。
- **不在 RecompLauncher 下启动时零影响**：只有当环境变量 `RL_SESSION`（由 RecompLauncher 自动传给子进程）或 `RL_ACH_TEST`（官方本地测试模式）非空时才初始化库和工作线程；普通双击 `TokyoJungle.exe` 或直接跑 `tokyojungle.exe` 时**不建线程、不连管道、不写任何成就文件**。
- **线上托管列表（`tools/achievements/ps3-hosted-list.json`）**：`tools/achievements/ps3-native-list.json`（由 `scripts/gen_achievement_list.py` 生成）是奖杯原始 ID `0–12` 的原生表；由 `ps3-native-list.json` 派生的 `ps3-hosted-list.json`（映射规则由 `test_02b_hosted_upload_list_mapping` 逐字段校验）才是**直接上传到托管列表的版本**。原因是平台约定列表项 `id` 必须为正整数并把 `id 0` 当白金省略，而亚版**没有白金杯、`id 0` 是金杯 King of the Jungle**。这个托管版本保持线上已有的列表 `id` `1–9、11、12` 不变（保住已有玩家解锁记录），恢复原位 `id: 10`（`World Debut`）的 `bonus: true` 与 `id: 1` 的 `type: "win"`，并新增 `"id": 13, "native": 0` 代表金杯（启动器 `ach.rs` 按 `"native"` 字段映射回 PS3 奖杯 ID）。**发布方法**：新版 Hub v2 默认界面没有这个编辑器，请打开**经典版 Hub 的 PC 标签页** <https://recomplauncher.com/hub?classic=1&tab=pc>（GitHub 登录 `hiyochi`）→ 在 **Tokyo Jungle Recomp (Asia)** 卡片里找到 **`Edit its page`** 和 **`AI use: ...`** 下方的 **`Achievements`** 折叠面板（点开让它先加载当前 JSON）→ 在原始 **List (JSON)** 文本框全选粘贴 `ps3-hosted-list.json` 全文，勾选 **Live** 后点 **Check and save**。注意**不要用 List Builder 的文件 Import 按钮**（前端导入器会丢弃 `native` 字段）。保存后看下方错误/警告列表，并核对公开接口 `https://recomplauncher.com/api/ach.php?a=game&game=tokyojungleasia` 满足 `achievements` 数组 13 项、`count: 12` 与 `points: 95`（这两项不含 bonus）、`can_beat: true`、1 项 `bonus`、1 项 `win`。公开摘要接口不输出每项的 `"native"` 字段属正常，启动器走的是包含完整 `list` JSON 的 `a=list` 接口；若服务端校验拒绝 PS3 列表带 `"native"`，把返回的错误文本发到 Recomp Achievements 官方 Discord 请团队处理。
- **本地测试**：无 RecompLauncher 时设 `RL_ACH_TEST=<列表json路径>`（和可选 `RL_ACH_TEST_LOG=<日志路径>`）即进入官方 Test Mode，解锁事件写入日志；`tests/test_recomp_achievements.py` 覆盖 TRP 解析、链接真实官方库的命名管道协议测试和列表 JSON 校验。**尚未在真实 RecompLauncher 客户端会话/线上服务器中实测**（本 Fork 虽已上架商店，但尚未从商店安装并完成真实客户端会话与分数提交验证）。
- **Rich Presence 与排行榜**：连接 RecompLauncher 后显示 `Playing Tokyo Jungle`，提交游戏原生 `sceNpScoreRecordScoreAsync`（`r4`=board id、`r5`=64 位分数，桥内按 SDK `int32_t` 上限截断到 `INT32_MAX`）时短暂更新状态并把 board ID 与分数交给 Recomp Achievements。Sony 在线服务仍按离线结果返回。静态追踪生成代码（`0x25EF44` 导入桩 → `0x1607D0` → `0x163460` → `func_00115BA8`）表明 board id 来自游戏内部 64 项榜单配置表（每项 `0xE8` 字节）的 `0..63` 索引，随提交状态机分支而变，因此**不要在未实测前往托管列表 `leaderboards` 里盲填 ID**（当前线上 `leaderboards` 保持 `[]`）。配置榜单前先用非 RecompLauncher 的离线运行设 `RL_ACH_TEST=1` 和 `RL_ACH_TEST_LOG=<路径>`，尝试触发游戏分数提交：Test Mode 会把每次真实 `lboard` 原样记录为 `Leaderboard #<ID>: <值>`，拿到真实 ID 与数值量级后再在列表的 Leaderboards 里配置同 ID、`format: "score"` 的榜单。当前尚未在真实会话中验证分数提交。

| 动作 | 键盘 | 手柄 |
|------|------|------|
| 移动 | W A S D | 左摇杆 |
| 闪避 | 方向键 | 右摇杆 |
| 跳跃 | Space 或 Z | A |
| 进食 / 标记 / 叼起 | F | B |
| 爪击 | E | X |
| 群体：进攻 / 诱饵 | V | Y |
| 潜行 / 撕咬 | 左 Ctrl / 左 Shift | LB / RB |
| 吼叫 | Caps Lock | 右摇杆按下 |
| 群体指令 | 1 | LT |
| 暂停、地图 / 信息 | Enter / Backspace | Start / Back |
| 道具、菜单 | 小键盘 8 / 2 / 4 / 6 | 十字键 |

**亚版确认键（`○` vs `×`）**：亚版菜单默认 **○ 确认**，因此在键盘上菜单确认要按 **`F`**（对应 Circle），按 `Space`（对应 Cross）在菜单里**不会**确认。
如果想让菜单也用 `×` 确认，在 `launcher.ini` 的 `[game]` 下设置 `enter_button=1`，或设置环境变量 `TJ_ENTER_BUTTON_ASSIGN=1` 后通过启动器启动游戏。

第一个连接的手柄是 1P，无论 Windows 把它分到哪个槽位（开着 Steam 时真实手柄往往不在第一槽）。退出方式：直接关窗口、按 Alt+F4，
或在 F1 选项菜单选 Quit to desktop（连按两次）；正在写入的存档会先安全写完再退出。

在 PlayStation 手柄上，界面映射 A/B/X/Y 对应 Cross/Circle/Square/Triangle，LB/RB 对应 L1/R1，LT/RT 对应 L2/R2，Back 对应 Create（Share）或触摸板，
Start 对应 Options。两类手柄同时连接时，以最后使用的那个为准。

游戏会根据你当前使用的设备显示对应按键提示：键鼠显示键盘按键，Xbox 手柄显示 A、B、X、Y、LB、RB 等图标，PS 手柄显示原版 PS3 按键图标。
在 **F1 > Button prompts** 中选择 `PS3` 可固定使用原版 PS3 提示。游戏暂停菜单里的“Controls”页面本身仍是 PS3 手柄图示。

![The game's PS3 button prompts and the PC key prompts that replace them](assets/pc-key-prompts.png)

![The in-game Controls screen](assets/controls-screen.jpg)

## 故障排查

| 问题 | 解决方法 |
|---|---|
| 构建中途报错停止 | 点击 **构建日志（Build log）** 直接在启动器内置日志界面查看（每秒自动刷新，只读共享打开，不会报“文件被占用”、也不会弹出外部记事本；上翻阅读时暂停自动跟随，点“跳到最新”恢复）。排除问题后返回点 **Build the game**，已完成的步骤会自动跳过。 |
| 提示“找不到授权文件 license is missing”（仅限美/欧版） | 把对应 `.rap` 放进游戏目录或点按钮添加。若你在 RPCS3 里玩过该游戏，授权文件通常在 RPCS3 的 `dev_hdd0\home\00000001\exdata` 目录；当 RPCS3 装在常见位置或桌面/开始菜单有名为 RPCS3 的快捷方式时，启动器会自动找到。亚版永远不会缺 `.rap`。 |
| 提示“没有 USRDIR\EBOOT.BIN 和 PARAM.SFO” | 选择解包出来的游戏根目录（内部包含 `PARAM.SFO` 与 `USRDIR`），或其外层 `PS3_GAME` 目录。 |
| 提示“RPCS3 未能解密 EBOOT” | 美/欧版：`.rap` 不是这份拷贝的授权文件（文件名应为 `UP9000-NPUA80523_00-TOKYOJUNGLE00001` 或 `EP9000-NPEA00275_00-00000020120613AR`）。亚版：确认传入的是 v1.00 亚版 `EBOOT.BIN`（光盘 SELF 无需 `.rap`）。 |
| 提示“解密后的 EBOOT 不是受支持版本” | 游戏版本不匹配。仅支持 `NPUA80523`、`NPEA00275` 及亚版 `NPHA80203`/`BCAS20233` 的 v1.00（不能带 1.01 更新）。 |
| 中文/韩文缺字、方块或空白 | 亚版默认优先加载微软正黑 `msjh.ttc`，缺韩文音节时从 `malgun.ttf` 补字（备用 `msyh.ttc`/`simsun.ttc`）。可通过环境变量 `TJ_FONT_FILE`（主字体）和 `TJ_FONT_HANGUL_FILE`（韩文补字字体）指定 Windows 字体名或完整 `.ttf`/`.ttc` 路径。 |
| 提示的确认键（`○` / `×`）与实际不符 | 亚版默认 `○` 确认（`TJ_ENTER_BUTTON_ASSIGN=0`）。要改成 `×` 确认，在 `launcher.ini` 写 `[game] enter_button=1`，或设环境变量 `TJ_ENTER_BUTTON_ASSIGN=1`。 |
| 过场动画被跳过 | 缺少 `engine\ffmpeg.exe`；运行 `TokyoJungle.exe --rebuild` 重新构建。 |
| 手柄无反应 | 先鼠标点击一下游戏窗口（输入只发给获得焦点的窗口）。 |
| 5.1/7.1 大音量时爆音、杂音 | 默认的 7.1 下混 + 峰值限幅器用于防止硬削波爆音。若想做新旧对比，可在环境中设置 `AUDIO_DOWNMIX=0` 和/或 `AUDIO_LIMITER=0` 回退到旧路径。 |
| 其他问题 | 最近一次的日志在 `logs\stdout.log` 和 `logs\stderr.log`，到[本 Fork Issues](https://github.com/hiyochi/TokyoJungleAsia/issues) 提交并附上日志。需要与 RPCS3 对比固件调用行为时，可用内置的 HLE 追踪与差分工具（见下节）。 |

**智能增量更新**：启动器（含 RecompLauncher 的 `--prepare`）判断引擎是否需要重编译时，不再对比整个仓库的 Git 提交号，而是对比 `engine\version.txt` 中记录的**引擎输入内容指纹**（`scripts/tj_engine_fingerprint.ps1` 计算，哈希范围只包括 `patches/ps3recomp`、`src/` 手写源码（不含构建期再生的 `src/gen`）、`scripts/*.py`、`tools/**/*.py`、`third_party`、`CMakeLists.txt`、ps3recomp 固定提交、区域、工具链和游戏 `EBOOT.ELF`）：

- **只改了启动器 `launcher.c`、文档或发布说明的更新**：指纹不变，升级后直接进入设置/游戏（RecompLauncher 的 `prepare` 返回 `Already built`），**不重编译引擎**。从旧机制（`v0.5.2` 及更早）首次升级到引入本机制的版本时，会做一次全量构建以迁移缓存并记录指纹，之后生效。
- **只改了 `src/` 手写 C++ 代码**：`lift` 子指纹不变，**跳过 PPU/SPU Python 代码生成**，保留 `.build\generated` 与 `.build\engine-build` 交给 Ninja 增量编译受影响的目标文件。
- **改了转换脚本、ps3recomp 补丁（需重新校验 `fuse_spu_loops` 契约）或游戏输入本身**：才重新跑 PPU/SPU 提升与契约检查，然后编译。
- **缓存持久化**：`generated` 实际存放在 `<DataRoot>\.build\generated`（源码目录下的 `generated` 为目录联接），CMake 构建目录在 `<DataRoot>\.build\engine-build`，都不随自升级替换 `source\` 而丢失。

要从零全量重新构建（含强制重新提升 PPU/SPU 代码），可运行 `TokyoJungle.exe --rebuild`（在命令行或快捷方式目标中执行）。非捆绑 Git 源码检出（`.build\tokyojungle`）仍沿用提交号检出与旧版 `engine\version.txt` 提交号比对。

## 调试：与 RPCS3 对比 HLE / 系统调用行为

本项目内置了移植自 `ps3recomp-ce` 的固件调用追踪与差分工具（`tools/hle_trace/`）。默认关闭时开销几乎为零。

快速上手（完整参数与原理见 [docs/HLE_TRACE_DIFF.md](docs/HLE_TRACE_DIFF.md)）：

```powershell
# 1. 生成导入桩清单（亚版 input\EBOOT.ELF 实测可解析 318 个导入桩）
python tools/hle_trace/make_imports_json.py --elf input/EBOOT.ELF -o analysis/EBOOT.imports.json

# 2. 在 PowerShell 中设置追踪环境变量后通过启动器 -play 启动（子进程会继承这些变量）
$env:PS3_HLE_CALLTRACE = "C:\runs\tj_port.jsonl"
$env:PS3_HLE_CALLTRACE_FILTER = "cellSail*,cellAudio*,cellGcmGetLastFlipTime,sc,-sc:141"
$env:PS3_HLE_CALLTRACE_WIN = "256"
.\TokyoJungle.exe -play
```

退出游戏后即可得到 `ps3-calltrace/1` 格式的 JSONL 文件（包含参数、返回值和指针参数窗口内发生变化的内存字节）。
参考侧可以用 RPCS3 的 GDB stub 抓取（`tools/hle_trace/rpcs3_probe/rpcs3_calltrace.py`，需将 PPU 解码器设为 Interpreter），
或直接把全速运行时的 `RPCS3.log`（HLE/PPU 设为 Trace 日志级别）用 `rpcs3_log2calltrace.py` 转换，再用 `hle_diff.py` 对比：

```powershell
python tools/hle_trace/hle_diff.py C:/runs/tj_port.jsonl C:/runs/tj_rpcs3.jsonl --imports analysis/EBOOT.imports.json
```

注意：本项目的运行时环境变量名是 **`PS3_HLE_CALLTRACE`**（不是 `ps3recomp` 原版追踪里的 `PS3_CALLTRACE`——后者在 `ppu_loader.cpp` 里
已被旧的间接调用打印计数器占用）。JSONL 数据格式仍是标准的 `ps3-calltrace/1`，与 RPCS3 侧工具完全互通。

## 当前状态

**可玩。** 仅限 Windows。

| 项目 | 状态 |
|---|---|
| 生存模式（上游美/欧版） | 已完整通关测试：**102 年生存局**（约 2 小时连续游玩）无崩溃、无死机 |
| 帧率 | **60 FPS**，包括大型打斗 |
| 影片、玩家与动物模型、菜单、声音、PC 操控 | 启动器构建的版本均正常 |
| 美版 PSN（`NPUA80523`） | 上游已支持并测试 |
| 欧版 PSN（`NPEA00275`） | 上游已支持并测试 |
| 亚洲版（`NPHA80203` PSN / `BCAS20233` 光盘） | **本 Fork 已支持**（`TJ_REGION=AS`）：在 `BCAS20233` v1.00 上实测了启动到标题、主菜单、繁中字幕与 `cellFont` 中文任务文字、韩文 `lang/KO` 与韩文文字、生存模式 3D 实机（约 60 FPS）、首次存档落盘、`○` 确认键和退出码 0 正常退出 |
| 日版光盘（`BCAS20219`） | 不支持 |
| 剧情模式全流程、亚版跨会话读档长测、本地双人 | 尚未完整测试 |
| Steam Deck / Proton | 未测试 |

**亚版细节说明：** 亚版 v1.00（`NPHA80203` 与 `BCAS20233` 共用同一份解密后的 `EBOOT.ELF`）在 `USRDIR/DATA` 下自带 `lang/CH`（繁体中文）
和 `lang/KO`（韩文），没有 `tj.edat`，光盘 SELF 解密不需要 `.rap`。程序默认使用繁体中文（语言 ID 10）+ 中文字体主字库 + `malgun.ttf`
韩文补字，将 `/dev_hdd0/game/NPHA80203` 和 `/dev_hdd0/game/BCAS20233` 都映射到解包根目录（因此光盘版会跳过硬盘安装步骤直接读取解包资源），
确认键默认为 `○`，存档目录前缀固定为 `BCAS20233-AUTO-`（即使游戏按 `NPHA80203` 查找目录也一样）。在启动器 **Language** 下拉框可在中文与韩文之间切换。

![The game's Stats screen after the run: Max years survived 102](assets/stats-102-years.jpg)

## 工作原理

```
EBOOT.BIN ──RPCS3 + 你的 .rap（亚版光盘不需要 .rap）──► EBOOT.ELF
    │
    ├── PPU 代码 ──ppu_lifter──► C++（约 7,900 个函数）  ┐
    └── 18 个 SPU 程序 ──spu_lifter──► C               ├─► zig / clang-cl ─► tokyojungle.exe
                       ps3recomp 运行时（HLE 系统接口、RSX → D3D12、音频、输入） ┘
```

1. **重编译**：把游戏的 PowerPC（PPU）与 SPU 机器码静态翻译成 C/C++。
2. **编译**：把这些 C/C++ 与重实现 PS3 操作系统、图形、声音和输入的 [ps3recomp](https://github.com/sp00nznet/ps3recomp) 运行时一起编译为原生 x86-64 程序。
3. **运行**：产物是一个普通 Windows 程序，从你的游戏拷贝目录读取游戏数据资源。

更多介绍见 [docs/ABOUT.md](docs/ABOUT.md)。

<details>
<summary><b>本项目在构建中增加了哪些东西</b></summary>

原说明在一台干净机器上无法直接复现构建，因为实际移植用到的 ps3recomp 工具和步骤比文档新。上游项目把这些流程脚本化了，本 Fork 在其上继续扩展：

- `patches/ps3recomp/tj-build-fixes.patch`：定点提交之后的 ps3recomp 修复（`find_functions` 调用目标扫描；SPU lifter 的 `bi $rN` 分类、非 r0 链接寄存器返回与 `orbi`/`xorhi`/`xorbi` 解码——没有它角色模型会渲染成尖刺；`find_spu_functions --raw`），外加首个 XInput 手柄作为 1P、任意显示器全屏、真机存档回调错误（新存档可解锁初始生存动物）、音频设备切换/重置后自动重开 Windows 输出并支持 5.1/7.1（`TJ_AUDIO_CHANNELS=3..8` 强制声道数）、遇到未映射地址 GPU 命令时跳过而不死机。
- `src/tj_font_queue.cpp`（由 `scripts/post_lift.py` 注入 Hook）：原版文本线程偶尔漏处理请求导致地图标签残留旧文字，现在会补画队列里剩余的请求。
- `scripts/tj_extract_spu_images.py`：18 个 SPU 程序内嵌在 `EBOOT.ELF` 中，按二进制指纹切出（无需运行时抓内存）；`scripts/tj_lift_spu.py` 负责提升它们。
- `scripts/tj_split_fixups.py`：针对 lifter 分块输出保留仍需要的 `gen_stubs.py` 修复。
- `scripts/fix_import_slots.py`：补齐 NID 数据库缺失的导入名（例如缺 `cellSailPlayerInitialize2` 时过场视频白屏）。
- `src/recomp_bridge.h`：HLE handler 上限扩到 554（原 512）。
- `tools/launcher/launcher.c`：启动器；`scripts/tj_build_all.ps1`：一键构建脚本。
- 欧版支持：`scripts/tj_region.py` 和 `src/tj_region.h` 将写死的美版地址平移到欧版 EBOOT；`scripts/region_map.py` 交叉核对。语言通过 `TJ_SYSTEM_LANGUAGE` 传给 `cellSysutilGetSystemParamInt`（`patches/ps3recomp/tj-region.patch`）。
- 4K：`patches/ps3recomp/tj-render-4k.patch` 让渲染器在物理分辨率足够的全屏显示器上使用 3 倍（3840×2160）。
- 帧率显示：`patches/ps3recomp/tj-fps-osd.patch` 绘制 FPS 并加入游戏内 F1 选项（保存到 `launcher.ini` 的 `TJ_SHOW_FPS`）。
- 游戏内选项：`patches/ps3recomp/tj-options.patch` 把选项放到 F1、改键放到 F2，并加入平滑（FXAA）、键盘提示、振动和主音量。
- SMAA：`patches/ps3recomp/tj-smaa.patch` 引入官方 SMAA（`third_party/smaa`）作为默认平滑选项，无法初始化时回退 FXAA。
- 退出到桌面：`patches/ps3recomp/tj-quit.patch` 加入双击确认的退出项。
- 外部解密 `tj.edat`：`patches/ps3recomp/tj-edat-file.patch` 支持 `TJ_EDAT_FILE` 指定解密文件位置，不污染原游戏目录。
- PlayStation 手柄：`patches/ps3recomp/tj-pad-sony.patch` 通过 Windows HID 读取 DualSense / DualShock 4（无需驱动或第三方库），参考自 [JonathanDC64/ps3recomp](https://github.com/JonathanDC64/ps3recomp)（MIT）。
- 按键提示：`patches/ps3recomp/tj-xbox-prompts.patch` 在原版按键贴图上绘制 Xbox 按键并覆盖各语言；`src/tj_prompt_text.cpp` 处理文本部分。
- 跳过开场：`patches/ps3recomp/tj-skip-intro.patch` 与 `src/tj_crt_overrides.cpp` 中的 `tj_title_skip_intro`。
- **亚版支持（本 Fork）**：`patches/ps3recomp/tj-asia.patch` 提供中文字体优先 + 韩文 Hangul 伴侣字体回退（`TJ_FONT_FILE`、`TJ_FONT_HANGUL_FILE`）、`PS3_HDD_GAME_ALIASES` VFS 别名映射（亚版光盘直接读解包目录跳过安装）、只读文件 `fsync` 直接成功、`cellGame` 报告 64 GB 可用空间、`cellMsgDialog` SDK 对话框语义与 `cellSysutil` 确认键返回；`scripts/tj_region.py` 与 `src/tj_region.h` 保存 US -> AS 地址与 TOC 偏移映射（`TJ_REGION=AS`），`TJ_SAVE_DIR_PREFIX` 指定 `BCAS20233-AUTO-` 存档前缀。`scripts/extract_iso.py` 负责从 ISO 提取 `PS3_GAME`。`tests/test_asia_region.py` 对照亚版 ELF 验证映射表。
- **音频、GCM 修正与差分工具（移植自 `ps3recomp-ce`）**：`patches/ps3recomp/tj-ce-imports.patch` 修复 8 声道下混爆音（标准 ITU-R 下混 + 峰值限幅），检查 WASAPI `Start` 失败并清理句柄，将 `cellGcmGetLastFlipTime` 改为与 `sys_time_get_system_time` 同源的微秒值，返回索尼官方默认 GCM FIFO 字大小，并新增可选 HLE/系统调用追踪（`PS3_HLE_CALLTRACE`）和 `tools/hle_trace/` 下的差分工具（见 [docs/HLE_TRACE_DIFF.md](docs/HLE_TRACE_DIFF.md)）。用该追踪实机还发现 `cellSail` 的 `PLAYER_CALL_COMPLETED` 丢失了调用方传入的 `userParam`，现已在 `src/main.cpp` 中按索尼 `libSail` 约定在 `param1` 原样回传（`Boot`/`OpenStream`/`CloseStream`/`Stop` 取 `r4`，`Start` 取 `r5`）。
- **AMD FSR 1 与输出分辨率解耦（本 Fork）**：`patches/ps3recomp/tj-fsr1.patch`（第 17 个补丁）在 D3D12 呈现阶段加入官方 AMD FSR 1（`third_party/fsr1`，MIT；`CMakeLists.txt` 与 SMAA 一样把 `ffx_a.h`/`ffx_fsr1.h` 转为 C 数组并用 `tj_shader_compile_cached` 编译缓存着色器），并支持通过 `TJ_OUTPUT_MONITOR` / `TJ_OUTPUT_WIDTH`+`TJ_OUTPUT_HEIGHT` 让交换链输出尺寸独立于整数倍内部渲染尺寸；启动器新增 `FSR 1` 开关（`[video] fsr`），游戏内 F1 的 Smoothing 增加 `FSR 1` 并新增 `Sharpening`（`[game] sharpness`）。测试见 `tests/test_fsr1_shader.py`（`D3DCompile` 编译校验、CPU 常量校验与干净提交全补丁顺序应用）。
- **游戏内覆盖菜单中英文双语（本 Fork）**：`patches/ps3recomp/tj-overlay-zh.patch`（第 18 个补丁）修改 `libs/input/cellPad.c`：新增 `pad_ovl_lang_zh()` 语言判定与 `pad_ovl_tr()` 字符串映射，`pad_ovl_text` 改为 UTF-8 转 UTF-16 的 `DrawTextW`（中文用微软雅黑、英文用 Segoe UI），F1 选项页和 F2 按键页的所有标题、选项、帮助、按键动作名与状态提示全部支持中文，注册 ABI 与保存键值完全不变。测试见 `tests/test_overlay_zh.py`（语言优先级、覆盖率、GDI 位图真实渲染）。
- **通用后渲染重采样通道（本 Fork）**：`patches/ps3recomp/tj-output-resample.patch`（第 19 个补丁）扩展了输出尺寸解析（环境变量 `TJ_OUTPUT_RES` 与 ini `[video] output_res` 等优先级链）、任意目标尺寸下的窗口工作区自适应、开启重采样时对内部 3x（4K）限制的解除，并把默认重采样滤波从双线性升级为 Catmull-Rom 双三次（在 `third_party/fsr1/tj_fsr1_wrap.h` 的 `blit_ps`）。启动器新增 `目标输出分辨率（重采样）` 选择器（`[video] output_res`）。测试见 `tests/test_output_resample.py`。
- **超宽 21:9 输出与比例保持黑边（本 Fork）**：`patches/ps3recomp/tj-ultrawide-output.patch`（第 20 个补丁）在重采样通道里加入内画幅视口计算 `d3d12_present_inner_viewport` 与 `output_aspect`（`fit` 默认保持比例、黑边清黑 `d3d12_present_clear_bb_bars`；`stretch` 铺满），FSR 1 的 EASU/RCAS 通过未用常量槽传画幅原点偏移，SMAA pass 3 与 FXAA 改视口/裁剪矩形到内画幅，四种滤波全部支持超宽输出。启动器预设新增 `2560 × 1080 (21:9)` 与 `3440 × 1440 (21:9)`。测试见 `tests/test_ultrawide_output.py`（几何计算与全补丁干净应用）及实机像素测量（`docs/TESTING.md`）。
- **实验性 Hor+ 视野扩展**。第 21 个补丁 `patches/ps3recomp/tj-horplus.patch` 和 `scripts/tj_lift_spu.py` 让主场景顶点着色器与 SPU 几何剔除共用同一水平缩放比例，呈现时恢复物体比例。手动升级时需重新生成 SPU 代码并编译。`tests/test_horplus.py` 检查补丁顺序、缩放比例、绘制分类和剔除范围。
- **独立 F3 作弊菜单（本 Fork）**：第 24 个补丁 `patches/ps3recomp/tj-cheat-menu.patch`（在第 23 个补丁 `tj-flipgov-region.patch` 修正亚版 flip governor 地址之后应用）为覆盖层新增第三页 `PAD_OVL_PAGE_CHEATS` 与 `cellPad_overlay_register_cheat` 接口（独立列表，不占用 F1 选项），WndProc 处理 `VK_F3`，支持 LB/RB 循环翻页、F3 防误绑定和中英文绘制；作弊数值逻辑在 `src/tj_cheats.cpp`。
- **可选高画质渲染增强（本 Fork）**：第 22 个补丁 `patches/ps3recomp/tj-hq-enhancements.patch`（配合 `third_party/fsr1/tj_fsr1_wrap.h` 的 `postfx_ps`）新增强制各向异性过滤、负 Mipmap LOD Bias、`SMAA_PRESET_ULTRA`、独立 RCAS 锐化与色彩调校（F1 新增 **额外锐化** / **色彩调校**）、阴影贴图放大、安全离屏 RT 放大、10-bit 交换链（自动回退 `RGBA8`）以及运行时 DDS 纹理哈希导出/替换。测试见 `tests/test_hq_enhancements.py`。

</details>

## 手动构建

正常方式是用启动器构建（见[立即游玩](#立即游玩)）或用一键脚本（见方式一）。下面是等效的手工命令步骤。需要 CMake、Ninja、LLVM（`clang-cl`）、
Visual Studio 2022 Build Tools（或更新版本）与 Python 3.10+，以及你自己拷贝解密后的 `EBOOT.ELF` 和 `PARAM.SFO`。

```bash
git clone https://github.com/sp00nznet/ps3recomp.git
git clone https://github.com/hiyochi/TokyoJungleAsia.git tokyojungle   # 本 Fork（上游 sumeriangod 没有亚版与 CE 补丁）
cd ps3recomp && git checkout d7fff845aca42b5083791801a01d150f5f0ec18c
git apply ../tokyojungle/patches/ps3recomp/ps3recomp-tokyojungle-2026-10-17.patch
git apply ../tokyojungle/patches/ps3recomp/tj-build-fixes.patch
git apply ../tokyojungle/patches/ps3recomp/tj-region.patch
git apply ../tokyojungle/patches/ps3recomp/tj-render-4k.patch
git apply ../tokyojungle/patches/ps3recomp/tj-fps-osd.patch
git apply ../tokyojungle/patches/ps3recomp/tj-savedata-atomic.patch
git apply ../tokyojungle/patches/ps3recomp/tj-zig.patch
git apply ../tokyojungle/patches/ps3recomp/tj-options.patch
git apply ../tokyojungle/patches/ps3recomp/tj-smaa.patch
git apply ../tokyojungle/patches/ps3recomp/tj-quit.patch
git apply ../tokyojungle/patches/ps3recomp/tj-edat-file.patch
git apply ../tokyojungle/patches/ps3recomp/tj-pad-sony.patch
git apply ../tokyojungle/patches/ps3recomp/tj-xbox-prompts.patch
git apply ../tokyojungle/patches/ps3recomp/tj-skip-intro.patch
git apply ../tokyojungle/patches/ps3recomp/tj-asia.patch
git apply ../tokyojungle/patches/ps3recomp/tj-ce-imports.patch
git apply ../tokyojungle/patches/ps3recomp/tj-fsr1.patch
git apply ../tokyojungle/patches/ps3recomp/tj-overlay-zh.patch
git apply ../tokyojungle/patches/ps3recomp/tj-output-resample.patch
git apply ../tokyojungle/patches/ps3recomp/tj-ultrawide-output.patch
git apply ../tokyojungle/patches/ps3recomp/tj-horplus.patch
git apply ../tokyojungle/patches/ps3recomp/tj-hq-enhancements.patch
git apply ../tokyojungle/patches/ps3recomp/tj-flipgov-region.patch
git apply ../tokyojungle/patches/ps3recomp/tj-cheat-menu.patch
cd ../tokyojungle
pip install -r requirements.txt
cp /path/to/EBOOT.ELF /path/to/PARAM.SFO input/
export TJ_REGION=AS   # 美版用 US，欧版用 EU，亚版用 AS（CMake 的 -DTJ_REGION 与此保持一致）
python scripts/analyze.py
python scripts/fix_import_slots.py
python scripts/tj_split_fixups.py
python scripts/tj_extract_spu_images.py
python scripts/tj_lift_spu.py
python -I scripts/fuse_spu_loops.py --apply
cmake -B build-clang -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DTJ_REGION=${TJ_REGION:-US}
cmake --build build-clang
```

开发调试运行可用 `scripts\launch_tokyojungle.ps1 -Run -Recommended -GameData <游戏目录>`（2K 可加 `-RenderScale 2 -DisplayVBlank -PresentPhase`）。
过场动画需要 `ffmpeg.exe` 在 `tokyojungle.exe` 旁边或 `PATH` 中。美/欧版需要把解密后的 `tj.edat` 放到对应位置（或用 `TJ_EDAT_FILE` 指定）；
亚版没有 `tj.edat`，自动跳过。

已验证游戏文件哈希见 [docs/GAME_INPUT_HASHES.md](docs/GAME_INPUT_HASHES.md)。更多测试记录：[docs/TESTING.md](docs/TESTING.md)、
[docs/HISTORY-2026-09.md](docs/HISTORY-2026-09.md)。

## 仓库目录结构

| 路径 | 内容 |
|---|---|
| `src/` | 游戏专用运行时代码：入口点、HLE 桥接、覆盖函数、存档事务与地区地址表 |
| `scripts/` | 重编译各阶段脚本、ISO 解包（`extract_iso.py`）、一键构建（`tj_build_all.ps1`）与发布打包（`make_release.ps1`） |
| `patches/ps3recomp/` | 对 `ps3recomp` 的全部修改补丁（共 21 个），构建时按顺序应用 |
| `tools/launcher/` | 游戏启动器源码（`TokyoJungle.exe`） |
| `tools/hle_trace/` | 可选 HLE/系统调用 JSONL 追踪对比工具与 `EBOOT.imports.json` 生成脚本 |
| `.github/workflows/` | GitHub Actions 发布工作流（`release.yml`），配合 `.github/release-notes-template.md` 自动生成 Release |
| `third_party/` | 附带各自许可证的第三方库（SMAA、AMD FSR 1、Recomp Achievements SDK 及 rcheevos/cJSON） |
| `tests/` | 原生测试与分析/单元测试脚本（含亚版地址表与对话框语义测试、CE 差分与音频限幅测试） |
| `docs/`、`assets/` | 文档、游戏文件哈希、截图与应用图标 |

**切勿提交游戏文件或由游戏生成的内容**：解密后的 EBOOT、`tj.edat`、`.rap`、`PARAM.SFO`、`PIC1.PNG`、ISO 镜像、`gamedata/`、`generated/` 或编译产物 `engine/`。

## 致谢

- **原始移植与 ps3recomp**：[sp00nznet](https://github.com/sp00nznet)。
- **渲染器、60 FPS 与 2K、帧率调度、稳定性与操控**（2026 年 8–10 月），实机测试：[LasVola](https://github.com/LasVola)。
- **自动构建、启动器与构建修复**：[Silvio Diaz](https://github.com/SilvioDiaz)。
- **存档事务保护**（存档失败保留上一份；`src/tj_savedata_transaction.cpp`）：[MatyMeatBoy](https://github.com/MatyMeatBoy)。
- **上游项目主体**（欧版与多语言、新启动器、4K、帧率显示、游戏内选项、SMAA）：[sumeriangod](https://github.com/sumeriangod)。
- **部分音频/GCM 修复与 HLE 差分工具**：来自社区分支 [dysasm/ps3recomp-ce](https://github.com/dysasm/ps3recomp-ce)（相关作者包括 Dysasm、Pepa Drozd、Jonathan Del Corpo、soyjxck、tekulvw 等，具体提交见 `patches/ps3recomp/README.md`）。
- **亚版适配与本 Fork 整合**：本仓库维护者（`hiyochi` 等）与 AI 辅助开发。
- 影片解码使用 [FFmpeg](https://ffmpeg.org)；解密使用 [RPCS3](https://rpcs3.net)。两者均不包含在本仓库中。
- 抗锯齿：[SMAA](https://github.com/iryoku/smaa)，作者 Jorge Jimenez、Jose I. Echevarria、Belen Masia、Fernando Navarro、Diego Gutierrez。
- 空间超分与锐化：[AMD FidelityFX Super Resolution 1.0 (FSR 1)](https://github.com/GPUOpen-Effects/FidelityFX-FSR)，Advanced Micro Devices, Inc.
- 成就通道：[Recomp Achievements](https://github.com/elripalda/RecompAchievements)（elripalda），含 rcheevos 与 cJSON。

## 法律声明

这是一个非官方爱好者项目，与 Sony、Japan Studio 或 Crispy's 没有任何隶属或授权关系。**Tokyo Jungle** 是 Sony Interactive Entertainment 的商标。
**本项目不包含游戏数据，也严禁分享游戏数据：** 每位玩家都必须使用自己合法拥有的游戏拷贝进行构建。请勿上传编译好的 `engine` 目录、`EBOOT.ELF` 或 `generated/` 下的任何内容——它们均由游戏生成。

## 许可证

Tokyo Jungle Recomp 基于 [MIT 许可证](LICENSE)开源。

本项目的运行还依赖使用其他许可证的代码，各自保留其原许可证条款：

- [ps3recomp](https://github.com/sp00nznet/ps3recomp)（MIT），构建时取固定提交并应用 `patches/ps3recomp/` 补丁
- [SMAA](https://github.com/iryoku/smaa)（MIT，`third_party/smaa/LICENSE.txt`）
- [AMD FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR)（MIT，`third_party/fsr1/LICENSE.txt`，固定提交 `a21ffb8f6c13233ba336352bdff293894c706575`）
- [Recomp Achievements SDK](https://github.com/elripalda/RecompAchievements)（Recomp Achievements License 1.0，`third_party/recomp-achievements/LICENSE`，固定提交 `493eca89f4951a6055008bcdba83e00ed39aeae5`；附带的 rcheevos 与 cJSON 均为 MIT，各自许可证在对应 `third_party/recomp-achievements/sdk/third_party/` 子目录下）

发布压缩包所附工具及许可证列在 `THIRD-PARTY.txt` 中。本许可证仅覆盖项目自身的代码，不授予你对索尼游戏、代码或素材的任何权利，也不授予由你的游戏拷贝生成物的任何权利。

<div align="center">

**Let's keep Tokyo Jungle alive.（让《东京丛林》继续活下去。）**

</div>
