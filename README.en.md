# Gold Weapon Customizer v3.0.2 (GTA VI)

[简体中文](README.md) | **English**

> Automatically syncs non-default tactical attachments from your standard parent weapons onto their Golden / Unique collectible variants while preserving unique skins and geometry — **zero hotkeys, zero custom UI, zero shop hooks**.

---

## Release Packages (Choose One)

Two packages are available in [Releases (v3.0.2)](https://github.com/54548787616/gta6-gold-weapon-customizer/releases/tag/v3.0.2):

| Package | Who Should Use It | Contents | Notes |
| :--- | :--- | :--- | :--- |
| **`gold-weapon-customizer-v3.0.2.zip`**<br>(Plugin-Only) | Users who **already have VISE (ABI 1.6+)** installed | `plugins/gold-weapon-customizer.asi`<br>`plugins/gold-weapon-customizer.ini` | Lightweight plugin-only archive; never touches your existing VISE or `vise.ini` |
| **`gold-weapon-customizer-v3.0.2-with-vise-1.2.5.zip`**<br>(**Bundled w/ VISE 1.2.5 Core — All-in-One**) | Users on a clean **Vodka Continued** install **without VISE** | Minimal **VISE v1.2.5 core prerequisite**:<br>`xinput1_4.dll`, `vise_core.dll`, `vise-bundle.json`, `vise.ini`, `profiles/1.0.2.1*.json`, `profiles/natives.1.0.2.1.json`<br>+<br>`plugins/gold-weapon-customizer.asi`<br>`plugins/gold-weapon-customizer.ini` | Drop-in ready for a clean Vodka Continued root; excludes unrelated optional plugins (`vise-menu.asi` / `vise-mnk.asi`) and does **not** overwrite Vodka Continued's root `README.md`/`LICENSE` |

> **Note**: If you already use VISE with a customized `vise.ini`, prefer the **Plugin-Only** archive (or skip overwriting `vise.ini` if using the bundled archive).

---

## Prerequisites (Required)

| Type | Name | Requirement / Verified Build | Notes |
| :--- | :--- | :--- | :--- |
| **Required** | **Vodka Continued** | VISE-enabled launcher/runtime | GTA VI runtime and plugin host directory |
| **Required** | **VISE (Vice Improved Script Engine)** | **ABI 1.6+** (verified on `v1.2.5`) | Loads `plugins/*.asi`, provides tick loop and hook manager (**included in the bundled release**) |
| **Game Build** | **GTA VI (Xbox Build)** | **`v1.0.2.1`** (`game_scarlett_master.exe`, COFF Timestamp `0x6AF783D4`) | Strict RVA/signature verification; stays safely inert on mismatched builds |

### Compatibility
- **Zero shop hook overlap**: Uses only **1 engine hook** (`0x01019110`) and **1 atomic byte patch** (`0x01018BAE: 0x84 -> 0x23`).
- **Verified compatible with** (no RVA hook conflicts):
  - `special-weapons-buyable.asi`
  - `home-makeup-1.3.2.asi`
  - VISE native & Luau plugins/scripts
- **Save-safe**: Read-only native inventory queries; never modifies shop scripts or save files.

---

## For AI Agents (Direct Executable Commands)

> **Execution constraints for automated agents**:
> - Set `$GameDir` to the user's **Vodka Continued** root directory (must contain `vodka-continued.exe`).
> - Ensure `vodka-continued.exe` is **not running** before writing `.asi` / `.dll` files.
> - Use **2A (Plugin-Only)** if VISE is already present; use **2B (Bundled w/ VISE 1.2.5)** if VISE is missing. Never overwrite an existing user `vise.ini`.

### 1. Pre-flight Environment Check (Auto-Detects Package Choice)

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"  # Replace with target Vodka Continued directory
$ErrorActionPreference = "Stop"

if (Get-Process -Name "vodka-continued" -ErrorAction SilentlyContinue) {
  throw "PREFLIGHT_FAIL: vodka-continued is currently running. Close the game before installing."
}
if (-not (Test-Path (Join-Path $GameDir "vodka-continued.exe"))) {
  throw "PREFLIGHT_FAIL: vodka-continued.exe not found in '$GameDir'. Verify the Vodka Continued root path."
}
$HasVise = (Test-Path (Join-Path $GameDir "vise_core.dll")) -and (Test-Path (Join-Path $GameDir "xinput1_4.dll"))
if ($HasVise) {
  Write-Output "PREFLIGHT_OK: VISE_PRESENT -> Run 2A (Plugin-Only)"
} else {
  Write-Output "PREFLIGHT_OK: VISE_MISSING -> Run 2B (Bundled with VISE 1.2.5)"
}
```

### 2A. One-Shot Install: Plugin-Only (Existing VISE Users)

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"  # Replace with target Vodka Continued directory
$ErrorActionPreference = "Stop"

$Version        = "v3.0.2"
$ZipUrl         = "https://github.com/54548787616/gta6-gold-weapon-customizer/releases/download/$Version/gold-weapon-customizer-$Version.zip"
$ExpectedZipSha = "AEB8EAF3408F906CCF386926FF537C1F75A10EB2549325CC48E72B72BEA7861F"
$ExpectedAsiSha = "6F45DEAD79C532F2B07BD828E1046CB184A31F00D23B3DBBB820CD648715C3C0"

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

### 2B. One-Shot Install: Bundled with VISE 1.2.5 Core (Preserves Existing `vise.ini`)

```powershell
$GameDir = "E:\GTA6_Launchers\vodka-continued"  # Replace with target Vodka Continued directory
$ErrorActionPreference = "Stop"

$Version         = "v3.0.2"
$ZipUrl          = "https://github.com/54548787616/gta6-gold-weapon-customizer/releases/download/$Version/gold-weapon-customizer-$Version-with-vise-1.2.5.zip"
$ExpectedZipSha  = "73912ADB2D3A4F1913BECCDACFCCDC7BAC26F2FC8A5A13B124F0B9CF89D2FC0A"
$ExpectedAsiSha  = "6F45DEAD79C532F2B07BD828E1046CB184A31F00D23B3DBBB820CD648715C3C0"
$ExpectedViseSha = "EBC290B36971D0106639911D39044F9E478DDEE5D05D3FF5A424353C084DD845"

if (Get-Process -Name "vodka-continued" -ErrorAction SilentlyContinue) {
  throw "ABORT: Close vodka-continued before deploying VISE / .asi files."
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
  Write-Output "INSTALL_OK (WITH_VISE_1.2.5): VISE 1.2.5 core and Gold Weapon Customizer $Version deployed and verified"
} finally {
  Remove-Item -Recurse -Force $WorkDir -ErrorAction SilentlyContinue
}
```

### 3. Optional: Toggle Structural Sync (`sync_structural=1`)

```powershell
$IniPath = "E:\GTA6_Launchers\vodka-continued\plugins\gold-weapon-customizer.ini"
(Get-Content $IniPath -Raw) -replace '(?m)^sync_structural=\d+', 'sync_structural=1' | Set-Content -Path $IniPath -NoNewline -Encoding ascii
Select-String -Path $IniPath -Pattern '^sync_structural='
```

### 4. Post-Launch Verification via `vise.log`

Run after the user launches the game and equips a Golden/Unique weapon whose standard parent has non-default attachments:

```powershell
$LogPath = "E:\GTA6_Launchers\vodka-continued\vise.log"
$Lines = Select-String -Path $LogPath -Pattern "GoldWeaponCustomizer" | ForEach-Object { $_.Line }
$Lines
if (-not ($Lines -match "v3\.0\.2 ready")) { throw "VERIFY_FAIL: v3.0.2 ready line not found in vise.log" }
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
   - Draw any Golden/Unique collectible variant (e.g., *The Silver 1922*, *Gutterball Moreland 850*), and non-default tactical attachments sync automatically within ~`0.5s`.
   - Unequipping attachments from the parent weapon at Ammu-Nation automatically removes the corresponding synced attachments from the Golden/Unique variant while leaving native Kit built-ins untouched.
2. **Three-Layer Skin Protection Filter**
   - **Never syncs finishes / paints / camos / engravings** (`finish != 0` or engraving slot).
   - **Never syncs stock/default parts** (`flags & 1`).
   - **Tactical vs. Structural separation**: By default (`sync_structural=0`), only tactical functional slots sync:
     - Optic, Muzzle / Suppressor, Magazine, Light / Laser, Foregrip, Aftermarket Iron Sights, Shell Holder.
   - Set `sync_structural=1` in `.ini` to also sync non-default structural upgrades (barrels, stocks, grips, handguards, triggers, magwells, etc.).
3. **Engine Pass-2 Component Fix**
   - Fixes `CWeapon::ApplyComponents` skipping Pass-2 extra components after expanding a Golden/Unique Kit (`trait 0x0F`), ensuring synced attachments apply both visually and functionally.

---

## Manual Installation

### Option 1: Plugin-Only (Existing VISE Users)
1. Download `gold-weapon-customizer-v3.0.2.zip` from [Releases](https://github.com/54548787616/gta6-gold-weapon-customizer/releases).
2. Extract `plugins/` into your **Vodka Continued** root folder:
   ```text
   <Vodka Continued Root>/
   └── plugins/
       ├── gold-weapon-customizer.asi
       └── gold-weapon-customizer.ini
   ```

### Option 2: Bundled with VISE 1.2.5 Core (All-in-One)
1. Download `gold-weapon-customizer-v3.0.2-with-vise-1.2.5.zip` from [Releases](https://github.com/54548787616/gta6-gold-weapon-customizer/releases).
2. Extract directly into your **Vodka Continued** root folder (skip overwriting `vise.ini` if you already customized it):
   ```text
   <Vodka Continued Root>/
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

Expected `vise.log` output after launching the game and drawing a Golden/Unique weapon:
```text
[INFO] [GoldWeaponCustomizer] engine Pass-2 1-byte atomic patch applied at RVA 0x1018BAE (0x84->0x23)
[INFO] [GoldWeaponCustomizer] v3.0.2 ready (Pass-2 active [1 hook], parent_sync=1, tick=1, sync_structural=0, only_collectible=0, poll_ms=500, catalog=85 weapons)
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
#     handguards, forends, triggers, magwells, etc.)
sync_structural=0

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

- **VISE (Vice Improved Script Engine) v1.2.5** — Public C ABI (`include/vise.h`) and core runtime (`xinput1_4.dll`, `vise_core.dll`, `vise-bundle.json`, and `profiles/` bundled in the all-in-one archive remain the work of the VISE authors).
- **Kerosene (MIT)** — `include/weapon_sync_catalog.inc` metadata extracted from Kerosene's 1.0.2.1 weapon catalog (hash/flag/slot/kind metadata only).
- Plugin source code is licensed under the **MIT License** — see [LICENSE](LICENSE).
