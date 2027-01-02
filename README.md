# Gold Weapon Customizer v3.1.0 (GTA VI 金武配件与涂装自动同步插件)

**简体中文** | [English](README.en.md)

> 让 GTA VI 金色/独特收藏武器自动同步标准父枪的非默认战术配件、枪管/枪托浮点数值与主枪材质/迷彩涂装，完整保留独特皮肤与原生迷彩配件，**零热键、零自绘菜单、零商店 Hook**。

---

## v3.1.0 核心更新亮点

- **配件涂装主题自动同步（`match_attachment_theme=3` 默认，支持 `0/1/2/3` 随时切换）**：
  - 完整拷贝主枪代表区域的 `finishId`、`subPreset` 与 `matInst` 全量覆写参数（含自定义 RGB/调色板与迷彩纹理/层参数）。
  - 打通 `rCount == 0` 无命名区附件（修复 AK / MP5 扩容弹匣 `pk=0xEB920A0A` 此前不染色的问题）。
  - **`mode=3`（默认）**：枪口/消音器与弹匣取消默认黑外壳白名单限制，全染所有非原生迷彩/贴纸/染色且非镜片区域；瞄具、手电/激光与前握把维持保守默认黑外壳匹配（`mode=2` 行为）。
  - 严格保护枪身本体、光学镜片/橡胶功能区、原生带 Pass-4 迷彩/贴纸/高彩涂装的配件（如红黑 AK 消音器与瞄具、FAL 国旗贴纸弹匣），以及自动跳过拼色/无主导涂装武器（如蓝霰弹枪）。
- **枪管/枪托浮点数值叠加与竞赛扳机同步（`sync_barrel_stock_stats=1`, `sync_trigger=1`）**：
  - 保留金武原生枪管/枪托外观的同时，通过路径 1 浮点访问器（`0x05334830`）叠加父枪改装枪管/枪托的操控、精准与射程属性；默认同步竞赛扳机。

---

## Release 发行包版本说明（二选一）

