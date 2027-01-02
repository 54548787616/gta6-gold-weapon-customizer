# Gold Weapon Customizer v3.1.0 (GTA VI)

[简体中文](README.md) | **English**

> Automatically syncs non-default tactical attachments, barrel/stock float stats, and weapon theme finishes/camo overrides from your standard parent weapons onto their Golden / Unique collectible variants while preserving unique skins and native camo attachments — **zero hotkeys, zero custom UI, zero shop hooks**.

---

## What's New in v3.1.0

- **Attachment Theme & Camo Sync (`match_attachment_theme=3` default; switchable `0/1/2/3`)**:
  - Copies the dominant body region's `finishId`, `subPreset`, and complete `matInst` Array 0..3 material overrides (including custom RGB/palette hashes and camo texture/layer parameters).
  - Supports unnamed-region (`rCount == 0`) attachments such as AK / MP5 extended magazines (`pk=0xEB920A0A`).
  - **`mode=3` (default)**: Full repaint for all non-native-camoed, non-lens muzzle/suppressor & magazine regions (bypassing the default-black allowlist), while optics, lights/lasers, and foregrips keep conservative default-black outer-shell matching (`mode=2`).
  - Strictly protects weapon body geometry, optic lenses/rubber trims, native Pass-4 camo/decal attachments (e.g. red/black AK suppressor & optic, FAL flag-decal magazine), and skips multi-tone / non-dominant kits (e.g. blue shotgun).
- **Barrel/Stock Float Stat Overlay & Competition Trigger Sync (`sync_barrel_stock_stats=1`, `sync_trigger=1`)**:
  - Preserves native Golden/Unique barrel & stock visuals while applying your parent weapon's modified barrel/stock float stats (Handling, Accuracy, Range) via Path 1 (`0x05334830`), plus optional Competition Trigger sync.

---

## Release Packages (Choose One)

