# Gold Weapon Customizer v3.0.2 (GTA VI)

> **让 GTA VI 金色/独特收藏武器自动同步标准父枪的战术配件，完整保留独特涂装与外观，零热键、零自绘菜单、零商店 Hook。**
>
> *Automatically syncs non-default tactical attachments from your standard parent weapons onto their Golden / Unique collectible variants while preserving unique skins and geometry — zero hotkeys, zero custom UI, zero shop hooks.*

---

## 前置模组与运行环境 / Prerequisites

使用本模组前，请确保已安装并正确配置以下**必需前置**：

| 类别 | 名称 | 要求 / 实测版本 | 说明 |
| :--- | :--- | :--- | :--- |
| **必需前置** | **Vodka Continued** | 支持 VISE 插件体系的构建 | GTA VI 运行与插件承载环境 |
| **必需前置** | **VISE (Vice Improved Script Engine)** | **ABI 1.6+**（实测验证 `v1.2.5`） | 提供 `plugins/` `.asi` 加载器、Tick 调度与 Hook 框架 |
| **游戏本体** | **GTA VI (Xbox Build)** | **`v1.0.2.1`** (`game_scarlett_master.exe`, COFF Timestamp `0x6AF783D4`) | 内置签名与 RVA 仅针对 `1.0.2.1` 精确校验，不匹配时自动安全休眠 |

### 兼容性说明 / Compatibility
- **零商店 Hook 冲突**：全插件仅注册 **1 个** 引擎 Hook（`0x01019110`）与 **1 字节** Pass-2 原子补丁（`0x01018BAE`）。
- **已验证兼容以下常见 Mod**（无任何 RVA Hook 重叠）：
  - `special-weapons-buyable.asi`（商店直接购买特殊/收藏武器）
  - `home-makeup-1.3.2.asi`
  - VISE 原生插件与 Luau 脚本（手机 App、车库/改装店、快捷武器轮等）
- **不影响原版存档与商店流程**：不修改任何枪店脚本，不改动存档结构。

---

## 功能特性 / Features

1. **纯后台父枪 → 金武自动同步**
   - 在 **Ammu-Nation 原生店员菜单**照常给标准父枪（如 *Duke 1922*、*Moreland 850* 等，覆盖 85 把武器目录）购买/安装或拆除配件。
   - 拔出对应的金色/独特收藏变体（如 *The Silver 1922*、*Gutterball Moreland 850* 等全系列 Kit 武器），约 `0.5s` 内自动同步父枪的非默认战术配件。
   - 在店里拆除父枪配件后，再次切出金武会自动卸除对应同步件，恢复金武原生自带组件。
2. **三层防毁皮过滤（完整保留独特外观）**
   - **永不同步涂装/迷彩/雕刻**：自动过滤所有 `finish != 0` 与雕刻槽位，绝不破坏金武皮肤与材质。
   - **永不同步原厂默认件**：过滤原厂默认部件（`flags & 1`），仅同步玩家在店里改装的非默认件。
   - **战术件与结构件分离**：默认（`sync_structural=0`）仅同步战术功能槽位：
     - 瞄具（Optic）
     - 枪口/消音器（Muzzle / Suppressor）
     - 扩容弹匣（Magazine）
     - 战术手电/激光（Light / Laser）
     - 前握把（Foregrip）
     - 改装夜光/机械瞄具（Iron Sights）
     - 弹壳架（Shell Holder）
   - 如需一并同步枪管、枪托、握把、护木等结构升级件，可在 `.ini` 中将 `sync_structural=1`。
3. **引擎 Pass-2 组件保留修复**
   - 修复原版 `CWeapon::ApplyComponents` 在展开金色/独特 Kit（trait `0x0F`）后跳过 Pass-2 额外挂载件的问题，使外挂消音器、扩容弹匣、瞄具等在模型与实射属性上同时生效。

---

## 安装方法 / Installation

1. 确认已安装前置模组 **Vodka Continued** 与 **VISE（ABI 1.6+，如 v1.2.5）**，且游戏根目录存在 `plugins/` 文件夹。
2. 从 [Releases](../../releases) 下载 `gold-weapon-customizer-v3.0.2.zip`。
3. 将压缩包内的 `plugins` 文件夹解压覆盖到你的 **Vodka Continued 根目录**，确认以下两个文件位置正确：
   ```text
   <Vodka Continued 根目录>/
   └── plugins/
       ├── gold-weapon-customizer.asi
       └── gold-weapon-customizer.ini
   ```
4. 启动游戏即可自动生效，无需额外操作或按任何热键。

---

## 验证安装 / Verification

进入游戏后拔出一把已改装过对应标准父枪的金武，可在游戏根目录的 `vise.log` 中看到类似日志：

```text
[INFO] [GoldWeaponCustomizer] engine Pass-2 1-byte atomic patch applied at RVA 0x1018BAE (0x84->0x23)
[INFO] [GoldWeaponCustomizer] v3.0.2 ready (Pass-2 active [1 hook], parent_sync=1, tick=1, sync_structural=0, only_collectible=0, poll_ms=500, catalog=85 weapons)
[INFO] [GoldWeaponCustomizer] synced parent->gold (weapon=0x63701876 kit=0x0094BE96): desired=3 added=3/3 removed=0 (attempt=1)
```

---

## 配置文件说明 / Configuration (`plugins/gold-weapon-customizer.ini`)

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

## 从源码编译 / Building from Source

需要 **Windows x64 + MSVC (Visual Studio 2022 / Build Tools, C++20)**：

```bat
:: 在 x64 Native Tools Command Prompt for VS 中直接运行，或设置 VCVARS64 指向 vcvars64.bat
build.bat
```

编译参数为 `/O2 /EHsc /std:c++20 /W4 /WX /MD`，编译完成后自动校验 `vise_plugin_init` 与 `vise_plugin_shutdown` 导出表。

---

## 致谢与许可 / Credits & License

- **VISE (Vice Improved Script Engine)** — 公共 C ABI (`include/vise.h`) 与插件宿主框架
- **Kerosene (MIT)** — `include/weapon_sync_catalog.inc` 武器槽位/配件元数据提取自 Kerosene 1.0.2.1 开源武器配件目录（仅保留 Hash/Flag/Slot/Kind 同步元数据）
- 本项目基于 **MIT License** 开源，详见 [LICENSE](LICENSE)。