我们在 [Releases (v3.1.0)](https://github.com/54548787616/gta6-gold-weapon-customizer/releases/tag/v3.1.0) 提供两个发行包，按你的环境按需下载即可：

| 发行包 | 适用人群 | 包含内容 | 说明 |
| :--- | :--- | :--- | :--- |
| **`gold-weapon-customizer-v3.1.0.zip`**<br>（标准插件版） | **已安装 VISE（ABI 1.6+）** 的玩家 | `plugins/gold-weapon-customizer.asi`<br>`plugins/gold-weapon-customizer.ini` | 轻量纯插件包，绝不触碰你现有的 VISE 与 `vise.ini` |
| **`gold-weapon-customizer-v3.1.0-with-vise-1.3.0.zip`**<br>（**带前置整合版 / 开箱即用**） | **尚未安装 VISE** 的 Windows 启动器玩家（如 Vodka Continued / Tequila / CNF 2.0 / WingVIn / Larp / Vesper 等；Coroq/Kelvaroq 除外） | 内置 **VISE v1.3.0 最小核心前置**：<br>`xinput1_4.dll`、`vise_core.dll`、`vise-bundle.json`、`vise.ini`、`profiles/1.0.2.1.json`、`profiles/natives.1.0.2.1.json`<br>+<br>`plugins/gold-weapon-customizer.asi`<br>`plugins/gold-weapon-customizer.ini` | 解压到运行器 `.exe` 同级目录即开箱即用（Tequila 请放 `tequila.exe` 同级，勿放 `native\`；CNF 2.0 请放 `bin\` 旁 `cnf.exe`）；**不含** `vise-menu.asi` / `vise-mnk.asi` 等无关附加组件，也**不覆盖**根目录 `README.md`/`LICENSE` |

> **提示**：如果你已经安装过 VISE 且自定义过 `vise.ini`，请直接下载**标准插件版**；若使用**带前置整合版**覆盖已有 VISE 目录，请先备份或保留你原有的 `vise.ini`。

---

## 前置模组与运行环境（必需）

| 类别 | 名称 | 版本要求 / 实测版本 | 说明 |
| :--- | :--- | :--- | :--- |
| **必需前置** | **兼容 VISE 的 GTA VI 启动器 / 运行器** | Windows x64（如 **Vodka Continued**、**Tequila** 等） | 插件不绑定特定启动器名称，见下方完整兼容清单 |
| **必需前置** | **VISE (Vice Improved Script Engine)** | **ABI 1.6+**（已内置 **`v1.3.0`**，兼容 `v1.2.5+`） | 提供 `plugins/*.asi` 加载器、Tick 调度与 Hook 框架（**带前置整合版已内置 `v1.3.0`**） |
| **游戏本体** | **GTA VI (Xbox Build)** | **`v1.0.2.1`**（`game_scarlett_master.exe`，COFF Timestamp `0x6AF783D4`） | 内置 RVA 与特征码严格校验，版本不匹配时自动安全休眠 |

### 兼容启动器与运行器（基于 [VISE](https://github.com/letilav0/VISE) 官方支持）
本插件仅依赖 **VISE C ABI 1.6+** 与 **GTA VI `1.0.2.1` 镜像**，不绑定启动器名称，因此兼容所有搭载 VISE 的 Windows x64 启动器与运行器：
- **内置一键 VISE 管理的启动器**：**VODKA**（`0.7.0+` / **Vodka Continued** / VODKA RDNA）、**Tequila / Tequila Launcher**（放 `tequila.exe` 同级 `plugins/`，**非 `native\`**）、**Ignition（`1.3.11+`）**。
- **其他 VISE 自动识别启动器**：**AmericasLauncher**、**XSEmu**、**VILauncher**、**ViceLauncher**、**MiniXS Launcher**、**LARP Launcher**。
- **兼容 Windows 运行器内核**：**CNF 2.0**（`bin\cnf.exe`，需 VISE `v1.3.0+`，整合包已内置）、**WingVIn**（需 VISE `v1.3.0+`）、`Larp` / `LarpCity` / `CNF-Larp`、`LARPSLOP`、`ReVIctory`、`VIctory`、`Vesper`、`Aura`、`DILIH`、`Jaxe`、`Sousa`、`MiniXS`、`Foxhound`、`Darner`、`OceanDrive`、`Anachronic` 等，以及 Linux **PengVIn（Proton / Wine 模式）**。
- **特殊说明**：
  - **Coroq（`v1.5.1+`）/ Kelvaroq**：忽略 `xinput1_4.dll`，需先通过官方 `VISE-Kelvaroq` 挂载 VISE，再使用本插件的**标准插件版**（`gold-weapon-customizer-v3.1.0.zip`）。
  - **不支持直接加载的场景**：仅装 ViceHook / Kerosene 而未装 VISE 的环境（改用 VISE 即可同时兼容）；Linux 原生 ELF（`xmem` / 原生 `PengVIn` `.so` 体系，需源码移植）。

### 兼容性说明
- **零商店 Hook 冲突**：全插件仅注册 **3 个引擎 Hook**（`0x01019110` Pass-2 组件保留、`0x05334830` 浮点属性叠加、`0x012102A0` Pass-4 材质涂装同步）与 **1 字节 Pass-2 原子补丁**（`0x01018BAE: 0x84 -> 0x23`）。
- **已验证与以下常见模组完全兼容**（无 RVA Hook 重叠）：
  - `special-weapons-buyable.asi`（商店直接购买特殊/收藏武器）
  - `home-makeup-1.3.2.asi`
  - 常见 VISE 原生插件与 Luau 脚本
- **存档安全**：全程只读原生 Inventory API，不修改枪店脚本与存档结构。

---

## AI Agent 直接执行命令（安装 / 配置 / 验收 / 卸载）

> **给 AI Agent 的执行约束**：
> - 将 `$GameDir` 替换为用户的 **启动器/运行器根目录**（包含 `vodka-continued.exe`、`vodka.exe`、`tequila.exe`、`cnf.exe`、`larp.exe`、`vesper.exe` 等运行器 `.exe` 的目录；Tequila 为 `tequila.exe` 同级目录，非 `native\`；CNF 2.0 为 `bin\` 目录）。
> - 覆盖 `.asi` / `.dll` 前，必须确认对应的游戏/运行器进程已退出。
> - 如果目标目录已存在 `vise.ini` 与 `vise_core.dll`，优先使用 **2A（标准插件版）**，绝不覆盖用户原有 `vise.ini`；如果未安装 VISE，使用 **2B（带 VISE 1.3.0 前置整合版）**（Coroq/Kelvaroq 除外，须先装官方 `VISE-Kelvaroq` 再执行 2A）。

### 1. 前置环境自动检测（自动判定应选标准版还是带前置整合版）

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"  # 替换为实际的运行器根目录（如 Vodka Continued / Tequila / CNF 2.0 的 bin 目录等）
$ErrorActionPreference = "Stop"

if (Get-Process -Name "vodka-continued","vodka","tequila","cnf","larp","vesper","revictory","victory" -ErrorAction SilentlyContinue) {
  throw "PREFLIGHT_FAIL: 游戏运行器正在运行，请先关闭游戏再部署。"
}
$RunnerExe = @("vodka-continued.exe","vodka.exe","tequila.exe","cnf.exe","larp.exe","vesper.exe","revictory.exe","victory.exe","aura.exe") |
  Where-Object { Test-Path (Join-Path $GameDir $_) } | Select-Object -First 1
if (-not $RunnerExe) {
  throw "PREFLIGHT_FAIL: 未在 '$GameDir' 找到常见 GTA VI 运行器 .exe，请核对启动器根目录。"
}
$HasVise = (Test-Path (Join-Path $GameDir "vise_core.dll")) -and (Test-Path (Join-Path $GameDir "xinput1_4.dll"))
if ($HasVise) {
  Write-Output "PREFLIGHT_OK ($RunnerExe): VISE_PRESENT -> 请执行 2A（标准插件版）"
} else {
  Write-Output "PREFLIGHT_OK ($RunnerExe): VISE_MISSING -> 请执行 2B（带 VISE 1.3.0 前置整合版）"
}
```

### 2A. 一键安装「标准插件版」（已有 VISE 用户）

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"  # 替换为实际的 Vodka Continued 根目录
$ErrorActionPreference = "Stop"

$Version        = "v3.1.0"
$ZipUrl         = "https://github.com/54548787616/gta6-gold-weapon-customizer/releases/download/$Version/gold-weapon-customizer-$Version.zip"
$ExpectedZipSha = "BAD87EBDFAA950C63BBCCE257EE253F8BEF0A1AACA2B4F7179EF62824C971655"
$ExpectedAsiSha = "EB00A5957C12070D93A79E0CD4058F8817091ADCA2DC40B30311572A5858AD30"

if (Get-Process -Name "vodka-continued" -ErrorAction SilentlyContinue) {
  throw "ABORT: 请先关闭 vodka-continued 游戏进程。"
}

$WorkDir = Join-Path $GameDir "_gwc_install_tmp"
$ZipPath = Join-Path $WorkDir "gold-weapon-customizer-$Version.zip"
$ExtDir  = Join-Path $WorkDir "extracted"
New-Item -ItemType Directory -Force -Path $ExtDir | Out-Null

try {
  Invoke-WebRequest -Uri $ZipUrl -OutFile $ZipPath -UseBasicParsing
  $ActualZipSha = (Get-FileHash -Path $ZipPath -Algorithm SHA256).Hash.ToUpperInvariant()
  if ($ActualZipSha -ne $ExpectedZipSha) {
    throw "SHA256_MISMATCH (zip): expected=$ExpectedZipSha actual=$ActualZipSha"
  }

  Expand-Archive -Path $ZipPath -DestinationPath $ExtDir -Force

  $PluginsDir = Join-Path $GameDir "plugins"
  New-Item -ItemType Directory -Force -Path $PluginsDir | Out-Null
  foreach ($f in @("gold-weapon-customizer.asi", "gold-weapon-customizer.ini")) {
    $dst = Join-Path $PluginsDir $f
    if (Test-Path $dst) { Copy-Item $dst "$dst.bak" -Force }
    Copy-Item (Join-Path $ExtDir "plugins\$f") $dst -Force
  }

  $DeployedAsiSha = (Get-FileHash -Path (Join-Path $PluginsDir "gold-weapon-customizer.asi") -Algorithm SHA256).Hash.ToUpperInvariant()
  if ($DeployedAsiSha -ne $ExpectedAsiSha) {
    throw "SHA256_MISMATCH (asi): expected=$ExpectedAsiSha actual=$DeployedAsiSha"
  }
  Write-Output "INSTALL_OK (STANDARD): Gold Weapon Customizer $Version 已完成部署并通过校验 ($DeployedAsiSha)"
} finally {
  Remove-Item -Recurse -Force $WorkDir -ErrorAction SilentlyContinue
}
```

### 2B. 一键安装「带 VISE 1.3.0 前置整合版」（未装 VISE 用户，自动保护已有 `vise.ini`）

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"  # 替换为实际的运行器根目录（如 Vodka Continued / Tequila / CNF 2.0 bin 目录）
$ErrorActionPreference = "Stop"

$Version         = "v3.1.0"
$ZipUrl          = "https://github.com/54548787616/gta6-gold-weapon-customizer/releases/download/$Version/gold-weapon-customizer-$Version-with-vise-1.3.0.zip"
$ExpectedZipSha  = "2A397507C47E4B5CA9802ADF3102AB6FC0376DCF48719BF9CC8BB6F4600F4CE8"
$ExpectedAsiSha  = "EB00A5957C12070D93A79E0CD4058F8817091ADCA2DC40B30311572A5858AD30"
$ExpectedViseSha = "1A6CC47E76387A14FE4A33867BC89D5B8653FBDFBAA1A0FED56B99E03D33BD12"

if (Get-Process -Name "vodka-continued","vodka","tequila","cnf","larp","vesper","revictory","victory" -ErrorAction SilentlyContinue) {
  throw "ABORT: 请先关闭游戏运行器进程。"
}

$WorkDir = Join-Path $GameDir "_gwc_bundle_tmp"
$ZipPath = Join-Path $WorkDir "gold-weapon-customizer-$Version-with-vise-1.3.0.zip"
$ExtDir  = Join-Path $WorkDir "extracted"
New-Item -ItemType Directory -Force -Path $ExtDir | Out-Null

try {
  Invoke-WebRequest -Uri $ZipUrl -OutFile $ZipPath -UseBasicParsing
  $ActualZipSha = (Get-FileHash -Path $ZipPath -Algorithm SHA256).Hash.ToUpperInvariant()
  if ($ActualZipSha -ne $ExpectedZipSha) {
    throw "SHA256_MISMATCH (bundle zip): expected=$ExpectedZipSha actual=$ActualZipSha"
  }

  Expand-Archive -Path $ZipPath -DestinationPath $ExtDir -Force

  # 保留已存在的 vise.ini，不覆盖用户原有配置
  $HadViseIni = Test-Path (Join-Path $GameDir "vise.ini")
  foreach ($f in @("xinput1_4.dll", "vise_core.dll", "vise-bundle.json")) {
    Copy-Item (Join-Path $ExtDir $f) (Join-Path $GameDir $f) -Force
  }
  if (-not $HadViseIni) {
    Copy-Item (Join-Path $ExtDir "vise.ini") (Join-Path $GameDir "vise.ini") -Force
  }

  $ProfilesDir = Join-Path $GameDir "profiles"
  $PluginsDir  = Join-Path $GameDir "plugins"
  New-Item -ItemType Directory -Force -Path $ProfilesDir, $PluginsDir | Out-Null
  Copy-Item (Join-Path $ExtDir "profiles\*") $ProfilesDir -Force
  foreach ($f in @("gold-weapon-customizer.asi", "gold-weapon-customizer.ini", "gold-weapon-customizer-LICENSE.txt")) {
    $dst = Join-Path $PluginsDir $f
    if ((Test-Path $dst) -and ($f -ne "gold-weapon-customizer-LICENSE.txt")) { Copy-Item $dst "$dst.bak" -Force }
    Copy-Item (Join-Path $ExtDir "plugins\$f") $dst -Force
  }

  $DeployedViseSha = (Get-FileHash -Path (Join-Path $GameDir "vise_core.dll") -Algorithm SHA256).Hash.ToUpperInvariant()
  $DeployedAsiSha  = (Get-FileHash -Path (Join-Path $PluginsDir "gold-weapon-customizer.asi") -Algorithm SHA256).Hash.ToUpperInvariant()
  if ($DeployedViseSha -ne $ExpectedViseSha) { throw "SHA256_MISMATCH (vise_core.dll): $DeployedViseSha" }
  if ($DeployedAsiSha  -ne $ExpectedAsiSha)  { throw "SHA256_MISMATCH (asi): $DeployedAsiSha" }
  Write-Output "INSTALL_OK (WITH_VISE_1.3.0): VISE 1.3.0 核心前置与 Gold Weapon Customizer $Version 已完成部署并校验通过"
} finally {
  Remove-Item -Recurse -Force $WorkDir -ErrorAction SilentlyContinue
}
```

### 3. 可选：切换配件涂装模式（`match_attachment_theme=0/1/2/3`）或开启结构件同步

```powershell
$IniPath = "E:\GTA6_Launchers\vodka-continued\plugins\gold-weapon-customizer.ini"
# 例如切换为保守默认黑外壳模式 (2)，或恢复默认全染枪口/弹匣模式 (3)：
(Get-Content $IniPath -Raw) -replace '(?m)^match_attachment_theme=\d+', 'match_attachment_theme=2' | Set-Content -Path $IniPath -NoNewline -Encoding ascii
Select-String -Path $IniPath -Pattern '^(match_attachment_theme|sync_structural)='
```

### 4. 启动游戏后日志验收（`vise.log`）

用户启动游戏并拔出一把已改装过父枪的金武后执行：

```powershell
$LogPath = "E:\GTA6_Launchers\vodka-continued\vise.log"
$Lines = Select-String -Path $LogPath -Pattern "GoldWeaponCustomizer" | ForEach-Object { $_.Line }
$Lines
if (-not ($Lines -match "v3\.1\.0 ready")) { throw "VERIFY_FAIL: vise.log 中未检测到 v3.1.0 ready" }
if ($Lines -match "\[ERROR\]") { throw "VERIFY_FAIL: vise.log 中检测到 GoldWeaponCustomizer 报错" }
Write-Output "VERIFY_OK: 插件运行正常且零报错"
```

### 5. 一键干净卸载（仅移除本插件，不动 VISE）

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"
if (Get-Process -Name "vodka-continued" -ErrorAction SilentlyContinue) {
  throw "ABORT: 请先关闭 vodka-continued 游戏进程。"
}
Remove-Item -Force -ErrorAction SilentlyContinue `
  (Join-Path $GameDir "plugins\gold-weapon-customizer.asi"), `
  (Join-Path $GameDir "plugins\gold-weapon-customizer.ini"), `
  (Join-Path $GameDir "plugins\gold-weapon-customizer-LICENSE.txt")
Write-Output "UNINSTALL_OK"
```

---

## 核心特性

1. **纯后台父枪 → 金武自动同步**
   - 在 **Ammu-Nation 原生店员菜单**照常给标准父枪（内置 85 把武器 / 1,255 槽位 / 2,488 部件目录）购买安装或拆除配件。
   - 拔出对应的金色/独特收藏变体（覆盖全部 130 把 Kit 武器），约 `0.5s` 内自动同步挂上父枪的非默认战术配件。
   - 在店里拆除父枪配件后，切回金武会自动卸除对应同步件并保留金武原厂自带组件。
2. **配件涂装主题匹配（`match_attachment_theme=3` 默认）**
   - 通过 Pass-4 材质后处理 Hook（`0x012102A0`），完整拷贝主枪代表区域的 `finishId`、`subPreset` 与 `matInst` Array 0..3 全覆写（含自定义 RGB/调色板与迷彩纹理），并支持 `rCount == 0` 扩容弹匣。
   - 默认模式 `3` 对枪口/消音器与弹匣全染所有非原生迷彩/贴纸区域，对瞄具/手电/握把保守匹配默认黑外壳；随时可在 `.ini` 中切换为 `0/1/2/3`。
   - 严格跳过枪身本体、光学镜片/橡胶区、原生 Pass-4 迷彩/贴纸配件与拼色枪。
3. **枪管/枪托属性叠加与三层防毁皮过滤**
   - **永不同步涂装/迷彩/雕刻**与**原厂默认件**；默认（`sync_structural=0`）仅同步战术功能件 + 竞赛扳机（`sync_trigger=1`），并通过路径 1 浮点访问器（`sync_barrel_stock_stats=1`）在不破坏原厂外观的前提下叠加父枪改装枪管/枪托的操控/精准/射程属性。
   - 如需一并同步枪管、枪托、握把、护木、弹匣井等结构升级件外观，将 `.ini` 中 `sync_structural` 改为 `1` 即可。
4. **引擎 Pass-2 额外组件保留修复**
   - 修复原版 `CWeapon::ApplyComponents` 在展开金色/独特 Kit（`trait 0x0F`）后跳过 Pass-2 外挂件的缺陷，使消音器、扩容弹匣、瞄具在外观与实射属性上同时生效。

---

## 手动安装方法

### 方式一：标准插件版（已有 VISE 用户）
1. 从 [Releases](https://github.com/54548787616/gta6-gold-weapon-customizer/releases) 下载 `gold-weapon-customizer-v3.1.0.zip`。
2. 将压缩包内的 `plugins/` 目录解压到 **Vodka Continued 根目录**：
   ```text
   <Vodka Continued 根目录>/
   └── plugins/
       ├── gold-weapon-customizer.asi
       └── gold-weapon-customizer.ini
   ```

### 方式二：带前置整合版（尚未安装 VISE 用户，开箱即用）
1. 从 [Releases](https://github.com/54548787616/gta6-gold-weapon-customizer/releases) 下载 `gold-weapon-customizer-v3.1.0-with-vise-1.3.0.zip`。
2. 直接解压到 **运行器 `.exe` 同级目录**（如 Vodka Continued 根目录、`tequila.exe` 同级目录、CNF 2.0 的 `bin\` 目录；若已有自定义 `vise.ini`，跳过覆盖即可），解压后目录结构如下：
   ```text
   <运行器根目录>/
   ├── xinput1_4.dll
   ├── vise_core.dll
   ├── vise-bundle.json
   ├── vise.ini
   ├── profiles/
   │   ├── 1.0.2.1.json
   │   └── natives.1.0.2.1.json
   └── plugins/
       ├── gold-weapon-customizer.asi
       ├── gold-weapon-customizer.ini
       └── gold-weapon-customizer-LICENSE.txt
   ```

启动游戏拔出金武后，可在 `vise.log` 看到类似记录：
```text
[INFO] [GoldWeaponCustomizer] engine Pass-2 1-byte atomic patch applied at RVA 0x1018BAE (0x84->0x23)
[INFO] [GoldWeaponCustomizer] v3.1.0 ready (Pass-2 active [3 hooks], parent_sync=1, tick=1, sync_structural=0, sync_trigger=1, stat_bs=1(1), theme=3(1), only_collectible=0, poll_ms=500, catalog=85 weapons)
[INFO] [GoldWeaponCustomizer] synced parent->gold (weapon=0x63701876 kit=0x0094BE96): desired=3 added=3/3 removed=0 (attempt=1)
```

---

## 配置文件说明（`plugins/gold-weapon-customizer.ini`）

```ini
[sync]
# 1 = 开启父枪到金武自动同步；0 = 仅保留 Pass-2 引擎补丁
enabled=1

# 0 = 仅同步战术功能件（消音器/枪口、扩容弹匣、瞄具、夜光机瞄、手电/激光、前握把、弹壳架）
# 1 = 同时同步非默认结构升级件（枪管、枪托、握把、护木、弹匣井等）
sync_structural=0

# 即使 sync_structural=0 也同步竞赛扳机（+1 操控，几乎无外观改动）
sync_trigger=1

# 保留金武原生枪管/枪托外观的同时，叠加父枪改装枪管/枪托的浮点属性（操控/精准/射程）
# （仅在 sync_structural=0 时生效；1 = 开启，0 = 关闭）
sync_barrel_stock_stats=1

# 同步附件涂装以匹配金武主导涂装（自动跳过枪身本体、镜片/橡胶、原生 Pass-4 迷彩与拼色枪）：
#   0 = 关闭（纯原生引擎继承）
#   1 = 仅默认黑枪口/消音器与弹匣外壳
#   2 = 增加默认黑瞄具、手电/激光与前握把外壳（保守模式）
#   3 = 枪口/消音器与弹匣全染非迷彩区域，瞄具/手电/握把保持模式 2 保守黑壳（默认）
match_attachment_theme=3

# 0 = 对全部 Kit/独特武器生效（覆盖全部 130 把收藏/独特武器）
# 1 = 仅对带有 TAG_COLLECTIBLE_WEAPON (0x3AA8CD12) 标签的武器生效
only_collectible_tag=0

# 持握金武时的同步轮询间隔（毫秒，范围 200..5000）
poll_ms=500

# 详细诊断日志输出到 vise.log（0 = 仅输出简洁同步记录，1 = 详细调试日志）
verbose_log=0
```

---

## 从源码一键编译

需要 **Windows x64 + MSVC（Visual Studio 2022 / Build Tools，C++20）**：

```powershell
git clone https://github.com/54548787616/gta6-gold-weapon-customizer.git
cd gta6-gold-weapon-customizer
.\build.bat
```

编译参数为 `/O2 /EHsc /std:c++20 /W4 /WX /MD`，编译后自动校验 `vise_plugin_init` 与 `vise_plugin_shutdown` 导出函数。

---

## 致谢与开源协议

- **VISE (Vice Improved Script Engine) v1.3.0** — 公共 C ABI（`include/vise.h`）与核心运行时框架（带前置整合包中随附的 `xinput1_4.dll`、`vise_core.dll`、`vise-bundle.json` 与 `profiles/` 版权归 VISE 原作者所有）
- **Kerosene (MIT)** — `include/weapon_sync_catalog.inc` 武器槽位与配件元数据提取自 Kerosene 1.0.2.1 开源目录（仅保留 Hash/Flag/Slot/Kind 同步元数据）
- 本插件源码基于 **MIT License** 开源，详见 [LICENSE](LICENSE)。