Two packages are available in [Releases (v3.1.0)](https://github.com/54548787616/gta6-gold-weapon-customizer/releases/tag/v3.1.0):

| Package | Who Should Use It | Contents | Notes |
| :--- | :--- | :--- | :--- |
| **`gold-weapon-customizer-v3.1.0.zip`**<br>(Plugin-Only) | Users who **already have VISE (ABI 1.6+)** installed | `plugins/gold-weapon-customizer.asi`<br>`plugins/gold-weapon-customizer.ini` | Lightweight plugin-only archive; never touches your existing VISE or `vise.ini` |
| **`gold-weapon-customizer-v3.1.0-with-vise-1.3.0.zip`**<br>(**Bundled w/ VISE 1.3.0 Core — All-in-One**) | Users on a clean Windows runner **without VISE** (e.g. Vodka Continued, Tequila, CNF 2.0, WingVIn, Larp, Vesper; excluding Coroq/Kelvaroq) | Minimal **VISE v1.3.0 core prerequisite**:<br>`xinput1_4.dll`, `vise_core.dll`, `vise-bundle.json`, `vise.ini`, `profiles/1.0.2.1.json`, `profiles/natives.1.0.2.1.json`<br>+<br>`plugins/gold-weapon-customizer.asi`<br>`plugins/gold-weapon-customizer.ini` | Drop-in ready beside your runner `.exe` (for Tequila, next to `tequila.exe`, not inside `native\`; for CNF 2.0, inside `bin\` next to `cnf.exe`); excludes unrelated optional plugins (`vise-menu.asi` / `vise-mnk.asi`) and does **not** overwrite root `README.md`/`LICENSE` |

> **Note**: If you already use VISE with a customized `vise.ini`, prefer the **Plugin-Only** archive (or skip overwriting `vise.ini` if using the bundled archive).

---

## Prerequisites (Required)

| Type | Name | Requirement / Verified Build | Notes |
| :--- | :--- | :--- | :--- |
| **Required** | **VISE-compatible GTA VI Launcher / Runner** | Windows x64 (e.g. **Vodka Continued**, **Tequila**, etc.) | Launcher-agnostic plugin; see supported launcher list below |
| **Required** | **VISE (Vice Improved Script Engine)** | **ABI 1.6+** (bundles **`v1.3.0`**, compatible with `v1.2.5+`) | Loads `plugins/*.asi`, provides tick loop and hook manager (**`v1.3.0` included in the bundled release**) |
| **Game Build** | **GTA VI (Xbox Build)** | **`v1.0.2.1`** (`game_scarlett_master.exe`, COFF Timestamp `0x6AF783D4`) | Strict RVA/signature verification; stays safely inert on mismatched builds |

### Compatible Launchers & Runners (via [VISE](https://github.com/letilav0/VISE))
This plugin depends only on **VISE C ABI 1.6+** and the **GTA VI `1.0.2.1` image** (no hardcoded launcher name or private launcher API), so it works across Windows x64 launchers/runners supported by VISE:
- **Built-in 1-click VISE managers**: **VODKA** (`0.7.0+` / **Vodka Continued** / VODKA RDNA), **Tequila / Tequila Launcher** (place in `plugins/` next to `tequila.exe`, **not** inside `native\`), **Ignition (`1.3.11+`)**.
- **Other VISE auto-detected launchers**: **AmericasLauncher**, **XSEmu**, **VILauncher**, **ViceLauncher**, **MiniXS Launcher**, **LARP Launcher**.
- **Compatible Windows runners**: **CNF 2.0** (`bin\cnf.exe`, requires VISE `v1.3.0+`, included in the bundle), **WingVIn** (requires VISE `v1.3.0+`), `Larp` / `LarpCity` / `CNF-Larp`, `LARPSLOP`, `ReVIctory`, `VIctory`, `Vesper`, `Aura`, `DILIH`, `Jaxe`, `Sousa`, `MiniXS`, `Foxhound`, `Darner`, `OceanDrive`, `Anachronic`, etc., plus Linux **PengVIn (Proton / Wine mode)**.
- **Special notes**:
  - **Coroq (`v1.5.1+`) / Kelvaroq**: Ignore `xinput1_4.dll`; install VISE using the official `VISE-Kelvaroq` package first, then drop the **Plugin-Only** archive (`gold-weapon-customizer-v3.1.0.zip`) into `plugins/`.
  - **Not directly supported**: ViceHook/Kerosene-only setups without VISE (switch to VISE to run both); native Linux ELF runners (`xmem` / native `PengVIn` `.so` loader).

### Compatibility
- **Zero shop hook overlap**: Uses only **3 engine hooks** (`0x01019110` Pass-2 retention, `0x05334830` float stat overlay, `0x012102A0` Pass-4 material theme sync) and **1 atomic byte patch** (`0x01018BAE: 0x84 -> 0x23`).
- **Verified compatible with** (no RVA hook conflicts):
  - `special-weapons-buyable.asi`
  - `home-makeup-1.3.2.asi`
  - VISE native & Luau plugins/scripts
- **Save-safe**: Read-only native inventory queries; never modifies shop scripts or save files.

---

## For AI Agents (Direct Executable Commands)

> **Execution constraints for automated agents**:
> - Set `$GameDir` to the user's **runner root directory** (containing `vodka-continued.exe`, `vodka.exe`, `tequila.exe`, `cnf.exe`, `larp.exe`, `vesper.exe`, etc.; for Tequila, next to `tequila.exe`, not inside `native\`; for CNF 2.0, the `bin\` folder).
> - Ensure the game/runner process is **not running** before writing `.asi` / `.dll` files.
> - Use **2A (Plugin-Only)** if VISE is already present; use **2B (Bundled w/ VISE 1.3.0)** if VISE is missing (for Coroq/Kelvaroq, install official `VISE-Kelvaroq` first, then run 2A). Never overwrite an existing user `vise.ini`.

### 1. Pre-flight Environment Check (Auto-Detects Package Choice)

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"  # Replace with target runner root (Vodka Continued / Tequila / CNF 2.0 bin / etc.)
$ErrorActionPreference = "Stop"

if (Get-Process -Name "vodka-continued","vodka","tequila","cnf","larp","vesper","revictory","victory" -ErrorAction SilentlyContinue) {
  throw "PREFLIGHT_FAIL: Game runner is currently running. Close the game before installing."
}
$RunnerExe = @("vodka-continued.exe","vodka.exe","tequila.exe","cnf.exe","larp.exe","vesper.exe","revictory.exe","victory.exe","aura.exe") |
  Where-Object { Test-Path (Join-Path $GameDir $_) } | Select-Object -First 1
if (-not $RunnerExe) {
  throw "PREFLIGHT_FAIL: No recognized GTA VI runner .exe found in '$GameDir'. Verify the runner root path."
}
$HasVise = (Test-Path (Join-Path $GameDir "vise_core.dll")) -and (Test-Path (Join-Path $GameDir "xinput1_4.dll"))
if ($HasVise) {
  Write-Output "PREFLIGHT_OK ($RunnerExe): VISE_PRESENT -> Run 2A (Plugin-Only)"
} else {
  Write-Output "PREFLIGHT_OK ($RunnerExe): VISE_MISSING -> Run 2B (Bundled with VISE 1.3.0)"
}
```

### 2A. One-Shot Install: Plugin-Only (Existing VISE Users)

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"  # Replace with target Vodka Continued directory
$ErrorActionPreference = "Stop"

$Version        = "v3.1.0"
$ZipUrl         = "https://github.com/54548787616/gta6-gold-weapon-customizer/releases/download/$Version/gold-weapon-customizer-$Version.zip"
$ExpectedZipSha = "BAD87EBDFAA950C63BBCCE257EE253F8BEF0A1AACA2B4F7179EF62824C971655"
$ExpectedAsiSha = "EB00A5957C12070D93A79E0CD4058F8817091ADCA2DC40B30311572A5858AD30"

if (Get-Process -Name "vodka-continued" -ErrorAction SilentlyContinue) {
  throw "ABORT: Close vodka-continued before deploying .asi plugins."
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
  Write-Output "INSTALL_OK (STANDARD): Gold Weapon Customizer $Version deployed and verified ($DeployedAsiSha)"
} finally {
  Remove-Item -Recurse -Force $WorkDir -ErrorAction SilentlyContinue
}
```

### 2B. One-Shot Install: Bundled with VISE 1.3.0 Core (Preserves Existing `vise.ini`)

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"  # Replace with target runner directory (Vodka Continued / Tequila / CNF 2.0 bin)
$ErrorActionPreference = "Stop"

$Version         = "v3.1.0"
$ZipUrl          = "https://github.com/54548787616/gta6-gold-weapon-customizer/releases/download/$Version/gold-weapon-customizer-$Version-with-vise-1.3.0.zip"
$ExpectedZipSha  = "2A397507C47E4B5CA9802ADF3102AB6FC0376DCF48719BF9CC8BB6F4600F4CE8"
$ExpectedAsiSha  = "EB00A5957C12070D93A79E0CD4058F8817091ADCA2DC40B30311572A5858AD30"
$ExpectedViseSha = "1A6CC47E76387A14FE4A33867BC89D5B8653FBDFBAA1A0FED56B99E03D33BD12"

if (Get-Process -Name "vodka-continued","vodka","tequila","cnf","larp","vesper","revictory","victory" -ErrorAction SilentlyContinue) {
  throw "ABORT: Close the game runner before deploying VISE / .asi files."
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

  # Preserve existing vise.ini if present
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
  Write-Output "INSTALL_OK (WITH_VISE_1.3.0): VISE 1.3.0 core and Gold Weapon Customizer $Version deployed and verified"
} finally {
  Remove-Item -Recurse -Force $WorkDir -ErrorAction SilentlyContinue
}
```

### 3. Optional: Switch Attachment Theme Mode (`0/1/2/3`) or Structural Sync

```powershell
$IniPath = "E:\GTA6_Launchers\vodka-continued\plugins\gold-weapon-customizer.ini"
# Example: switch to conservative default-black shells (2), or back to full muzzle/mag repaint (3):
(Get-Content $IniPath -Raw) -replace '(?m)^match_attachment_theme=\d+', 'match_attachment_theme=2' | Set-Content -Path $IniPath -NoNewline -Encoding ascii
Select-String -Path $IniPath -Pattern '^(match_attachment_theme|sync_structural)='
```

### 4. Post-Launch Verification via `vise.log`

Run after the user launches the game and equips a Golden/Unique weapon whose standard parent has non-default attachments:

```powershell
$LogPath = "E:\GTA6_Launchers\vodka-continued\vise.log"
$Lines = Select-String -Path $LogPath -Pattern "GoldWeaponCustomizer" | ForEach-Object { $_.Line }
$Lines
if (-not ($Lines -match "v3\.1\.0 ready")) { throw "VERIFY_FAIL: v3.1.0 ready line not found in vise.log" }
if ($Lines -match "\[ERROR\]") { throw "VERIFY_FAIL: Error detected for GoldWeaponCustomizer in vise.log" }
Write-Output "VERIFY_OK: Plugin active with zero errors"
```

### 5. Clean Uninstall (Plugin Only, Keeps VISE Intact)

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"
if (Get-Process -Name "vodka-continued" -ErrorAction SilentlyContinue) {
  throw "ABORT: Close vodka-continued before uninstalling."
}
Remove-Item -Force -ErrorAction SilentlyContinue `
  (Join-Path $GameDir "plugins\gold-weapon-customizer.asi"), `
  (Join-Path $GameDir "plugins\gold-weapon-customizer.ini"), `
  (Join-Path $GameDir "plugins\gold-weapon-customizer-LICENSE.txt")
Write-Output "UNINSTALL_OK"
```

---

## Features

1. **Background Parent-to-Gold Attachment Auto-Sync**
   - Customize your standard parent weapons at **Ammu-Nation** as usual (covers **85 weapons / 1,255 slots / 2,488 parts**).
   - Draw any Golden/Unique collectible variant (all 130 Kit weapons), and non-default tactical attachments sync automatically within ~`0.5s`.
   - Unequipping attachments from the parent weapon at Ammu-Nation automatically removes the corresponding synced attachments from the Golden/Unique variant while leaving native Kit built-ins untouched.
2. **Attachment Theme & Camo Sync (`match_attachment_theme=3` default)**
   - Hooks Pass-4 material resolution (`0x012102A0`) to replay the dominant body region's `finishId`, `subPreset`, and full `matInst` Array 0..3 overrides (RGB/palette & camo textures), including `rCount == 0` extended magazines.
   - Default mode `3` repaints all non-camoed muzzle/suppressor & magazine regions while keeping optics/lights/foregrips on conservative default-black shells (`mode=2`). Switchable between `0/1/2/3` in `.ini`.
   - Strictly skips weapon body parts, optic lenses/rubber trims, native Pass-4 camo/decal attachments, and multi-tone kits.
3. **Barrel/Stock Float Stat Overlay & Three-Layer Skin Protection**
   - Never syncs finishes/paints/camos/engravings or stock/default parts; by default (`sync_structural=0`), syncs tactical slots + Competition Trigger (`sync_trigger=1`) and overlays modified parent barrel/stock float stats (`sync_barrel_stock_stats=1`) without altering native barrel/stock geometry.
   - Set `sync_structural=1` in `.ini` to also sync non-default structural upgrades (barrels, stocks, grips, handguards, magwells, etc.).
4. **Engine Pass-2 Component Fix**
   - Fixes `CWeapon::ApplyComponents` skipping Pass-2 extra components after expanding a Golden/Unique Kit (`trait 0x0F`), ensuring synced attachments apply both visually and functionally.

---

## Manual Installation

### Option 1: Plugin-Only (Existing VISE Users)
1. Download `gold-weapon-customizer-v3.1.0.zip` from [Releases](https://github.com/54548787616/gta6-gold-weapon-customizer/releases).
2. Extract `plugins/` into your **Vodka Continued** root folder:
   ```text
   <Vodka Continued Root>/
   └── plugins/
       ├── gold-weapon-customizer.asi
       └── gold-weapon-customizer.ini
   ```

### Option 2: Bundled with VISE 1.3.0 Core (All-in-One)
1. Download `gold-weapon-customizer-v3.1.0-with-vise-1.3.0.zip` from [Releases](https://github.com/54548787616/gta6-gold-weapon-customizer/releases).
2. Extract directly into your **runner root folder** (e.g. Vodka Continued root, beside `tequila.exe`, or CNF 2.0 `bin\`; skip overwriting `vise.ini` if you already customized it):
   ```text
   <Runner Root>/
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

Expected `vise.log` output after launching the game and drawing a Golden/Unique weapon:
```text
[INFO] [GoldWeaponCustomizer] engine Pass-2 1-byte atomic patch applied at RVA 0x1018BAE (0x84->0x23)
[INFO] [GoldWeaponCustomizer] v3.1.0 ready (Pass-2 active [3 hooks], parent_sync=1, tick=1, sync_structural=0, sync_trigger=1, stat_bs=1(1), theme=3(1), only_collectible=0, poll_ms=500, catalog=85 weapons)
[INFO] [GoldWeaponCustomizer] synced parent->gold (weapon=0x63701876 kit=0x0094BE96): desired=3 added=3/3 removed=0 (attempt=1)
```

---

## Configuration (`plugins/gold-weapon-customizer.ini`)

```ini
[sync]
# Enable parent-to-gold attachment auto-sync (1 = on, 0 = Pass-2 engine fix only)
enabled=1

# 0 = sync tactical attachments only (optics, muzzles/suppressors, magazines,
#     lights/lasers, foregrips, shell holders, aftermarket iron sights)
# 1 = also sync non-default structural upgrades (barrels, stocks, grips,
#     handguards, forends, magwells, etc.)
sync_structural=0

# Sync Competition Trigger (+1 Handling, near-zero visual change) even when
# sync_structural=0 (1 = on, 0 = off)
sync_trigger=1

# Keep native golden Barrel/Stock visuals while applying your parent weapon's
# modified Barrel/Stock float stats (Handling, Accuracy, Range) via Path 1
# (only active when sync_structural=0; 1 = on, 0 = off)
sync_barrel_stock_stats=1

# Repaint synced attachments to match the gold weapon's dominant native finish
# (strictly skips weapon body, lenses/rubber, native Pass-4 camo overrides, and
# multi-tone kits):
#   0 = off (pure native engine region inheritance)
#   1 = default-black muzzle/suppressor & magazine shells only
#   2 = also default-black optic, light/laser & foregrip outer housings
#   3 = full repaint for all non-camoed muzzle/suppressor & magazine regions
#       (bypasses default-black allowlist), while optics/lights/foregrips keep mode 2
match_attachment_theme=3

# 0 = sync all Kit/Unique weapons (all 130 collectible golden weapons)
# 1 = restrict strictly to items with TAG_COLLECTIBLE_WEAPON (0x3AA8CD12)
only_collectible_tag=0

# Polling interval in milliseconds while holding a golden weapon (200..5000)
poll_ms=500

# Verbose diagnostic logging to vise.log (0 = concise sync logs only, 1 = verbose)
verbose_log=0
```

---

## Building from Source

Requires **Windows x64 + MSVC (Visual Studio 2022 / Build Tools, C++20)**:

```powershell
git clone https://github.com/54548787616/gta6-gold-weapon-customizer.git
cd gta6-gold-weapon-customizer
.\build.bat
```

Compiled with `/O2 /EHsc /std:c++20 /W4 /WX /MD` and automatically verifies `vise_plugin_init` and `vise_plugin_shutdown` exports.

---

## Credits & License

- **VISE (Vice Improved Script Engine) v1.3.0** — Public C ABI (`include/vise.h`) and core runtime (`xinput1_4.dll`, `vise_core.dll`, `vise-bundle.json`, and `profiles/` bundled in the all-in-one archive remain the work of the VISE authors).
- **Kerosene (MIT)** — `include/weapon_sync_catalog.inc` metadata extracted from Kerosene's 1.0.2.1 weapon catalog (hash/flag/slot/kind metadata only).
- Plugin source code is licensed under the **MIT License** — see [LICENSE](LICENSE).
