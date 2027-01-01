# Gold Weapon Customizer v3.0.2 (GTA VI 金武配件自动同步插件)

**简体中文** | [English](README.en.md)

> 让 GTA VI 金色/独特收藏武器自动同步标准父枪的非默认战术配件，完整保留独特涂装与外观，**零热键、零自绘菜单、零商店 Hook**。

---

## Release 发行包版本说明（二选一）

我们在 [Releases (v3.0.2)](https://github.com/54548787616/gta6-gold-weapon-customizer/releases/tag/v3.0.2) 提供两个发行包，按你的环境按需下载即可：

| 发行包 | 适用人群 | 包含内容 | 说明 |
| :--- | :--- | :--- | :--- |
| **`gold-weapon-customizer-v3.0.2.zip`**<br>（标准插件版） | **已安装 VISE（ABI 1.6+）** 的玩家 | `plugins/gold-weapon-customizer.asi`<br>`plugins/gold-weapon-customizer.ini` | 轻量纯插件包，绝不触碰你现有的 VISE 与 `vise.ini` |
| **`gold-weapon-customizer-v3.0.2-with-vise-1.2.5.zip`**<br>（**带前置整合版 / 开箱即用**） | **尚未安装 VISE**，只有纯净 Vodka Continued 的玩家 | 内置 **VISE v1.2.5 最小核心前置**：<br>`xinput1_4.dll`、`vise_core.dll`、`vise-bundle.json`、`vise.ini`、`profiles/1.0.2.1*.json`、`profiles/natives.1.0.2.1.json`<br>+<br>`plugins/gold-weapon-customizer.asi`<br>`plugins/gold-weapon-customizer.ini` | 解压到 Vodka Continued 根目录即开箱即用；**不含** `vise-menu.asi` / `vise-mnk.asi` 等无关附加组件，也**不覆盖** Vodka Continued 根目录的 `README.md`/`LICENSE` |

> **提示**：如果你已经安装过 VISE 且自定义过 `vise.ini`，请直接下载**标准插件版**；若使用**带前置整合版**覆盖已有 VISE 目录，请先备份或保留你原有的 `vise.ini`。

---

## 前置模组与运行环境（必需）

| 类别 | 名称 | 版本要求 / 实测版本 | 说明 |
| :--- | :--- | :--- | :--- |
| **必需前置** | **Vodka Continued** | 支持 VISE 插件体系的构建 | GTA VI 运行与插件宿主根目录 |
| **必需前置** | **VISE (Vice Improved Script Engine)** | **ABI 1.6+**（实测验证 `v1.2.5`） | 提供 `plugins/*.asi` 加载器、Tick 调度与 Hook 框架（**带前置整合版已内置**） |
| **游戏本体** | **GTA VI (Xbox Build)** | **`v1.0.2.1`**（`game_scarlett_master.exe`，COFF Timestamp `0x6AF783D4`） | 内置 RVA 与特征码严格校验，版本不匹配时自动安全休眠 |

### 兼容性说明
- **零商店 Hook 冲突**：全插件仅注册 **1 个引擎 Hook**（`0x01019110`）与 **1 字节 Pass-2 原子补丁**（`0x01018BAE: 0x84 -> 0x23`）。
- **已验证与以下常见模组完全兼容**（无 RVA Hook 重叠）：
  - `special-weapons-buyable.asi`（商店直接购买特殊/收藏武器）
  - `home-makeup-1.3.2.asi`
  - 常见 VISE 原生插件与 Luau 脚本
- **存档安全**：全程只读原生 Inventory API，不修改枪店脚本与存档结构。

---

## AI Agent 直接执行命令（安装 / 配置 / 验收 / 卸载）

> **给 AI Agent 的执行约束**：
> - 将 `$GameDir` 替换为用户的 **Vodka Continued 根目录**（其下包含 `vodka-continued.exe`）。
> - 覆盖 `.asi` / `.dll` 前，必须确认 `vodka-continued.exe` 进程已退出。
> - 如果目标目录已存在 `vise.ini` 与 `vise_core.dll`，优先使用 **2A（标准插件版）**，绝不覆盖用户原有 `vise.ini`；如果未安装 VISE，使用 **2B（带 VISE 1.2.5 前置整合版）**。

### 1. 前置环境自动检测（自动判定应选标准版还是带前置整合版）

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"  # 替换为实际的 Vodka Continued 根目录
$ErrorActionPreference = "Stop"

if (Get-Process -Name "vodka-continued" -ErrorAction SilentlyContinue) {
  throw "PREFLIGHT_FAIL: vodka-continued 正在运行，请先关闭游戏再部署。"
}
if (-not (Test-Path (Join-Path $GameDir "vodka-continued.exe"))) {
  throw "PREFLIGHT_FAIL: 未在 '$GameDir' 找到 vodka-continued.exe，请核对 Vodka Continued 根目录。"
}
$HasVise = (Test-Path (Join-Path $GameDir "vise_core.dll")) -and (Test-Path (Join-Path $GameDir "xinput1_4.dll"))
if ($HasVise) {
  Write-Output "PREFLIGHT_OK: VISE_PRESENT -> 请执行 2A（标准插件版）"
} else {
  Write-Output "PREFLIGHT_OK: VISE_MISSING -> 请执行 2B（带 VISE 1.2.5 前置整合版）"
}
```

### 2A. 一键安装「标准插件版」（已有 VISE 用户）

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"  # 替换为实际的 Vodka Continued 根目录
$ErrorActionPreference = "Stop"

$Version        = "v3.0.2"
$ZipUrl         = "https://github.com/54548787616/gta6-gold-weapon-customizer/releases/download/$Version/gold-weapon-customizer-$Version.zip"
$ExpectedZipSha = "AEB8EAF3408F906CCF386926FF537C1F75A10EB2549325CC48E72B72BEA7861F"
$ExpectedAsiSha = "6F45DEAD79C532F2B07BD828E1046CB184A31F00D23B3DBBB820CD648715C3C0"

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

### 2B. 一键安装「带 VISE 1.2.5 前置整合版」（未装 VISE 用户，自动保护已有 `vise.ini`）

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"  # 替换为实际的 Vodka Continued 根目录
$ErrorActionPreference = "Stop"

$Version         = "v3.0.2"
$ZipUrl          = "https://github.com/54548787616/gta6-gold-weapon-customizer/releases/download/$Version/gold-weapon-customizer-$Version-with-vise-1.2.5.zip"
$ExpectedZipSha  = "73912ADB2D3A4F1913BECCDACFCCDC7BAC26F2FC8A5A13B124F0B9CF89D2FC0A"
$ExpectedAsiSha  = "6F45DEAD79C532F2B07BD828E1046CB184A31F00D23B3DBBB820CD648715C3C0"
$ExpectedViseSha = "EBC290B36971D0106639911D39044F9E478DDEE5D05D3FF5A424353C084DD845"

if (Get-Process -Name "vodka-continued" -ErrorAction SilentlyContinue) {
  throw "ABORT: 请先关闭 vodka-continued 游戏进程。"
}

$WorkDir = Join-Path $GameDir "_gwc_bundle_tmp"
$ZipPath = Join-Path $WorkDir "gold-weapon-customizer-$Version-with-vise-1.2.5.zip"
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
  Write-Output "INSTALL_OK (WITH_VISE_1.2.5): VISE 1.2.5 核心前置与 Gold Weapon Customizer $Version 已完成部署并校验通过"
} finally {
  Remove-Item -Recurse -Force $WorkDir -ErrorAction SilentlyContinue
}
```

### 3. 可选：一键开启结构件同步（`sync_structural=1`）

```powershell
$IniPath = "E:\GTA6_Launchers\vodka-continued\plugins\gold-weapon-customizer.ini"
(Get-Content $IniPath -Raw) -replace '(?m)^sync_structural=\d+', 'sync_structural=1' | Set-Content -Path $IniPath -NoNewline -Encoding ascii
Select-String -Path $IniPath -Pattern '^sync_structural='
```

### 4. 启动游戏后日志验收（`vise.log`）

用户启动游戏并拔出一把已改装过父枪的金武后执行：

```powershell
$LogPath = "E:\GTA6_Launchers\vodka-continued\vise.log"
$Lines = Select-String -Path $LogPath -Pattern "GoldWeaponCustomizer" | ForEach-Object { $_.Line }
$Lines
if (-not ($Lines -match "v3\.0\.2 ready")) { throw "VERIFY_FAIL: vise.log 中未检测到 v3.0.2 ready" }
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
   - 在 **Ammu-Nation 原生店员菜单**照常给标准父枪（如 *Duke 1922*、*Moreland 850*，内置 85 把武器 / 1,255 槽位 / 2,488 部件目录）购买安装或拆除配件。
   - 拔出对应的金色/独特收藏变体（如 *The Silver 1922*、*Gutterball Moreland 850* 等），约 `0.5s` 内自动同步挂上父枪的非默认战术配件。
   - 在店里拆除父枪配件后，切回金武会自动卸除对应同步件并保留金武原厂自带组件。
2. **三层防毁皮过滤（完整保留独特外观）**
   - **永不同步涂装/迷彩/雕刻**：自动过滤所有 `finish != 0` 与雕刻槽位，绝不破坏金武皮肤材质。
   - **永不同步原厂默认件**：自动过滤原厂默认组件（`flags & 1`），仅同步玩家加装的非默认件。
   - **战术件与结构件分离**：默认（`sync_structural=0`）仅同步战术功能槽位：
     - 瞄具（Optic）、枪口/消音器（Muzzle / Suppressor）、扩容弹匣（Magazine）、战术手电/激光（Light / Laser）、前握把（Foregrip）、改装夜光/机械瞄具（Iron Sights）、弹壳架（Shell Holder）。
   - 如需一并同步枪管、枪托、握把、护木、扳机、弹匣井等结构升级件，将 `.ini` 中 `sync_structural` 改为 `1` 即可。
3. **引擎 Pass-2 额外组件保留修复**
   - 修复原版 `CWeapon::ApplyComponents` 在展开金色/独特 Kit（`trait 0x0F`）后跳过 Pass-2 外挂件的缺陷，使消音器、扩容弹匣、瞄具在外观与实射属性上同时生效。

---

## 手动安装方法

### 方式一：标准插件版（已有 VISE 用户）
1. 从 [Releases](https://github.com/54548787616/gta6-gold-weapon-customizer/releases) 下载 `gold-weapon-customizer-v3.0.2.zip`。
2. 将压缩包内的 `plugins/` 目录解压到 **Vodka Continued 根目录**：
   ```text
   <Vodka Continued 根目录>/
   └── plugins/
       ├── gold-weapon-customizer.asi
       └── gold-weapon-customizer.ini
   ```

### 方式二：带前置整合版（尚未安装 VISE 用户，开箱即用）
1. 从 [Releases](https://github.com/54548787616/gta6-gold-weapon-customizer/releases) 下载 `gold-weapon-customizer-v3.0.2-with-vise-1.2.5.zip`。
2. 直接解压到 **Vodka Continued 根目录**（若你已有自定义 `vise.ini`，跳过覆盖 `vise.ini` 即可），解压后目录结构如下：
   ```text
   <Vodka Continued 根目录>/
   ├── xinput1_4.dll
   ├── vise_core.dll
   ├── vise-bundle.json
   ├── vise.ini
   ├── profiles/
   │   ├── 1.0.2.1.json
   │   ├── 1.0.2.1-tifa.json
   │   └── natives.1.0.2.1.json
   └── plugins/
       ├── gold-weapon-customizer.asi
       ├── gold-weapon-customizer.ini
       └── gold-weapon-customizer-LICENSE.txt
   ```

启动游戏拔出金武后，可在 `vise.log` 看到类似记录：
```text
[INFO] [GoldWeaponCustomizer] engine Pass-2 1-byte atomic patch applied at RVA 0x1018BAE (0x84->0x23)
[INFO] [GoldWeaponCustomizer] v3.0.2 ready (Pass-2 active [1 hook], parent_sync=1, tick=1, sync_structural=0, only_collectible=0, poll_ms=500, catalog=85 weapons)
[INFO] [GoldWeaponCustomizer] synced parent->gold (weapon=0x63701876 kit=0x0094BE96): desired=3 added=3/3 removed=0 (attempt=1)
```

---

## 配置文件说明（`plugins/gold-weapon-customizer.ini`）

```ini
[sync]
# 1 = 开启父枪到金武自动同步；0 = 仅保留 Pass-2 引擎补丁
enabled=1

# 0 = 仅同步战术功能件（消音器/枪口、扩容弹匣、瞄具、夜光机瞄、手电/激光、前握把、弹壳架）
# 1 = 同时同步非默认结构升级件（枪管、枪托、握把、护木、扳机、弹匣井等）
sync_structural=0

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

- **VISE (Vice Improved Script Engine) v1.2.5** — 公共 C ABI（`include/vise.h`）与核心运行时框架（带前置整合包中随附的 `xinput1_4.dll`、`vise_core.dll`、`vise-bundle.json` 与 `profiles/` 版权归 VISE 原作者所有）
- **Kerosene (MIT)** — `include/weapon_sync_catalog.inc` 武器槽位与配件元数据提取自 Kerosene 1.0.2.1 开源目录（仅保留 Hash/Flag/Slot/Kind 同步元数据）
- 本插件源码基于 **MIT License** 开源，详见 [LICENSE](LICENSE)。
