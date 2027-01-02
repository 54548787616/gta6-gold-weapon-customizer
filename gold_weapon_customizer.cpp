// Gold Weapon Customizer v3.1.0 (gold-weapon-customizer.asi) for GTA VI 1.0.2.1 (VISE ABI 1.6+)
//
// Pure background parent-to-gold native attachment auto-sync (zero shop hooks, zero hotkeys, zero UI):
// 1. Engine Pass-2 fix (zero SWB / VISE / Home-Makeup hook overlap):
//    - 1-byte atomic jump-target patch at RVA 0x01018BAE (0x84 -> 0x23 inside CWeapon::ApplyComponents
//      RVA 0x01018570) so Pass 2 runs after Pass 1 expands a Golden/Unique Kit (trait 0x0F).
//    - VISE hook on RVA 0x01019110 (SlotTable::AddOrReplaceComponent), strictly filtered to
//      return address (base + 0x0101872D), skipping the Kit meta-component during Pass 2.
// 2. Native Inventory Parent-to-Gold Auto-Sync:
//    - Customize the standard parent weapon at Ammu-Nation as normal (native prices, UI, and save).
//    - Tactical functional slots + Competition Trigger (kind 26) synced by default; structural
//      upgrades gated by sync_structural=0/1; never syncs cosmetic finishes/paints/camos/engravings
//      or stock/default parts (flags & 1).
// 3. Optional Stat-Only Barrel/Stock Overlay (sync_barrel_stock_stats=1 when sync_structural=0):
//    - Keeps native golden weapon barrel/stock visuals, bones, muzzle flash, audio, and hand IK
//      completely untouched while applying parent modified barrel/stock float stat modifiers via
//      a strictly float-visitor-filtered post-hook on RVA 0x05334830.
// 4. Optional Attachment Theme Matching (match_attachment_theme=0/1/2/3):
//    - Post-hook on Pass 4 material pipeline RVA 0x012102A0; deterministically identifies synced
//      attachments via engine slotDesc evaluation (0x0120E770) and selectively repaints synced
//      attachment outer-shell regions (or all non-Pass-4-camoed muzzle/magazine regions in mode 3)
//      to the weapon's dominant native finish + full visual overrides.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "vise.h"
#include "weapon_sync_catalog.inc"

#pragma intrinsic(_ReturnAddress)

namespace {

// ============================================================================
// Binary-verified GTA VI 1.0.2.1 constants & RVAs
// ============================================================================
constexpr uint64_t kImageSizeMin = 184995840ULL;
constexpr uint32_t kImageStamp   = 0x6AF783D4u;

// Pass-2 engine fix (CWeapon::ApplyComponents + SlotTable::AddOrReplaceComponent)
constexpr uint64_t kRvaKitEndCheck   = 0x01018BA4ULL; // 14-byte signature anchor
constexpr uint64_t kRvaKitEndJmp     = 0x01018BADULL; // 5-byte jmp 0x01018736 -> jmp 0x010186D5
constexpr uint64_t kRvaPass2CallRet  = 0x0101872DULL; // return address of Pass 2 call 0x01019110
constexpr uint64_t kRvaAddCompToSlot = 0x01019110ULL; // uint8_t(void* slotTable, void** compPtr, void* cb)

// Path-1 stat-only barrel/stock overlay (strictly float-visitor-filtered)
constexpr uint64_t kRvaStatEval           = 0x05334830ULL; // uint8_t(uintptr_t cweapon, void* key, void* visitor)
constexpr uint64_t kRvaStatCompLoop       = 0x053348B0ULL; // uint8_t(uint32_t count, uintptr_t arr, void* key, void* visitor)
constexpr uint64_t kRvaFloatVisitorVtable = 0x066CEAB0ULL; // Float stat visitor vtable
constexpr uint64_t kFloatVisitorTag       = 0xE4DF46D58451F94FULL;

// Plan-B Pass-4 material pipeline post-hook & engine helpers
constexpr uint64_t kRvaPass4Material    = 0x012102A0ULL; // void(void* weaponModelDesc, void* slotTable, void* modelArray)
// Verified 0x0120E3EB..0x0120E466: Pass1 passes rcx=weaponModelDesc directly into 0x0120E440 -> 0x0120E770 unchanged.
constexpr uint64_t kRvaEvalCond         = 0x0120E770ULL; // void*(void* weaponModelDesc, uint32_t ovCount, void* ovPtr, void* slotTable)
constexpr uint64_t kRvaGetMatWrap       = 0x01211DE0ULL; // void*(void* modelEntry)
constexpr uint64_t kRvaSetRegionFinish  = 0x01211B20ULL; // void(void* matInst, int32_t regionIdx, uint32_t finishId, uint8_t clearOv, uint8_t clearAll)
constexpr uint64_t kRvaSetMatFlagBit    = 0x05743800ULL; // void(void* matInst, int32_t bitIdx)
constexpr uint64_t kRvaClearMatFlag15   = 0x01211B30ULL; // void(void* matInst)
constexpr uint64_t kRvaSetMatFloatParam = 0x01211DD0ULL; // void(void* matInst, u32 hash, float val, u32 subIdx, u32 regionIdx, u8 forceStore)
constexpr uint64_t kRvaSetMatU32A1Param = 0x01211C70ULL; // void(void* matInst, u32 hash, u32 val, u32 subIdx, u32 regionIdx, u8 forceStore)
constexpr uint64_t kRvaSetMatU32A2Param = 0x012122F0ULL; // void(void* matInst, u32 hash, u32 val, u32 subIdx, u32 regionIdx, u8 forceStore)
constexpr uint64_t kRvaSetMatU64A3Param = 0x012122E0ULL; // void(void* matInst, u32 hash, u64 val, u32 subIdx, u32 regionIdx, u8 forceStore)

// Verified direct-call engine helpers (script tick thread only, never hooked)
constexpr uint64_t kRvaResolveEntity     = 0x0133BBD0ULL; // uintptr_t(const uint64_t* handle16)
constexpr uint64_t kRvaGetWeaponObj      = 0x04F39FD0ULL; // uintptr_t(uint32_t entityId)
constexpr uint64_t kRvaAddHashToReq      = 0x02551070ULL; // void(WeaponCompRequest* req, uint32_t compHash)
constexpr uint64_t kRvaApplyCompReq      = 0x03B16CB0ULL; // void(uintptr_t weaponObj, WeaponCompRequest* req)
constexpr uint64_t kRvaRemoveSingle      = 0x04AA4F10ULL; // uint8_t(const uint64_t* handle16, uint32_t compHash)
constexpr uint64_t kRvaQueueRebuildSite  = 0x0053414AULL; // mov rax, [rip+0x0A641F4F] -> global 0x0AB760A0
constexpr uint64_t kRvaRebuildMgrRoot    = 0x0AB760A0ULL; // *(*(*root + 0x440) + 0x230) -> rebuild mgr
constexpr uint64_t kRvaQueueModelRebuild = 0x010197F0ULL; // void(uintptr_t mgr, uintptr_t weaponObj)

// Duke 556 non-default Standard trigger (0/0/0); Duke 556 default (flags&1) is already Competition (+1H)
constexpr uint32_t kDuke556StandardTriggerHash = 0x03AAFBF3u;

// Verified GTA VI 1.0.2.1 Native hashes
constexpr uint64_t kNatPlayerPedId            = 0x6471F11FF69D8A77ULL; // PLAYER::PLAYER_PED_ID
constexpr uint64_t kNatGetCurrentWeaponEntity = 0x650F4A03C4C6F56CULL; // WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX
constexpr uint64_t kNatGetWeaponGuidAtAttach  = 0xA71ADD9A96D61DDEULL; // WEAPON::GET_PED_WEAPON_GUID_AT_ATTACH_POINT
constexpr uint64_t kNatGetInvIdFromPed        = 0x5C09919CEC2DCB5DULL; // INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED
constexpr uint64_t kNatInvGetItem             = 0x3B546F7668FF1710ULL; // INVENTORY::INVENTORY_GET_INVENTORY_ITEM
constexpr uint64_t kNatInvGetItemChild        = 0xD4C7C4BB3265B7A0ULL; // INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD
constexpr uint64_t kNatDoesItemHaveTag        = 0xA52A97A900A04A9FULL; // ITEMDATABASE::_ITEMDATABASE_DOES_ITEM_HAVE_TAG

constexpr uint32_t kTagCollectibleWeapon = 0x3AA8CD12u; // TAG_COLLECTIBLE_WEAPON
constexpr uint32_t kLockerItemHash       = 0x7A2BBA25u; // Character weapon locker container
constexpr uint32_t kTraitKitIndex        = 0x0Fu;
constexpr uint32_t kMaxInlineWeaponComps = 40u;         // WeaponCompRequest capacity (0x28)
constexpr int      kMaxSyncAttempts      = 3;
constexpr double   kRetryCooldownSec     = 0.75;
constexpr double   kIdleInspectInterval  = 0.25;        // 4 Hz lightweight held-weapon check

// Exact 14-byte signature at 0x01018BA4..0x01018BB1:
//   01018BA4: 4D 39 E7             cmp r15, r12
//   01018BA7: 0F 85 70 FF FF FF    jne 0x01018B1D
//   01018BAD: E9 84 FB FF FF       jmp 0x01018736
constexpr uint8_t kExpectedKitEndSig[14] = {
    0x4D, 0x39, 0xE7,
    0x0F, 0x85, 0x70, 0xFF, 0xFF, 0xFF,
    0xE9, 0x84, 0xFB, 0xFF, 0xFF
};
constexpr uint8_t kPatchedKitEndJmp[5] = { 0xE9, 0x23, 0xFB, 0xFF, 0xFF }; // jmp 0x010186D5
constexpr uint8_t kOrigJmpDispByte     = 0x84u;
constexpr uint8_t kPatchedJmpDispByte  = 0x23u;

// Exact 16-byte prologue at 0x01019110
constexpr uint8_t kExpectedAddCompPrologue[16] = {
    0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54,
    0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x48
};

// Exact 16-byte prologue at 0x05334830 (CWeapon stat evaluator)
constexpr uint8_t kExpectedStatEvalPrologue[16] = {
    0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53,
    0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCB, 0x49
};

// Exact 20-byte prologue at 0x012102A0 (Pass 4 material finish pipeline)
constexpr uint8_t kExpectedPass4Prologue[20] = {
    0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41,
    0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xA8,
    0x05, 0x00, 0x00, 0x48
};

// Exact signatures for native weapon-model rebuild queue (0x0053414A & 0x010197F0)
constexpr uint8_t kExpectedRebuildSiteSig[7] = {
    0x48, 0x8B, 0x05, 0x4F, 0x1F, 0x64, 0x0A
};
constexpr uint8_t kExpectedQueueRebuildSig[10] = {
    0x48, 0x89, 0xD0, 0x48, 0x8B, 0x15, 0xDE, 0x17, 0x99, 0x08
};

// Exact signatures for the 4 native matInst override array wrapper setters
constexpr uint8_t kExpectedMatFloatSig[9] = { 0x48, 0x83, 0xC1, 0x68, 0xE9, 0x67, 0xC7, 0x3C, 0x02 };
constexpr uint8_t kExpectedMatU32A1Sig[9] = { 0x48, 0x83, 0xC1, 0x78, 0xE9, 0x97, 0xCC, 0x3C, 0x02 };
constexpr uint8_t kExpectedMatU32A2Sig[12] = { 0x48, 0x81, 0xC1, 0x88, 0x00, 0x00, 0x00, 0xE9, 0x14, 0xCA, 0x3C, 0x02 };
constexpr uint8_t kExpectedMatU64A3Sig[12] = { 0x48, 0x81, 0xC1, 0x98, 0x00, 0x00, 0x00, 0xE9, 0x14, 0xCE, 0x3C, 0x02 };

// Exact 0x160-byte SlotTable stack copy layout (verified at 0x0120E151..0x0120E18F)
struct SlotTableCopy {
    uint64_t  hdr0;
    uint64_t  hdr8;
    uint64_t  hdr10;
    uint32_t  cap;
    uint32_t  count;
    uintptr_t comps[kMaxInlineWeaponComps];
};
static_assert(sizeof(SlotTableCopy) == 0x160, "SlotTableCopy size mismatch");
static_assert(offsetof(SlotTableCopy, count) == 0x1C, "SlotTableCopy count offset mismatch");
static_assert(offsetof(SlotTableCopy, comps) == 0x20, "SlotTableCopy comps offset mismatch");

// Exact request struct accepted by 0x03B16CB0 / 0x01018570
struct WeaponCompRequest {
    uint32_t add_cap;
    uint32_t add_count;
    void*    add_items[kMaxInlineWeaponComps];
    uint32_t rem_cap;
    uint32_t rem_count;
    void*    rem_items[kMaxInlineWeaponComps];

    void reset() {
        std::memset(this, 0, sizeof(*this));
        add_cap = kMaxInlineWeaponComps;
        rem_cap = kMaxInlineWeaponComps;
    }
};
static_assert(offsetof(WeaponCompRequest, add_items) == 0x008, "add_items offset mismatch");
static_assert(offsetof(WeaponCompRequest, rem_cap)   == 0x148, "rem_cap offset mismatch");
static_assert(offsetof(WeaponCompRequest, rem_count) == 0x14C, "rem_count offset mismatch");
static_assert(offsetof(WeaponCompRequest, rem_items) == 0x150, "rem_items offset mismatch");

// Engine function pointer types
using AddCompToSlotFn   = uint8_t(__fastcall*)(void* slotTable, void** compPtr, void* cb);
using StatEvalFn        = uint8_t(__fastcall*)(uintptr_t cweapon, void* key, void* visitor);
using StatCompLoopFn    = uint8_t(__fastcall*)(uint32_t count, uintptr_t arr, void* key, void* visitor);
using Pass4MaterialFn   = void(__fastcall*)(void* weaponModelDesc, void* slotTable, void* modelArray);
using EvalCondFn        = void*(__fastcall*)(void* weaponModelDesc, uint32_t ovCount, void* ovPtr, void* slotTable);
using GetMatWrapFn      = void*(__fastcall*)(void* modelEntry);
using SetRegionFinishFn = void(__fastcall*)(void* matInst, int32_t regionIdx, uint32_t finishId, uint8_t clearOv, uint8_t clearAll);
using SetMatFlagBitFn     = void(__fastcall*)(void* matInst, int32_t bitIdx);
using ClearMatFlag15Fn    = void(__fastcall*)(void* matInst);
using SetMatFloatParamFn  = void(__fastcall*)(void* matInst, uint32_t paramHash, float val, uint32_t subIdx, uint32_t regionIdx, uint8_t forceStore);
using SetMatU32ParamFn    = void(__fastcall*)(void* matInst, uint32_t paramHash, uint32_t val, uint32_t subIdx, uint32_t regionIdx, uint8_t forceStore);
using SetMatU64ParamFn    = void(__fastcall*)(void* matInst, uint32_t paramHash, uint64_t val, uint32_t subIdx, uint32_t regionIdx, uint8_t forceStore);
using ResolveEntityFn   = uintptr_t(__fastcall*)(const uint64_t* handle16);
using GetWeaponObjFn    = uintptr_t(__fastcall*)(uint32_t entityId);
using ReqAddHashFn      = void(__fastcall*)(WeaponCompRequest* req, uint32_t compHash);
using ApplyCompReqFn      = void(__fastcall*)(uintptr_t weaponObj, WeaponCompRequest* req);
using RemoveSingleFn      = uint8_t(__fastcall*)(const uint64_t* handle16, uint32_t compHash);
using QueueModelRebuildFn = void(__fastcall*)(uintptr_t mgr, uintptr_t weaponObj);

// ============================================================================
// Inventory POD types (verified 1.0.2.1 layout)
// ============================================================================
struct InvGuid {
    uint64_t a = 0;
    uint64_t b = 0;
    bool valid() const { return a != 0 || b != 0; }
    bool operator==(const InvGuid& o) const { return a == o.a && b == o.b; }
};

struct InvRec {
    alignas(16) uint8_t b[128] = {};

    uint32_t u32(int off) const {
        uint32_t v = 0;
        std::memcpy(&v, b + off, sizeof(v));
        return v;
    }
    uint32_t item() const { return u32(0x10); }
    uint32_t slot() const { return u32(0x24); }
    bool     isFitted() const { return b[0x28] != 0; }
    uint32_t kids() const { return std::min(u32(0x38), 8192u); }
    bool     hasParent() const { return (u32(0x14) | u32(0x18) | u32(0x1C) | u32(0x20)) != 0; }

    InvGuid guid() const {
        InvGuid g;
        std::memcpy(&g, b, 16);
        return g;
    }
    InvGuid parent() const {
        InvGuid g;
        std::memcpy(&g, b + 0x14, 16);
        return g;
    }
};

// ============================================================================
// Lock-free Seqlock POD state shared between script tick (1 writer) and hooks
// ============================================================================
constexpr size_t kMaxThemeTargetSlots = 16u;
constexpr size_t kMaxTier1Hashes      = 8u;
constexpr size_t kMaxTier2Hashes      = 16u;

struct StatOverlayData {
    uintptr_t cweapon;
    uintptr_t weaponInfo;
    uint32_t  weaponHash;
    uint32_t  kitHash;
    uint32_t  compCount;
    uintptr_t comps[2];
    uint32_t  compHashes[2];
};

struct StatOverlayShared {
    std::atomic<uint32_t> seq{ 0 };
    StatOverlayData       data{};
};

struct ThemeTargetEntry {
    uintptr_t weaponInfo;
    uint32_t  weaponHash;
    uint32_t  kitHash;
    uint8_t   exactKitNative;
    uint8_t   pad[3];
    uint32_t  kitNativeCount;
    uint32_t  kitNativeHashes[kMaxInlineWeaponComps];
    uint32_t  tier1Count;
    uint32_t  tier1Hashes[kMaxTier1Hashes];
    uint32_t  tier2Count;
    uint32_t  tier2Hashes[kMaxTier2Hashes];
    uint32_t  otherCount;
    uint32_t  otherHashes[kMaxTier2Hashes];
};

struct ThemeTargetTable {
    ThemeTargetEntry slots[kMaxThemeTargetSlots];
    uint32_t         nextCursor;
};

struct ThemeTargetShared {
    std::atomic<uint32_t> seq{ 0 };
    ThemeTargetTable      table{};
};

struct ThemeDiagData {
    uint32_t weaponHash;
    uint32_t kitHash;
    uint32_t mode;
    uint32_t bestFinish;
    uint32_t repSubPreset;
    uint32_t bodyBestCount;
    uint32_t bodySecondCount;
    uint32_t bodyTotalRegs;
    uint32_t targetKeyCount;
    uint32_t t1Keys;
    uint32_t t2Keys;
    uint32_t t2SkippedBase;
    uint32_t matchedEntries;
    uint32_t patchedRegions;
    uint32_t copiedOverrides;
    uint32_t skippedOverrides;
    uint8_t  reason; // 0=applied/checked, 1=skippedMultiTone, 2=noStrippedMatch, 3=zeroTargetKeys, 4=ovBlockedOrTruncated
    uint8_t  repHasOv;
    uint8_t  repBit0;
    uint8_t  pad;
};

struct ThemeDiagShared {
    std::atomic_flag      writeLock = ATOMIC_FLAG_INIT;
    std::atomic<uint32_t> seq{ 0 };
    ThemeDiagData         data{};
};

// ============================================================================
// Plugin globals & configuration (zero containers touched by hooks!)
// ============================================================================
HMODULE                 g_module = nullptr;
const vise_host_api_v1* g_host   = nullptr;
std::atomic<uintptr_t>  g_base{ 0 };

vise_handle_t g_hookAddComp{};
vise_handle_t g_hookStatEval{};
vise_handle_t g_hookPass4Mat{};
vise_handle_t g_tickHandle{};

AddCompToSlotFn   g_origAddComp   = nullptr;
StatEvalFn        g_origStatEval  = nullptr;
Pass4MaterialFn   g_origPass4Mat  = nullptr;

std::atomic<bool>     g_hookFilterActive{ false };
std::atomic<bool>     g_statOverlayActive{ false };
std::atomic<bool>     g_themeMatchActive{ false };
std::atomic<bool>     g_matOverrideSettersOk{ false };
std::atomic<uint32_t> g_themeMatchModeAtomic{ 0 };
std::atomic<bool>     g_patchApplied{ false };
std::atomic_flag      g_patchOpLock = ATOMIC_FLAG_INIT;

StatOverlayShared g_statOverlayShared{};
ThemeTargetShared g_themeTargetShared{};
ThemeDiagShared   g_themeDiagShared{};
uint32_t          g_lastLoggedThemeDiagSeq = 0;

std::atomic<uint64_t> g_pass4Calls{ 0 };
std::atomic<uint64_t> g_pass4Matched{ 0 };
std::atomic<uint64_t> g_statOverlayHits{ 0 };
bool                  g_loggedStatOverlayHit = false;

// Configurable settings (loaded from plugins\gold-weapon-customizer.ini)
bool     g_syncEnabled          = true;
bool     g_syncStructural       = false; // Default 0: tactical attachments (+ Competition Trigger)
bool     g_syncTrigger          = true;  // Default 1: sync Competition Trigger (+1 Handling, near-zero visual change)
bool     g_syncBarrelStockStats = true;  // Default 1: Path 1 float stat overlay for Barrel/Stock when sync_structural=0
uint32_t g_matchAttachmentTheme = 0u;    // 0=off, 1=muzzle+mag black, 2=+optic/light/foregrip black, 3=muzzle+mag full non-camo + mode2 optic/light/foregrip
bool     g_onlyCollectible      = false; // Default 0: all kit weapons (all 130 unique/gold)
uint32_t g_pollMs               = 500u;
bool     g_verboseLog           = false;

// Script-thread-only sync state
double   g_inspectAccum      = 0.0;
double   g_syncAccum         = 0.0;
double   g_retryCooldown     = 0.0;
int      g_syncRetryCount    = 0;

uint64_t  g_activeHandleLo   = 0;
uint64_t  g_activeHandleHi   = 0;
uintptr_t g_activeWeaponObj  = 0;
uint32_t  g_activeKitHash    = 0;
uint64_t  g_lastDesiredSig   = 0;
bool      g_hasLastDesired   = false;
uint64_t  g_lastStatOverlaySig = 0;
bool      g_hasStatOverlaySig  = false;
uint64_t  g_lastStatInputSig   = 0;
bool      g_hasStatInputSig    = false;

constexpr size_t kThemeRefreshRingCap = 32u;
struct ThemeRefreshKey {
    uintptr_t weaponObj;
    uint32_t  kitHash;
};
ThemeRefreshKey g_themeRefreshRing[kThemeRefreshRingCap]{};
size_t          g_themeRefreshCount  = 0;
size_t          g_themeRefreshCursor = 0;

bool hasThemeRefreshed(uintptr_t weaponObj, uint32_t kitHash) {
    for (size_t i = 0; i < g_themeRefreshCount; ++i) {
        if (g_themeRefreshRing[i].weaponObj == weaponObj && g_themeRefreshRing[i].kitHash == kitHash) {
            return true;
        }
    }
    return false;
}

void recordThemeRefreshed(uintptr_t weaponObj, uint32_t kitHash) {
    if (hasThemeRefreshed(weaponObj, kitHash)) return;
    g_themeRefreshRing[g_themeRefreshCursor] = { weaponObj, kitHash };
    g_themeRefreshCursor = (g_themeRefreshCursor + 1u) % kThemeRefreshRingCap;
    if (g_themeRefreshCount < kThemeRefreshRingCap) ++g_themeRefreshCount;
}

// Tracks component hashes actually applied by sync per kitHash (survives weapon swaps so
// removing an attachment at Ammu-Nation still removes it if the game reuses the live weaponObj;
// never records native Kit built-in components because only missing hashes enter toAdd).
std::unordered_map<uint32_t, std::unordered_set<uint32_t>> g_appliedByKit;
constexpr size_t kMaxTrackedKits = 256u;

// Deduplicated one-time diagnostic trackers (script thread only)
std::unordered_set<uint32_t> g_loggedMissingParent;
std::unordered_set<uint64_t> g_loggedKitDiag;
std::unordered_set<uint64_t> g_loggedMatProbe;
constexpr size_t kMaxDiagEntries = 64u;

// ============================================================================
// Logging & parsing helpers
// ============================================================================
vise_str_view_t sv(const char* s) {
    return { s, s ? std::strlen(s) : 0 };
}

void logf(vise_log_level_t level, const char* fmt, ...) {
    if (!g_host || !g_host->log) return;
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    size_t len = static_cast<size_t>(n);
    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
    g_host->log(g_host->ctx, level, { buf, len });
}

bool ptrLooksValid(uintptr_t p) {
    return p >= 0x10000ULL && p < 0x00007FFFFFFFFFFFULL && (p & 0x3ULL) == 0;
}

bool bytePtrLooksValid(uintptr_t p) {
    return p >= 0x10000ULL && p < 0x00007FFFFFFFFFFFULL;
}

std::string trimAscii(std::string s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string stripBomAndComment(std::string line, bool isFirstLine) {
    if (isFirstLine && line.size() >= 3 &&
        static_cast<unsigned char>(line[0]) == 0xEFu &&
        static_cast<unsigned char>(line[1]) == 0xBBu &&
        static_cast<unsigned char>(line[2]) == 0xBFu) {
        line.erase(0, 3);
    }
    size_t pos = line.find_first_of("#;");
    if (pos != std::string::npos) {
        line.erase(pos);
    }
    return trimAscii(std::move(line));
}

bool parseBoolStrict(const std::string& raw, bool& out) {
    const std::string s = toLowerAscii(trimAscii(raw));
    if (s == "1" || s == "true" || s == "yes" || s == "on")  { out = true;  return true; }
    if (s == "0" || s == "false" || s == "no" || s == "off") { out = false; return true; }
    return false;
}

bool parseUint32Strict(const std::string& raw, uint32_t& out) {
    const std::string s = trimAscii(raw);
    if (s.empty() || s[0] == '-' || s[0] == '+') return false;
    errno = 0;
    char* end = nullptr;
    unsigned long v = std::strtoul(s.c_str(), &end, 10);
    if (errno == ERANGE || end == s.c_str() || *end != '\0') return false;
    if (v > 0xFFFFFFFFUL) return false;
    out = static_cast<uint32_t>(v);
    return true;
}

// ============================================================================
// Pure-POD SEH helpers (zero C++ unwind objects inside __try functions)
// ============================================================================
struct RawHeldWeaponPod {
    uintptr_t weaponObj;
    uintptr_t cweapon;
    uintptr_t weaponInfo;
    uint32_t  weaponHash;
    uint32_t  compCount;
    uint32_t  compHashes[kMaxInlineWeaponComps];
    uint8_t   compIsKit[kMaxInlineWeaponComps];
};

bool sehMemcmpEqual(const void* addr, const void* expected, size_t len) {
    if (!addr || !expected || len == 0) return false;
    if (!bytePtrLooksValid(reinterpret_cast<uintptr_t>(addr))) return false;
    __try {
        return std::memcmp(addr, expected, len) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool sehAtomicReplaceByte(uint8_t* target, uint8_t expected, uint8_t desired, uint8_t* outPrev) {
    if (outPrev) *outPrev = 0;
    if (!target || !bytePtrLooksValid(reinterpret_cast<uintptr_t>(target))) return false;
    __try {
        char prev = _InterlockedCompareExchange8(
            reinterpret_cast<volatile char*>(target),
            static_cast<char>(desired),
            static_cast<char>(expected));
        if (outPrev) *outPrev = static_cast<uint8_t>(prev);
        return static_cast<uint8_t>(prev) == expected;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool sehIsComponentKit(uintptr_t comp) {
    if (!ptrLooksValid(comp)) return false;
    __try {
        const uint32_t traitCount = *reinterpret_cast<const uint32_t*>(comp + 0x3C);
        if (traitCount <= kTraitKitIndex) return false;
        const uintptr_t rangesPtr = *reinterpret_cast<const uintptr_t*>(comp + 0x40);
        if (!bytePtrLooksValid(rangesPtr)) return false;
        const uint8_t* ranges = reinterpret_cast<const uint8_t*>(rangesPtr);
        return ranges[kTraitKitIndex * 2u + 1u] > 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool sehShouldSkipKitComp(void** compPtr) {
    if (!compPtr) return false;
    __try {
        const uintptr_t comp = reinterpret_cast<uintptr_t>(*compPtr);
        return sehIsComponentKit(comp);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool sehReadHeldWeaponRaw(uintptr_t base, const uint64_t objH[2], RawHeldWeaponPod* out) {
    std::memset(out, 0, sizeof(*out));
    __try {
        auto resolveEntity = reinterpret_cast<ResolveEntityFn>(base + kRvaResolveEntity);
        auto getWeaponObj  = reinterpret_cast<GetWeaponObjFn>(base + kRvaGetWeaponObj);

        uintptr_t entity = resolveEntity(objH);
        if (!ptrLooksValid(entity)) return false;

        uint32_t entityId = *reinterpret_cast<const uint32_t*>(entity + 0x9C);
        if (entityId == 0) return false;

        uintptr_t weaponObj = getWeaponObj(entityId);
        if (!ptrLooksValid(weaponObj)) return false;

        uintptr_t cweapon = *reinterpret_cast<const uintptr_t*>(weaponObj + 0x1F08);
        if (!ptrLooksValid(cweapon)) return false;

        uintptr_t weaponInfo = *reinterpret_cast<const uintptr_t*>(cweapon + 0x28);
        if (!ptrLooksValid(weaponInfo)) return false;

        out->weaponObj  = weaponObj;
        out->cweapon    = cweapon;
        out->weaponInfo = weaponInfo;
        out->weaponHash = *reinterpret_cast<const uint32_t*>(cweapon + 0x10);

        uint32_t rawCount = *reinterpret_cast<const uint32_t*>(cweapon + 0x1C4);
        if (rawCount > kMaxInlineWeaponComps) rawCount = kMaxInlineWeaponComps;
        const uintptr_t* comps = reinterpret_cast<const uintptr_t*>(cweapon + 0x1C8);

        uint32_t written = 0;
        for (uint32_t i = 0; i < rawCount; ++i) {
            uintptr_t comp = comps[i];
            if (!ptrLooksValid(comp)) continue;
            uint32_t ch = *reinterpret_cast<const uint32_t*>(comp + 0x20);
            if (ch == 0) continue;
            out->compHashes[written] = ch;
            out->compIsKit[written]  = sehIsComponentKit(comp) ? 1u : 0u;
            ++written;
        }
        out->compCount = written;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        std::memset(out, 0, sizeof(*out));
        return false;
    }
}

bool sehApplyCompReqBatch(uintptr_t base, uintptr_t weaponObj, const uint32_t* hashes, size_t count) {
    if (!base || !ptrLooksValid(weaponObj) || !hashes || count == 0) return false;
    __try {
        auto reqAddHash   = reinterpret_cast<ReqAddHashFn>(base + kRvaAddHashToReq);
        auto applyCompReq = reinterpret_cast<ApplyCompReqFn>(base + kRvaApplyCompReq);

        WeaponCompRequest req;
        req.reset();
        for (size_t i = 0; i < count && req.add_count < req.add_cap; ++i) {
            if (hashes[i] != 0) {
                reqAddHash(&req, hashes[i]);
            }
        }
        if (req.add_count == 0) return false;
        applyCompReq(weaponObj, &req);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool sehRemoveSingleComp(uintptr_t base, const uint64_t handle[2], uint32_t compHash) {
    if (!base || compHash == 0 || (!handle[0] && !handle[1])) return false;
    __try {
        auto removeSingle = reinterpret_cast<RemoveSingleFn>(base + kRvaRemoveSingle);
        return removeSingle(handle, compHash) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool sehQueueWeaponModelRebuild(uintptr_t base, uintptr_t weaponObj) {
    if (!base || !ptrLooksValid(weaponObj)) return false;
    __try {
        if (std::memcmp(reinterpret_cast<const void*>(base + kRvaQueueRebuildSite),
                        kExpectedRebuildSiteSig, sizeof(kExpectedRebuildSiteSig)) != 0) {
            return false;
        }
        if (std::memcmp(reinterpret_cast<const void*>(base + kRvaQueueModelRebuild),
                        kExpectedQueueRebuildSig, sizeof(kExpectedQueueRebuildSig)) != 0) {
            return false;
        }
        const uintptr_t root = *reinterpret_cast<const uintptr_t*>(base + kRvaRebuildMgrRoot);
        if (!ptrLooksValid(root)) return false;
        const uintptr_t sub = *reinterpret_cast<const uintptr_t*>(root + 0x440ULL);
        if (!ptrLooksValid(sub)) return false;
        const uintptr_t mgr = *reinterpret_cast<const uintptr_t*>(sub + 0x230ULL);
        if (!ptrLooksValid(mgr)) return false;

        // Mirrors 0x00534186 + 0x0053414A..0x00534162 after CWeapon::ApplyComponents succeeds
        *reinterpret_cast<uint8_t*>(weaponObj + 0x205AULL) |= 2u;
        auto queueRebuild = reinterpret_cast<QueueModelRebuildFn>(base + kRvaQueueModelRebuild);
        queueRebuild(mgr, weaponObj);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct MatProbeTrait0C {
    uint32_t compHash;
    uint16_t layer;
    uint16_t pad;
    uint32_t finishId;
    uint32_t val2;
    uint32_t vtRva;
};

struct MatProbeTrait0A {
    uint32_t compHash;
    uint32_t regionHash;
    uint32_t layerMask;
};

struct MatProbeKeyParam {
    uint8_t  arrIdx;
    uint8_t  regionIdx;
    uint8_t  subIdx;
    uint8_t  pad;
    uint32_t paramHash;
    uint64_t val64;
};

struct MatProbeEntry {
    uint32_t         partKeyHash;
    uint32_t         modelHash;
    uint32_t         hash58;
    uint32_t         flagsF0;
    uint32_t         regionCount;
    uint32_t         ovCounts[4];
    uint8_t          hasMatInst;
    uint8_t          hasBit0;
    uint8_t          hasBit15;
    uint8_t          keyParamCount;
    uint16_t         keyParamTotal;
    uint16_t         pad2;
    uint32_t         regionHashes[8];
    uint32_t         activeFinishes[8];
    uint32_t         subPresets[8];
    MatProbeKeyParam keyParams[20];
};

struct MaterialProbePod {
    uint32_t        expandedCount;
    uint32_t        expandedHashes[kMaxInlineWeaponComps];
    uint32_t        t0cCount;
    MatProbeTrait0C t0c[32];
    uint32_t        t0aCount;
    MatProbeTrait0A t0a[32];
    uint32_t        entryCount;
    MatProbeEntry   entries[24];
};
static_assert(sizeof(MaterialProbePod) <= 16384, "MaterialProbePod stack budget exceeded");

void sehProbeTraitsFromTable(uintptr_t base, uint32_t ownerHash, uint32_t traitCount,
                             uintptr_t rangesPtr, uintptr_t nodesPtr, MaterialProbePod* out) {
    if (!bytePtrLooksValid(rangesPtr) || !ptrLooksValid(nodesPtr)) return;
    const uint8_t* ranges = reinterpret_cast<const uint8_t*>(rangesPtr);
    const uintptr_t* nodes = reinterpret_cast<const uintptr_t*>(nodesPtr);

    if (traitCount > 0x0Cu) {
        uint8_t start = ranges[0x0Cu * 2u];
        uint8_t cnt   = ranges[0x0Cu * 2u + 1u];
        for (uint8_t k = 0; k < cnt && out->t0cCount < 32u; ++k) {
            uintptr_t node = nodes[static_cast<uint32_t>(start) + k];
            if (!ptrLooksValid(node)) continue;
            uintptr_t tobj = *reinterpret_cast<const uintptr_t*>(node + 0x10);
            if (!ptrLooksValid(tobj)) continue;
            MatProbeTrait0C& dst = out->t0c[out->t0cCount++];
            dst.compHash = ownerHash;
            dst.layer    = *reinterpret_cast<const uint16_t*>(tobj + 0x20);
            dst.finishId = *reinterpret_cast<const uint32_t*>(tobj + 0x28);
            dst.val2     = *reinterpret_cast<const uint32_t*>(tobj + 0x2C);
            uintptr_t vt = *reinterpret_cast<const uintptr_t*>(tobj);
            dst.vtRva    = (vt >= base && (vt - base) <= 0xFFFFFFFFULL)
                               ? static_cast<uint32_t>(vt - base)
                               : 0u;
        }
    }
    if (traitCount > 0x0Au) {
        uint8_t start = ranges[0x0Au * 2u];
        uint8_t cnt   = ranges[0x0Au * 2u + 1u];
        for (uint8_t k = 0; k < cnt && out->t0aCount < 32u; ++k) {
            uintptr_t node = nodes[static_cast<uint32_t>(start) + k];
            if (!ptrLooksValid(node)) continue;
            uintptr_t tobj = *reinterpret_cast<const uintptr_t*>(node + 0x10);
            if (!ptrLooksValid(tobj)) continue;
            MatProbeTrait0A& dst = out->t0a[out->t0aCount++];
            dst.compHash   = ownerHash;
            dst.regionHash = *reinterpret_cast<const uint32_t*>(tobj + 0x20);
            dst.layerMask  = *reinterpret_cast<const uint32_t*>(tobj + 0x24);
        }
    }
}

bool sehReadMaterialProbe(uintptr_t base, uintptr_t weaponObj, uintptr_t cweapon, MaterialProbePod* out) {
    std::memset(out, 0, sizeof(*out));
    if (!ptrLooksValid(weaponObj) || !ptrLooksValid(cweapon)) return false;
    __try {
        // Also probe weapon-level traits on CWeaponInfo* (cweapon + 0x28 -> +0x54/+0x58/+0x48)
        uintptr_t weaponInfo = *reinterpret_cast<const uintptr_t*>(cweapon + 0x28);
        if (ptrLooksValid(weaponInfo)) {
            uint32_t wiTraits = *reinterpret_cast<const uint32_t*>(weaponInfo + 0x54);
            uintptr_t wiRanges = *reinterpret_cast<const uintptr_t*>(weaponInfo + 0x58);
            uintptr_t wiNodes  = *reinterpret_cast<const uintptr_t*>(weaponInfo + 0x48);
            sehProbeTraitsFromTable(base, 0xFFFFFFFFu, wiTraits, wiRanges, wiNodes, out);
        }

        uint32_t expCount = *reinterpret_cast<const uint32_t*>(cweapon + 0x44);
        if (expCount > kMaxInlineWeaponComps) expCount = kMaxInlineWeaponComps;
        const uintptr_t* expComps = reinterpret_cast<const uintptr_t*>(cweapon + 0x48);

        for (uint32_t i = 0; i < expCount; ++i) {
            uintptr_t comp = expComps[i];
            if (!ptrLooksValid(comp)) continue;
            uint32_t ch = *reinterpret_cast<const uint32_t*>(comp + 0x20);
            if (out->expandedCount < kMaxInlineWeaponComps) {
                out->expandedHashes[out->expandedCount++] = ch;
            }
            uint32_t traitCount = *reinterpret_cast<const uint32_t*>(comp + 0x3C);
            uintptr_t rangesPtr = *reinterpret_cast<const uintptr_t*>(comp + 0x40);
            uintptr_t nodesPtr  = *reinterpret_cast<const uintptr_t*>(comp + 0x30);
            sehProbeTraitsFromTable(base, ch, traitCount, rangesPtr, nodesPtr, out);
        }

        uint32_t eCount = *reinterpret_cast<const uint32_t*>(weaponObj + 0x14);
        if (eCount > 24u) eCount = 24u;
        const uintptr_t eBase = weaponObj + 0x18;
        for (uint32_t i = 0; i < eCount; ++i) {
            const uintptr_t entry = eBase + static_cast<uintptr_t>(i) * 0x108ULL;
            MatProbeEntry& dst = out->entries[out->entryCount++];
            dst.partKeyHash = *reinterpret_cast<const uint32_t*>(entry + 0x18);
            uintptr_t mdlObj = *reinterpret_cast<const uintptr_t*>(entry + 0x00);
            dst.modelHash   = ptrLooksValid(mdlObj) ? *reinterpret_cast<const uint32_t*>(mdlObj + 0x20) : 0u;
            dst.hash58      = *reinterpret_cast<const uint32_t*>(entry + 0x58);
            dst.flagsF0     = *reinterpret_cast<const uint32_t*>(entry + 0xF0);
            uint32_t rCount = *reinterpret_cast<const uint32_t*>(entry + 0x64);
            if (rCount > 8u) rCount = 8u;
            dst.regionCount = rCount;
            uintptr_t rPtr = *reinterpret_cast<const uintptr_t*>(entry + 0x68);
            uintptr_t matWrap = *reinterpret_cast<const uintptr_t*>(entry + 0x48);
            uintptr_t matInst = 0;
            if (ptrLooksValid(matWrap)) {
                uintptr_t mi = *reinterpret_cast<const uintptr_t*>(matWrap + 0x08);
                if (ptrLooksValid(mi)) {
                    matInst = mi;
                    dst.hasMatInst  = 1u;
                    const uint32_t mf = *reinterpret_cast<const uint32_t*>(mi + 0x04);
                    dst.hasBit0     = ((mf & 0x0001u) != 0u) ? 1u : 0u;
                    dst.hasBit15    = ((mf & 0x8000u) != 0u) ? 1u : 0u;
                    dst.ovCounts[0] = *reinterpret_cast<const uint32_t*>(mi + 0x6C);
                    dst.ovCounts[1] = *reinterpret_cast<const uint32_t*>(mi + 0x7C);
                    dst.ovCounts[2] = *reinterpret_cast<const uint32_t*>(mi + 0x8C);
                    dst.ovCounts[3] = *reinterpret_cast<const uint32_t*>(mi + 0x9C);

                    auto isInterestingKeyParam = [](uint8_t a, uint32_t ph) -> bool {
                        if (ph == 0xA0C31B78u || ph == 0xCC2BA0A3u || ph == 0xDEB5930Fu ||
                            ph == 0xDEB59310u || ph == 0xDF293CA1u) {
                            return true;
                        }
                        if (a == 1u) return ph == 0xF574261Bu || ph == 0xDC2F61DAu || ph == 0x587B7F6Du;
                        if (a == 2u) return ph == 0x2E48AAF6u || ph == 0x59303DA7u;
                        if (a == 3u) return ph == 0xF4F6BFCCu || ph == 0xD2B598E5u;
                        return false;
                    };
                    // Scan Array 3 -> 2 -> 1 -> 0 so camo texture & tint params are never starved by Array-0 RGB floats.
                    {
                        const uint32_t cap3 = *reinterpret_cast<const uint32_t*>(mi + 0x98ULL);
                        const uint32_t cnt3 = *reinterpret_cast<const uint32_t*>(mi + 0x9CULL);
                        const uintptr_t dp3 = *reinterpret_cast<const uintptr_t*>(mi + 0xA0ULL);
                        if (cnt3 > 0u && cnt3 <= cap3 && cnt3 <= 1024u && ptrLooksValid(dp3)) {
                            for (uint32_t k = 0; k < cnt3; ++k) {
                                const uintptr_t el = dp3 + static_cast<uintptr_t>(k) * 24ULL;
                                const uint32_t ph = *reinterpret_cast<const uint32_t*>(el + 0ULL);
                                if (!isInterestingKeyParam(3u, ph)) continue;
                                ++dst.keyParamTotal;
                                if (dst.keyParamCount < 20u) {
                                    MatProbeKeyParam& kp = dst.keyParams[dst.keyParamCount++];
                                    kp.arrIdx    = 3u;
                                    kp.subIdx    = *reinterpret_cast<const uint8_t*>(el + 0x10ULL);
                                    kp.regionIdx = *reinterpret_cast<const uint8_t*>(el + 0x11ULL);
                                    kp.paramHash = ph;
                                    kp.val64     = *reinterpret_cast<const uint64_t*>(el + 8ULL);
                                }
                            }
                        }
                    }
                    const uint64_t a12Offs[3] = { 0x68ULL, 0x78ULL, 0x88ULL };
                    for (int a = 2; a >= 0; --a) {
                        const uint32_t cap = *reinterpret_cast<const uint32_t*>(mi + a12Offs[a] + 0x00ULL);
                        const uint32_t cnt = *reinterpret_cast<const uint32_t*>(mi + a12Offs[a] + 0x04ULL);
                        const uintptr_t dp = *reinterpret_cast<const uintptr_t*>(mi + a12Offs[a] + 0x08ULL);
                        if (cnt == 0u || cnt > cap || cnt > 1024u || !ptrLooksValid(dp)) continue;
                        for (uint32_t k = 0; k < cnt; ++k) {
                            const uintptr_t el = dp + static_cast<uintptr_t>(k) * 12ULL;
                            const uint32_t ph = *reinterpret_cast<const uint32_t*>(el + 0ULL);
                            if (!isInterestingKeyParam(static_cast<uint8_t>(a), ph)) continue;
                            ++dst.keyParamTotal;
                            if (dst.keyParamCount < 20u) {
                                MatProbeKeyParam& kp = dst.keyParams[dst.keyParamCount++];
                                kp.arrIdx    = static_cast<uint8_t>(a);
                                kp.subIdx    = *reinterpret_cast<const uint8_t*>(el + 8ULL);
                                kp.regionIdx = *reinterpret_cast<const uint8_t*>(el + 9ULL);
                                kp.paramHash = ph;
                                kp.val64     = *reinterpret_cast<const uint32_t*>(el + 4ULL);
                            }
                        }
                    }
                }
            }
            const uint32_t probeLimit = (rCount > 0u) ? rCount : (matInst ? 8u : 0u);
            for (uint32_t r = 0; r < probeLimit; ++r) {
                if (r < rCount && ptrLooksValid(rPtr)) {
                    dst.regionHashes[r] = *reinterpret_cast<const uint32_t*>(rPtr + static_cast<uintptr_t>(r) * 16ULL);
                }
                if (matInst) {
                    dst.activeFinishes[r] = *reinterpret_cast<const uint32_t*>(matInst + 0x08ULL + static_cast<uintptr_t>(r) * 4ULL);
                    dst.subPresets[r]     = *reinterpret_cast<const uint32_t*>(matInst + 0x28ULL + static_cast<uintptr_t>(r) * 4ULL);
                }
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        std::memset(out, 0, sizeof(*out));
        return false;
    }
}

void logMaterialProbeOnce(uint32_t weaponHash, uint32_t kitHash, uintptr_t weaponObj, uintptr_t cweapon) {
    if (!g_verboseLog) return;
    const uint64_t key = (static_cast<uint64_t>(kitHash) << 32) ^ static_cast<uint64_t>(weaponObj);
    if (g_loggedMatProbe.size() >= kMaxDiagEntries || !g_loggedMatProbe.insert(key).second) return;

    const uintptr_t base = g_base.load(std::memory_order_acquire);
    MaterialProbePod pod{};
    if (!sehReadMaterialProbe(base, weaponObj, cweapon, &pod)) {
        logf(VISE_LOG_INFO, "[GoldWeaponCustomizer] [MatProbe] failed weapon=0x%08X kit=0x%08X", weaponHash, kitHash);
        return;
    }

    logf(VISE_LOG_INFO,
         "[GoldWeaponCustomizer] [MatProbe] weapon=0x%08X kit=0x%08X expanded=%u t0c=%u t0a=%u entries=%u",
         weaponHash, kitHash, pod.expandedCount, pod.t0cCount, pod.t0aCount, pod.entryCount);

    for (uint32_t i = 0; i < pod.t0cCount; ++i) {
        const auto& t = pod.t0c[i];
        logf(VISE_LOG_INFO,
             "[GoldWeaponCustomizer] [MatProbe]   T0C[%u] comp=0x%08X layer=%u finishId=0x%08X val2=0x%08X vtRva=0x%08X",
             i, t.compHash, static_cast<unsigned>(t.layer), t.finishId, t.val2, t.vtRva);
    }
    for (uint32_t i = 0; i < pod.t0aCount; ++i) {
        const auto& t = pod.t0a[i];
        logf(VISE_LOG_INFO,
             "[GoldWeaponCustomizer] [MatProbe]   T0A[%u] comp=0x%08X region=0x%08X layerMask=0x%08X",
             i, t.compHash, t.regionHash, t.layerMask);
    }
    for (uint32_t i = 0; i < pod.entryCount; ++i) {
        const auto& e = pod.entries[i];
        char rbuf[640];
        int pos = std::snprintf(rbuf, sizeof(rbuf),
            "[GoldWeaponCustomizer] [MatProbe]   E[%u] pk=0x%08X mdl=0x%08X f0=0x%08X m=%u b0=%u b15=%u ov=%u/%u/%u/%u regs=%u:",
            i, e.partKeyHash, e.modelHash, e.flagsF0, static_cast<unsigned>(e.hasMatInst),
            static_cast<unsigned>(e.hasBit0), static_cast<unsigned>(e.hasBit15),
            e.ovCounts[0], e.ovCounts[1], e.ovCounts[2], e.ovCounts[3], e.regionCount);
        const uint32_t logLimit = (e.regionCount > 0u) ? e.regionCount : (e.hasMatInst ? 8u : 0u);
        for (uint32_t r = 0; r < logLimit && pos > 0 && static_cast<size_t>(pos) < sizeof(rbuf) - 48; ++r) {
            if (e.regionCount == 0u && e.activeFinishes[r] == 0u && e.subPresets[r] == 0u) continue;
            if (e.subPresets[r] != 0u) {
                pos += std::snprintf(rbuf + pos, sizeof(rbuf) - static_cast<size_t>(pos),
                                     " [%u:0x%08X->0x%08X/sp=0x%08X]", r, e.regionHashes[r],
                                     e.activeFinishes[r], e.subPresets[r]);
            } else {
                pos += std::snprintf(rbuf + pos, sizeof(rbuf) - static_cast<size_t>(pos),
                                     " [%u:0x%08X->0x%08X]", r, e.regionHashes[r], e.activeFinishes[r]);
            }
        }
        logf(VISE_LOG_INFO, "%s", rbuf);
        if (e.keyParamCount > 0u) {
            char kbuf[896];
            int kpos = std::snprintf(kbuf, sizeof(kbuf), "[GoldWeaponCustomizer] [MatProbe]     ovKeys(%u/%u):",
                                     static_cast<unsigned>(e.keyParamCount),
                                     static_cast<unsigned>(e.keyParamTotal));
            for (uint8_t k = 0; k < e.keyParamCount && kpos > 0 && static_cast<size_t>(kpos) < sizeof(kbuf) - 96; ++k) {
                const auto& kp = e.keyParams[k];
                if (kp.arrIdx == 0u) {
                    float fv = 0.0f;
                    const uint32_t bits = static_cast<uint32_t>(kp.val64);
                    std::memcpy(&fv, &bits, sizeof(fv));
                    kpos += std::snprintf(kbuf + kpos, sizeof(kbuf) - static_cast<size_t>(kpos),
                                          " A0[r%u/s%u:0x%08X=%.3f]",
                                          static_cast<unsigned>(kp.regionIdx), static_cast<unsigned>(kp.subIdx),
                                          kp.paramHash, static_cast<double>(fv));
                } else if (kp.arrIdx == 3u) {
                    kpos += std::snprintf(kbuf + kpos, sizeof(kbuf) - static_cast<size_t>(kpos),
                                          " A3[r%u/s%u:0x%08X=0x%llX]",
                                          static_cast<unsigned>(kp.regionIdx), static_cast<unsigned>(kp.subIdx),
                                          kp.paramHash, static_cast<unsigned long long>(kp.val64));
                } else {
                    kpos += std::snprintf(kbuf + kpos, sizeof(kbuf) - static_cast<size_t>(kpos),
                                          " A%u[r%u/s%u:0x%08X=0x%08X]",
                                          static_cast<unsigned>(kp.arrIdx),
                                          static_cast<unsigned>(kp.regionIdx), static_cast<unsigned>(kp.subIdx),
                                          kp.paramHash, static_cast<uint32_t>(kp.val64));
                }
            }
            logf(VISE_LOG_INFO, "%s", kbuf);
        }
    }
}

// ============================================================================
// Seqlock publish / snapshot helpers (single script-thread writer, N readers)
// ============================================================================
void publishStatOverlay(const StatOverlayData& src) {
    const uint32_t s = g_statOverlayShared.seq.load(std::memory_order_relaxed);
    g_statOverlayShared.seq.store(s + 1u, std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_release);
    g_statOverlayShared.data = src;
    g_statOverlayShared.seq.store(s + 2u, std::memory_order_release);
}

void clearStatOverlay() {
    StatOverlayData empty{};
    publishStatOverlay(empty);
}

bool readStatOverlaySnapshot(StatOverlayData* out) {
    for (int tries = 0; tries < 2; ++tries) {
        const uint32_t s1 = g_statOverlayShared.seq.load(std::memory_order_acquire);
        if ((s1 & 1u) != 0u) continue;
        StatOverlayData tmp = g_statOverlayShared.data;
        std::atomic_thread_fence(std::memory_order_acquire);
        const uint32_t s2 = g_statOverlayShared.seq.load(std::memory_order_acquire);
        if (s1 == s2) {
            *out = tmp;
            return true;
        }
    }
    return false;
}

void publishThemeTargetSlot(const ThemeTargetEntry& entry) {
    if (!entry.weaponInfo || entry.kitHash == 0u || entry.kitNativeCount == 0u) return;

    const uint32_t s = g_themeTargetShared.seq.load(std::memory_order_relaxed);
    g_themeTargetShared.seq.store(s + 1u, std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_acq_rel);

    ThemeTargetTable& tbl = g_themeTargetShared.table;
    size_t idx = kMaxThemeTargetSlots;
    for (size_t i = 0; i < kMaxThemeTargetSlots; ++i) {
        if (tbl.slots[i].weaponInfo == entry.weaponInfo && tbl.slots[i].kitHash == entry.kitHash) {
            idx = i;
            break;
        }
    }
    if (idx == kMaxThemeTargetSlots) {
        idx = static_cast<size_t>(tbl.nextCursor % kMaxThemeTargetSlots);
        tbl.nextCursor = (tbl.nextCursor + 1u) % static_cast<uint32_t>(kMaxThemeTargetSlots);
    }
    tbl.slots[idx] = entry;

    g_themeTargetShared.seq.store(s + 2u, std::memory_order_release);
}

void clearTransientThemeTargets() {
    const uint32_t s = g_themeTargetShared.seq.load(std::memory_order_relaxed);
    g_themeTargetShared.seq.store(s + 1u, std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_acq_rel);

    ThemeTargetTable& tbl = g_themeTargetShared.table;
    for (size_t i = 0; i < kMaxThemeTargetSlots; ++i) {
        if (tbl.slots[i].kitHash != 0u && tbl.slots[i].exactKitNative == 0u) {
            tbl.slots[i] = {};
        }
    }

    g_themeTargetShared.seq.store(s + 2u, std::memory_order_release);
}

void clearAllThemeTargets() {
    const uint32_t s = g_themeTargetShared.seq.load(std::memory_order_relaxed);
    g_themeTargetShared.seq.store(s + 1u, std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_acq_rel);
    g_themeTargetShared.table = {};
    g_themeTargetShared.seq.store(s + 2u, std::memory_order_release);
}

bool sehReadSlotTableSummary(const void* slotTable, uintptr_t* outWeaponInfo,
                             uint32_t* outHashes, uint32_t* outCount) {
    *outWeaponInfo = 0;
    *outCount = 0;
    const uintptr_t st = reinterpret_cast<uintptr_t>(slotTable);
    if (!ptrLooksValid(st)) return false;
    __try {
        const uintptr_t wi = *reinterpret_cast<const uintptr_t*>(st + 0x00ULL);
        if (!ptrLooksValid(wi)) return false;
        const uint32_t cnt = *reinterpret_cast<const uint32_t*>(st + 0x1CULL);
        if (cnt == 0u || cnt > kMaxInlineWeaponComps) return false;
        const uintptr_t* comps = reinterpret_cast<const uintptr_t*>(st + 0x20ULL);
        uint32_t w = 0;
        for (uint32_t i = 0; i < cnt; ++i) {
            const uintptr_t c = comps[i];
            if (!ptrLooksValid(c)) continue;
            const uint32_t ch = *reinterpret_cast<const uint32_t*>(c + 0x20ULL);
            if (ch != 0u) outHashes[w++] = ch;
        }
        *outWeaponInfo = wi;
        *outCount = w;
        return w > 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *outWeaponInfo = 0;
        *outCount = 0;
        return false;
    }
}

bool findThemeTargetForSlotTable(const void* slotTable, uint32_t mode, ThemeTargetEntry* out) {
    uintptr_t wi = 0;
    uint32_t stHashes[kMaxInlineWeaponComps]{};
    uint32_t stCount = 0;
    if (!sehReadSlotTableSummary(slotTable, &wi, stHashes, &stCount)) return false;

    for (int tries = 0; tries < 2; ++tries) {
        const uint32_t s1 = g_themeTargetShared.seq.load(std::memory_order_acquire);
        if ((s1 & 1u) != 0u) continue;

        size_t   bestIdx     = kMaxThemeTargetSlots;
        uint32_t bestScore   = 0;
        uint32_t bestKnCount = 1;
        bool     bestExact   = false;

        for (size_t i = 0; i < kMaxThemeTargetSlots; ++i) {
            const ThemeTargetEntry& cand = g_themeTargetShared.table.slots[i];
            if (cand.weaponInfo != wi || cand.kitHash == 0u) continue;

            uint32_t knCount = cand.kitNativeCount;
            if (knCount == 0u || knCount > kMaxInlineWeaponComps) continue;

            uint32_t matchedKit = 0;
            for (uint32_t k = 0; k < knCount; ++k) {
                const uint32_t kh = cand.kitNativeHashes[k];
                for (uint32_t j = 0; j < stCount; ++j) {
                    if (stHashes[j] == kh) {
                        ++matchedKit;
                        break;
                    }
                }
            }

            const bool isExact = (cand.exactKitNative != 0u);
            if (isExact) {
                if (matchedKit != knCount) continue;
            } else {
                // Transient pre-ApplyCompReq window: require strict majority (>50%) of kit-native
                // components plus at least one active Tier-1/Tier-2 target present in slotTable.
                if (matchedKit == 0u || matchedKit * 2u <= knCount) continue;
                bool hasTarget = false;
                uint32_t t1c = cand.tier1Count;
                if (t1c > kMaxTier1Hashes) t1c = static_cast<uint32_t>(kMaxTier1Hashes);
                for (uint32_t k = 0; k < t1c && !hasTarget; ++k) {
                    for (uint32_t j = 0; j < stCount; ++j) {
                        if (stHashes[j] == cand.tier1Hashes[k]) { hasTarget = true; break; }
                    }
                }
                if (!hasTarget && mode >= 2u) {
                    uint32_t t2c = cand.tier2Count;
                    if (t2c > kMaxTier2Hashes) t2c = static_cast<uint32_t>(kMaxTier2Hashes);
                    for (uint32_t k = 0; k < t2c && !hasTarget; ++k) {
                        for (uint32_t j = 0; j < stCount; ++j) {
                            if (stHashes[j] == cand.tier2Hashes[k]) { hasTarget = true; break; }
                        }
                    }
                }
                if (!hasTarget) continue;
            }

            const bool betterRatio =
                (static_cast<uint64_t>(matchedKit) * bestKnCount > static_cast<uint64_t>(bestScore) * knCount) ||
                (static_cast<uint64_t>(matchedKit) * bestKnCount == static_cast<uint64_t>(bestScore) * knCount &&
                 matchedKit > bestScore);
            if (bestIdx == kMaxThemeTargetSlots ||
                (isExact && !bestExact) ||
                (isExact == bestExact && betterRatio)) {
                bestIdx     = i;
                bestScore   = matchedKit;
                bestKnCount = knCount;
                bestExact   = isExact;
            }
        }

        ThemeTargetEntry tmp{};
        const bool found = (bestIdx < kMaxThemeTargetSlots);
        if (found) {
            tmp = g_themeTargetShared.table.slots[bestIdx];
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        const uint32_t s2 = g_themeTargetShared.seq.load(std::memory_order_acquire);
        if (s1 == s2) {
            if (found) *out = tmp;
            return found;
        }
    }
    return false;
}

void publishThemeDiag(const ThemeDiagData& diag) {
    // Non-blocking try-lock: Pass-4 may be invoked from concurrent threads; drop diag on contention.
    if (g_themeDiagShared.writeLock.test_and_set(std::memory_order_acquire)) {
        return;
    }
    const uint32_t s = g_themeDiagShared.seq.load(std::memory_order_relaxed);
    g_themeDiagShared.seq.store(s + 1u, std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_release);
    g_themeDiagShared.data = diag;
    g_themeDiagShared.seq.store(s + 2u, std::memory_order_release);
    g_themeDiagShared.writeLock.clear(std::memory_order_release);
}

bool pollThemeDiag(ThemeDiagData* out, uint32_t* ioLastSeq) {
    const uint32_t s1 = g_themeDiagShared.seq.load(std::memory_order_acquire);
    if ((s1 & 1u) != 0u || s1 == 0u || s1 == *ioLastSeq) return false;
    ThemeDiagData tmp = g_themeDiagShared.data;
    std::atomic_thread_fence(std::memory_order_acquire);
    const uint32_t s2 = g_themeDiagShared.seq.load(std::memory_order_acquire);
    if (s1 == s2) {
        *out = tmp;
        *ioLastSeq = s2;
        return true;
    }
    return false;
}

// ============================================================================
// Pure-POD SEH helpers for Path-1 Stat Overlay & Plan-B Theme Matching
// ============================================================================
uintptr_t sehResolveCompInfoByHash(uintptr_t base, uint32_t compHash) {
    if (!base || compHash == 0) return 0;
    __try {
        auto reqAddHash = reinterpret_cast<ReqAddHashFn>(base + kRvaAddHashToReq);
        WeaponCompRequest req;
        req.reset();
        reqAddHash(&req, compHash);
        if (req.add_count != 1u) return 0;
        uintptr_t comp = reinterpret_cast<uintptr_t>(req.add_items[0]);
        if (!ptrLooksValid(comp)) return 0;
        if (*reinterpret_cast<const uint32_t*>(comp + 0x20) != compHash) return 0;
        uintptr_t compData = *reinterpret_cast<const uintptr_t*>(comp + 0x10);
        if (!ptrLooksValid(compData)) return 0;
        return comp;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool sehReadExpandedCompHashes(uintptr_t cweapon, uint32_t* outHashes, uint32_t maxOut, uint32_t* outCount) {
    *outCount = 0;
    if (!ptrLooksValid(cweapon)) return false;
    __try {
        uint32_t n = *reinterpret_cast<const uint32_t*>(cweapon + 0x44);
        if (n > kMaxInlineWeaponComps) n = kMaxInlineWeaponComps;
        const uintptr_t* arr = reinterpret_cast<const uintptr_t*>(cweapon + 0x48);
        uint32_t w = 0;
        for (uint32_t i = 0; i < n && w < maxOut; ++i) {
            uintptr_t comp = arr[i];
            if (!ptrLooksValid(comp)) continue;
            uint32_t ch = *reinterpret_cast<const uint32_t*>(comp + 0x20);
            if (ch != 0) outHashes[w++] = ch;
        }
        *outCount = w;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *outCount = 0;
        return false;
    }
}

uint8_t sehEvalExtraStatComps(uintptr_t base, uintptr_t cweapon, const StatOverlayData* snap,
                              void* key, void* visitor) {
    if (!base || !ptrLooksValid(cweapon) || !snap || !key || !visitor) return 0;
    __try {
        // Strict float-visitor-only filter: never forward u32/hash or vec4 VFX/IK/audio queries
        if (!ptrLooksValid(reinterpret_cast<uintptr_t>(visitor))) return 0;
        const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(visitor);
        if (vt != base + kRvaFloatVisitorVtable) return 0;
        const uint64_t tag = *reinterpret_cast<const uint64_t*>(reinterpret_cast<uintptr_t>(visitor) + 0x08ULL);
        if (tag != kFloatVisitorTag) return 0;

        // Verify CWeaponInfo* matches so recycled CWeapon heap addresses cannot mis-match
        const uintptr_t wi = *reinterpret_cast<const uintptr_t*>(cweapon + 0x28);
        if (wi != snap->weaponInfo) return 0;

        // Read live CWeapon+0x44/+0x48 to eliminate any transient double-stacking window between polls
        uint32_t liveCount = *reinterpret_cast<const uint32_t*>(cweapon + 0x44);
        if (liveCount > kMaxInlineWeaponComps) liveCount = kMaxInlineWeaponComps;
        const uintptr_t* liveComps = reinterpret_cast<const uintptr_t*>(cweapon + 0x48);

        auto compLoop = reinterpret_cast<StatCompLoopFn>(base + kRvaStatCompLoop);
        uint8_t anyHit = 0;
        const uint32_t cnt = (snap->compCount <= 2u) ? snap->compCount : 2u;
        for (uint32_t i = 0; i < cnt; ++i) {
            const uintptr_t comp = snap->comps[i];
            if (!ptrLooksValid(comp)) continue;
            bool alreadyInLive = false;
            for (uint32_t j = 0; j < liveCount; ++j) {
                if (liveComps[j] == comp) {
                    alreadyInLive = true;
                    break;
                }
            }
            if (alreadyInLive) continue;
            const uintptr_t compData = *reinterpret_cast<const uintptr_t*>(comp + 0x10);
            if (!ptrLooksValid(compData)) continue;
            const uint32_t modCount = *reinterpret_cast<const uint32_t*>(compData + 0x14);
            const uintptr_t modArr  = *reinterpret_cast<const uintptr_t*>(compData + 0x18);
            if (modCount == 0 || modCount > 128u || !ptrLooksValid(modArr)) continue;
            anyHit |= compLoop(modCount, modArr, key, visitor);
        }
        return static_cast<uint8_t>(anyHit & 1u);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool containsU32(const uint32_t* arr, uint32_t count, uint32_t val) {
    for (uint32_t i = 0; i < count; ++i) {
        if (arr[i] == val) return true;
    }
    return false;
}

// Lens / glass / reticle finishes that must NEVER be selected as a dominant theme finish,
// even if they carry material overrides.
bool isLensOrGlassFinish(uint32_t fid) {
    switch (fid) {
        case 0x5A1301EBu: // Optic lens / glass / reticle
        case 0x6C70C9A5u: // Optic lens / glass
        case 0x0F2808F4u: // Optic lens / reticle
            return true;
        default:
            return false;
    }
}

// Finishes that are generic default dark/black/neutral and must NEVER be selected
// as a gold weapon's dominant theme finish unless they carry active visual overrides.
bool isGenericNonThemeFinish(uint32_t fid) {
    switch (fid) {
        case 0x00000000u:
        case 0x1E336B0Fu: // Generic matte black / dark polymer
        case 0x5314E067u: // Default optic housing black
        case 0x8AD09FDBu: // Default optic secondary accent
        case 0xD7B9A9BDu: // Generic dark hardware
        case 0x135C551Du: // Generic black polymer / accent
        case 0x9C88FC94u: // Generic dark hardware
        case 0x3346E0D6u: // Default attachment housing black
        case 0xDB7726E8u: // Default attachment secondary dark
        case 0x9B5813D8u: // Default attachment tertiary dark
        case 0x662FA980u: // Default accessory black
        case 0xC3C9C19Du: // Default small hardware
        case 0xD85C3DA0u: // Shared dark metallic neutral
            return true;
        default:
            return false;
    }
}

// Conservative allowlist of confirmed default-black / unpainted attachment outer-shell finishes.
// Strictly gated at call site by !regionHasPass4PaintOverride(dstMatInst, r) so any attachment
// that already received a native Pass-4 tint/camo override is NEVER overwritten.
bool isDefaultBlackShellFinish(uint32_t fid) {
    switch (fid) {
        case 0x1E336B0Fu: // Default suppressor / polymer / dark attachment matte black
        case 0x5314E067u: // Default optic outer housing matte black
        case 0x8AD09FDBu: // Default optic secondary housing dark trim
        case 0x3346E0D6u: // Default light/laser/foregrip outer housing
        case 0xDB7726E8u: // Default light/laser/foregrip shell part 2
        case 0x9B5813D8u: // Default light/laser/foregrip shell part 3
        case 0xD7B9A9BDu: // Default dark matte attachment hardware / laser body
        case 0x9C88FC94u: // Default dark attachment hardware
        case 0x662FA980u: // Default dark accessory shell
        case 0xD85C3DA0u: // Default unpainted dark-metallic extended magazine / muzzle shell
        case 0x294822EAu: // Default unpainted matte dark charcoal laser / mag shell
        case 0x1553EBDFu: // Default unpainted dark polymer holo/optic shell trim
            return true;
        default:
            return false;
    }
}

// Non-shell functional regions (lenses, reticles, glass, rubber trims) strictly excluded from Plan B.
bool isProtectedFunctionalRegion(uint32_t regionHash) {
    switch (regionHash) {
        case 0x00000000u: // Unnamed glass / emissive / internal sub-mesh
        case 0xD24D7694u: // Optic lens / reticle region 6
        case 0x2438FD5Au: // Optic lens / reticle region 7
        case 0x9679E93Au: // Shared attachment invariant rubber / trim region
            return true;
        default:
            return false;
    }
}

// Custom RGB / palette parameter hashes preserved by 0x035DF460 when clearAll == 0.
// Disassembly of 0x05882800 & 0x017CBB00 proves these encode entity/asset RGB (R/G/B) and palette/tint.
bool isCustomColorMatParam(uint32_t paramHash) {
    switch (paramHash) {
        case 0xA0C31B78u: // R channel float [0,1]
        case 0xDEB59310u: // G channel float [0,1]
        case 0xCC2BA0A3u: // B channel float [0,1]
        case 0xDF293CA1u: // Palette / tint param
        case 0xDEB5930Fu: // Adjacent color param
            return true;
        default:
            return false;
    }
}

// Returns true if an ABGR 0xF574261B tint color is genuinely colored or bright,
// rather than an unpainted asset Table-2 default dark grey / black (e.g. 0xFF1F1F1F..0xFF494949).
bool isColoredOrBrightTintAbgr(uint32_t abgr) {
    const uint32_t r  = abgr & 0xFFu;
    const uint32_t g  = (abgr >> 8) & 0xFFu;
    const uint32_t b  = (abgr >> 16) & 0xFFu;
    const uint32_t mx = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
    const uint32_t mn = (r < g) ? ((r < b) ? r : b) : ((g < b) ? g : b);
    return (mx > 0x60u) || ((mx - mn) > 0x18u);
}

// Exact Pass-4 camo / tint / paint-layer parameter hashes written by 0x012102A0
// (via 0x05743910 overlay, 0x035E08F0 4-slot layer, and 0x01211C40 tint pair).
// For 0xF574261B (also pre-baked as dark grey/black on unpainted Table-2 assets), require
// genuine color/brightness so default-black optics/lasers/mags are not falsely protected.
bool isPass4PaintParam(int arrIdx, uint32_t paramHash, uint64_t val64) {
    if (arrIdx == 1) {
        if (paramHash == 0xDC2F61DAu || paramHash == 0x587B7F6Du) return true;
        if (paramHash == 0xF574261Bu) return isColoredOrBrightTintAbgr(static_cast<uint32_t>(val64));
        return false;
    }
    if (arrIdx == 2) {
        return paramHash == 0x2E48AAF6u || paramHash == 0x59303DA7u;
    }
    if (arrIdx == 3) {
        return (paramHash == 0xF4F6BFCCu || paramHash == 0xD2B598E5u) && (val64 != 0ULL);
    }
    return false;
}

// Returns true if matInst region r (0..7) carries an active Pass-4 camo/tint/layer override.
// Fails closed (returns true) if an override vector header looks corrupt or exceeds scan bounds.
bool regionHasPass4PaintOverride(uintptr_t matInst, uint32_t r) {
    if (!ptrLooksValid(matInst) || r >= 8u) return false;
    constexpr uint32_t kMaxArrScan = 1024u;
    // Array 1 (+0x78) and Array 2 (+0x88), stride 0x0C
    const uint64_t arr12Offs[2] = { 0x78ULL, 0x88ULL };
    for (int idx = 0; idx < 2; ++idx) {
        const int arrIdx = idx + 1;
        const uint32_t cap = *reinterpret_cast<const uint32_t*>(matInst + arr12Offs[idx] + 0x00ULL);
        const uint32_t cnt = *reinterpret_cast<const uint32_t*>(matInst + arr12Offs[idx] + 0x04ULL);
        if (cnt == 0u) continue;
        if (cnt > cap || cnt > kMaxArrScan) return true;
        const uintptr_t data = *reinterpret_cast<const uintptr_t*>(matInst + arr12Offs[idx] + 0x08ULL);
        if (!ptrLooksValid(data)) return true;
        for (uint32_t i = 0; i < cnt; ++i) {
            const uintptr_t elem = data + static_cast<uintptr_t>(i) * 12ULL;
            if (*reinterpret_cast<const uint8_t*>(elem + 9ULL) != static_cast<uint8_t>(r)) continue;
            const uint32_t ph = *reinterpret_cast<const uint32_t*>(elem + 0ULL);
            const uint32_t uv = *reinterpret_cast<const uint32_t*>(elem + 4ULL);
            if (isPass4PaintParam(arrIdx, ph, static_cast<uint64_t>(uv))) {
                return true;
            }
        }
    }
    // Array 3 (+0x98 cap/+0x9C cnt/+0xA0 ptr, stride 0x18)
    const uint32_t cap3 = *reinterpret_cast<const uint32_t*>(matInst + 0x98ULL);
    const uint32_t cnt3 = *reinterpret_cast<const uint32_t*>(matInst + 0x9CULL);
    if (cnt3 > 0u) {
        if (cnt3 > cap3 || cnt3 > kMaxArrScan) return true;
        const uintptr_t data3 = *reinterpret_cast<const uintptr_t*>(matInst + 0xA0ULL);
        if (!ptrLooksValid(data3)) return true;
        for (uint32_t i = 0; i < cnt3; ++i) {
            const uintptr_t elem = data3 + static_cast<uintptr_t>(i) * 24ULL;
            if (*reinterpret_cast<const uint8_t*>(elem + 0x11ULL) != static_cast<uint8_t>(r)) continue;
            const uint32_t ph = *reinterpret_cast<const uint32_t*>(elem + 0ULL);
            const uint64_t uv = *reinterpret_cast<const uint64_t*>(elem + 8ULL);
            if (isPass4PaintParam(3, ph, uv)) {
                return true;
            }
        }
    }
    return false;
}

// Scores a body (matInst, r) candidate for representative visual finish snapshot selection.
// Strongly prefers regions carrying active camo textures, Pass-4 tint/layer params, custom RGB/palette,
// subPresetId, and receiver parts so multi-region bodies do not pick an undecorated sub-region.
uint32_t scoreBodyRegionCandidate(uintptr_t matInst, uint32_t r, bool isReceiver) {
    if (!ptrLooksValid(matInst) || r >= 8u) return 0u;
    uint32_t score = isReceiver ? 10u : 0u;
    if (*reinterpret_cast<const uint32_t*>(matInst + 0x28ULL + static_cast<uintptr_t>(r) * 4ULL) != 0u) {
        score += 20u;
    }
    constexpr uint32_t kMaxArrScan = 1024u;
    bool hasCamoTex = false;
    bool hasPass4Color = false;
    bool hasCustomRgb = false;
    uint32_t regEntries = 0u;

    const uint64_t arr12Offs[3] = { 0x68ULL, 0x78ULL, 0x88ULL };
    for (int a = 0; a < 3; ++a) {
        const uint32_t cap = *reinterpret_cast<const uint32_t*>(matInst + arr12Offs[a] + 0x00ULL);
        const uint32_t cnt = *reinterpret_cast<const uint32_t*>(matInst + arr12Offs[a] + 0x04ULL);
        if (cnt == 0u) continue;
        if (cnt > cap || cnt > kMaxArrScan) return 0u;
        const uintptr_t data = *reinterpret_cast<const uintptr_t*>(matInst + arr12Offs[a] + 0x08ULL);
        if (!ptrLooksValid(data)) return 0u;
        for (uint32_t i = 0; i < cnt; ++i) {
            const uintptr_t elem = data + static_cast<uintptr_t>(i) * 12ULL;
            if (*reinterpret_cast<const uint8_t*>(elem + 9ULL) != static_cast<uint8_t>(r)) continue;
            ++regEntries;
            const uint32_t ph = *reinterpret_cast<const uint32_t*>(elem + 0ULL);
            const uint32_t uv = *reinterpret_cast<const uint32_t*>(elem + 4ULL);
            if (isPass4PaintParam(a, ph, static_cast<uint64_t>(uv))) hasPass4Color = true;
            if (a < 2 && isCustomColorMatParam(ph)) hasCustomRgb = true;
        }
    }
    const uint32_t cap3 = *reinterpret_cast<const uint32_t*>(matInst + 0x98ULL);
    const uint32_t cnt3 = *reinterpret_cast<const uint32_t*>(matInst + 0x9CULL);
    if (cnt3 > 0u) {
        if (cnt3 > cap3 || cnt3 > kMaxArrScan) return 0u;
        const uintptr_t data3 = *reinterpret_cast<const uintptr_t*>(matInst + 0xA0ULL);
        if (!ptrLooksValid(data3)) return 0u;
        for (uint32_t i = 0; i < cnt3; ++i) {
            const uintptr_t elem = data3 + static_cast<uintptr_t>(i) * 24ULL;
            if (*reinterpret_cast<const uint8_t*>(elem + 0x11ULL) != static_cast<uint8_t>(r)) continue;
            ++regEntries;
            const uint32_t ph = *reinterpret_cast<const uint32_t*>(elem + 0ULL);
            const uint64_t uv = *reinterpret_cast<const uint64_t*>(elem + 8ULL);
            if (isPass4PaintParam(3, ph, uv)) hasCamoTex = true;
        }
    }

    if (hasCamoTex)    score += 100u;
    if (hasPass4Color) score += 40u;
    if (hasCustomRgb)  score += 30u;
    score += (regEntries < 9u) ? regEntries : 9u;
    return score;
}

struct MatOvFloatItem { uint32_t paramHash; float val; uint8_t subIdx; };
struct MatOvU32Item   { uint32_t paramHash; uint32_t val; uint8_t subIdx; };
struct MatOvU64Item   { uint32_t paramHash; uint64_t val; uint8_t subIdx; };

constexpr uint32_t kSnapMaxA0 = 96u; // 4-slot layer (48) + UV/angle + RGB/custom floats
constexpr uint32_t kSnapMaxA1 = 64u;
constexpr uint32_t kSnapMaxA2 = 32u;
constexpr uint32_t kSnapMaxA3 = 16u;
constexpr uint32_t kOverlayCamoParamHash = 0xF4F6BFCCu; // Array-3 overlay handle controlling matInst bit 0

struct RegionVisualSnapshot {
    uint32_t       subPreset;
    uint8_t        bit0;
    uint8_t        hasOv;
    uint8_t        truncated;
    uint8_t        hasDecorOv; // 1 if subPreset!=0 or any Pass-4 camo/tint or custom RGB/palette entry is present
    uint32_t       a0Count;
    MatOvFloatItem a0[kSnapMaxA0];
    uint32_t       a1Count;
    MatOvU32Item   a1[kSnapMaxA1];
    uint32_t       a2Count;
    MatOvU32Item   a2[kSnapMaxA2];
    uint32_t       a3Count;
    MatOvU64Item   a3[kSnapMaxA3];
};
static_assert(sizeof(RegionVisualSnapshot) <= 4096, "RegionVisualSnapshot stack budget exceeded");

// Snapshots ALL override entries for region srcR across Arrays 0..3 (including the 5 custom RGB/palette
// params preserved by 0x035DF460) so replaying onto dstR transfers the complete visual appearance.
void snapshotRegionVisualOverrides(uintptr_t srcMatInst, uint32_t srcR, RegionVisualSnapshot* out) {
    std::memset(out, 0, sizeof(*out));
    if (!ptrLooksValid(srcMatInst) || srcR >= 8u) return;

    out->subPreset = *reinterpret_cast<const uint32_t*>(srcMatInst + 0x28ULL + static_cast<uintptr_t>(srcR) * 4ULL);
    const bool srcBit0 = ((*reinterpret_cast<const uint32_t*>(srcMatInst + 0x04ULL) & 1u) != 0u);
    if (out->subPreset != 0u) {
        out->hasOv = 1u;
        out->hasDecorOv = 1u;
    }

    constexpr uint32_t kMaxArrScan = 1024u;
    // Array 0 (float -- includes R/G/B custom color params 0xA0C31B78/0xDEB59310/0xCC2BA0A3)
    {
        const uint32_t cap = *reinterpret_cast<const uint32_t*>(srcMatInst + 0x68ULL);
        const uint32_t cnt = *reinterpret_cast<const uint32_t*>(srcMatInst + 0x6CULL);
        if (cnt > 0u) {
            const uintptr_t data = *reinterpret_cast<const uintptr_t*>(srcMatInst + 0x70ULL);
            if (cnt > cap || cnt > kMaxArrScan || !ptrLooksValid(data)) {
                out->truncated = 1u;
                return;
            }
            for (uint32_t i = 0; i < cnt; ++i) {
                const uintptr_t elem = data + static_cast<uintptr_t>(i) * 12ULL;
                if (*reinterpret_cast<const uint8_t*>(elem + 9ULL) != static_cast<uint8_t>(srcR)) continue;
                const uint32_t ph = *reinterpret_cast<const uint32_t*>(elem + 0ULL);
                if (out->a0Count >= kSnapMaxA0) {
                    out->truncated = 1u;
                    return;
                }
                float fv = 0.0f;
                std::memcpy(&fv, reinterpret_cast<const void*>(elem + 4ULL), sizeof(fv));
                out->a0[out->a0Count++] = { ph, fv, *reinterpret_cast<const uint8_t*>(elem + 8ULL) };
                out->hasOv = 1u;
                if (isCustomColorMatParam(ph)) out->hasDecorOv = 1u;
            }
        }
    }
    // Array 1 (u32 tints/colors -- includes palette/tint param 0xDF293CA1)
    {
        const uint32_t cap = *reinterpret_cast<const uint32_t*>(srcMatInst + 0x78ULL);
        const uint32_t cnt = *reinterpret_cast<const uint32_t*>(srcMatInst + 0x7CULL);
        if (cnt > 0u) {
            const uintptr_t data = *reinterpret_cast<const uintptr_t*>(srcMatInst + 0x80ULL);
            if (cnt > cap || cnt > kMaxArrScan || !ptrLooksValid(data)) {
                out->truncated = 1u;
                return;
            }
            for (uint32_t i = 0; i < cnt; ++i) {
                const uintptr_t elem = data + static_cast<uintptr_t>(i) * 12ULL;
                if (*reinterpret_cast<const uint8_t*>(elem + 9ULL) != static_cast<uint8_t>(srcR)) continue;
                const uint32_t ph = *reinterpret_cast<const uint32_t*>(elem + 0ULL);
                if (out->a1Count >= kSnapMaxA1) {
                    out->truncated = 1u;
                    return;
                }
                const uint32_t uv = *reinterpret_cast<const uint32_t*>(elem + 4ULL);
                out->a1[out->a1Count++] = { ph, uv, *reinterpret_cast<const uint8_t*>(elem + 8ULL) };
                out->hasOv = 1u;
                if (isPass4PaintParam(1, ph, static_cast<uint64_t>(uv)) || isCustomColorMatParam(ph)) {
                    out->hasDecorOv = 1u;
                }
            }
        }
    }
    // Array 2 (u32 enums/hashes)
    {
        const uint32_t cap = *reinterpret_cast<const uint32_t*>(srcMatInst + 0x88ULL);
        const uint32_t cnt = *reinterpret_cast<const uint32_t*>(srcMatInst + 0x8CULL);
        if (cnt > 0u) {
            const uintptr_t data = *reinterpret_cast<const uintptr_t*>(srcMatInst + 0x90ULL);
            if (cnt > cap || cnt > kMaxArrScan || !ptrLooksValid(data)) {
                out->truncated = 1u;
                return;
            }
            for (uint32_t i = 0; i < cnt; ++i) {
                const uintptr_t elem = data + static_cast<uintptr_t>(i) * 12ULL;
                if (*reinterpret_cast<const uint8_t*>(elem + 9ULL) != static_cast<uint8_t>(srcR)) continue;
                if (out->a2Count >= kSnapMaxA2) {
                    out->truncated = 1u;
                    return;
                }
                const uint32_t ph = *reinterpret_cast<const uint32_t*>(elem + 0ULL);
                const uint32_t uv = *reinterpret_cast<const uint32_t*>(elem + 4ULL);
                out->a2[out->a2Count++] = { ph, uv, *reinterpret_cast<const uint8_t*>(elem + 8ULL) };
                out->hasOv = 1u;
                if (isPass4PaintParam(2, ph, static_cast<uint64_t>(uv))) out->hasDecorOv = 1u;
            }
        }
    }
    // Array 3 (u64 camo/texture handles)
    bool srcRegionHasOverlayTex = false;
    {
        const uint32_t cap = *reinterpret_cast<const uint32_t*>(srcMatInst + 0x98ULL);
        const uint32_t cnt = *reinterpret_cast<const uint32_t*>(srcMatInst + 0x9CULL);
        if (cnt > 0u) {
            const uintptr_t data = *reinterpret_cast<const uintptr_t*>(srcMatInst + 0xA0ULL);
            if (cnt > cap || cnt > kMaxArrScan || !ptrLooksValid(data)) {
                out->truncated = 1u;
                return;
            }
            for (uint32_t i = 0; i < cnt; ++i) {
                const uintptr_t elem = data + static_cast<uintptr_t>(i) * 24ULL;
                if (*reinterpret_cast<const uint8_t*>(elem + 0x11ULL) != static_cast<uint8_t>(srcR)) continue;
                if (out->a3Count >= kSnapMaxA3) {
                    out->truncated = 1u;
                    return;
                }
                const uint32_t ph = *reinterpret_cast<const uint32_t*>(elem + 0ULL);
                const uint64_t uv = *reinterpret_cast<const uint64_t*>(elem + 8ULL);
                if (ph == kOverlayCamoParamHash && uv != 0ULL) {
                    srcRegionHasOverlayTex = true;
                }
                out->a3[out->a3Count++] = { ph, uv, *reinterpret_cast<const uint8_t*>(elem + 0x10ULL) };
                out->hasOv = 1u;
                if (isPass4PaintParam(3, ph, uv)) out->hasDecorOv = 1u;
            }
        }
    }
    // Only propagate matInst-wide bit 0 if srcR itself carries the 0xF4F6BFCC overlay handle.
    out->bit0 = (srcBit0 && srcRegionHasOverlayTex) ? 1u : 0u;
}

uint32_t replayRegionVisualOverrides(uintptr_t base, void* dstMatInst, uint32_t dstR,
                                     const RegionVisualSnapshot& snap) {
    if (!dstMatInst || dstR >= 8u || snap.truncated != 0u) return 0u;
    if (!g_matOverrideSettersOk.load(std::memory_order_acquire)) return 0u;

    uint32_t applied = 0u;
    if (snap.subPreset != 0u) {
        *reinterpret_cast<uint32_t*>(reinterpret_cast<uintptr_t>(dstMatInst) + 0x28ULL + static_cast<uintptr_t>(dstR) * 4ULL) =
            snap.subPreset;
        ++applied;
    }
    if (snap.bit0 != 0u) {
        auto setMatFlagBit = reinterpret_cast<SetMatFlagBitFn>(base + kRvaSetMatFlagBit);
        setMatFlagBit(dstMatInst, 0);
    }

    auto setA0 = reinterpret_cast<SetMatFloatParamFn>(base + kRvaSetMatFloatParam);
    auto setA1 = reinterpret_cast<SetMatU32ParamFn>(base + kRvaSetMatU32A1Param);
    auto setA2 = reinterpret_cast<SetMatU32ParamFn>(base + kRvaSetMatU32A2Param);
    auto setA3 = reinterpret_cast<SetMatU64ParamFn>(base + kRvaSetMatU64A3Param);

    for (uint32_t i = 0; i < snap.a0Count; ++i) {
        setA0(dstMatInst, snap.a0[i].paramHash, snap.a0[i].val, static_cast<uint32_t>(snap.a0[i].subIdx), dstR, 1u);
        ++applied;
    }
    for (uint32_t i = 0; i < snap.a1Count; ++i) {
        setA1(dstMatInst, snap.a1[i].paramHash, snap.a1[i].val, static_cast<uint32_t>(snap.a1[i].subIdx), dstR, 1u);
        ++applied;
    }
    for (uint32_t i = 0; i < snap.a2Count; ++i) {
        setA2(dstMatInst, snap.a2[i].paramHash, snap.a2[i].val, static_cast<uint32_t>(snap.a2[i].subIdx), dstR, 1u);
        ++applied;
    }
    for (uint32_t i = 0; i < snap.a3Count; ++i) {
        setA3(dstMatInst, snap.a3[i].paramHash, snap.a3[i].val, static_cast<uint32_t>(snap.a3[i].subIdx), dstR, 1u);
        ++applied;
    }
    return applied;
}

bool buildStrippedSlotTable(const void* slotTable, const uint32_t* stripHashes, uint32_t stripCount,
                            SlotTableCopy* outCopy, uint32_t* outRemoved) {
    *outRemoved = 0;
    if (!ptrLooksValid(reinterpret_cast<uintptr_t>(slotTable))) return false;
    const uintptr_t st = reinterpret_cast<uintptr_t>(slotTable);
    const uint32_t origCount = *reinterpret_cast<const uint32_t*>(st + 0x1C);
    if (origCount == 0 || origCount > kMaxInlineWeaponComps) return false;

    std::memcpy(outCopy, slotTable, 0x20);
    outCopy->cap = kMaxInlineWeaponComps;
    uint32_t kept = 0;
    const uintptr_t* origComps = reinterpret_cast<const uintptr_t*>(st + 0x20);
    for (uint32_t i = 0; i < origCount; ++i) {
        const uintptr_t comp = origComps[i];
        bool remove = false;
        if (ptrLooksValid(comp)) {
            const uint32_t ch = *reinterpret_cast<const uint32_t*>(comp + 0x20);
            if (containsU32(stripHashes, stripCount, ch)) {
                remove = true;
            }
        }
        if (remove) {
            ++(*outRemoved);
        } else {
            outCopy->comps[kept++] = comp;
        }
    }
    outCopy->count = kept;
    return true;
}

void sehApplyThemeMatchPostPass4(uintptr_t base, void* weaponModelDesc, void* slotTable,
                                 void* modelArray, const ThemeTargetEntry* target, uint32_t mode) {
    if (!base || !target || mode == 0u) return;
    if (!ptrLooksValid(reinterpret_cast<uintptr_t>(weaponModelDesc)) ||
        !ptrLooksValid(reinterpret_cast<uintptr_t>(slotTable)) ||
        !ptrLooksValid(reinterpret_cast<uintptr_t>(modelArray))) {
        return;
    }

    __try {
        // Guard against stale slotTable pointer reuse
        if (*reinterpret_cast<const uintptr_t*>(slotTable) != target->weaponInfo) return;

        uint32_t tier1Hashes[kMaxTier1Hashes];
        uint32_t tier1Count = 0;
        uint32_t tier2Hashes[kMaxTier2Hashes];
        uint32_t tier2Count = 0;
        uint32_t allAddedHashes[kMaxTier1Hashes + kMaxTier2Hashes * 2u];
        uint32_t allAddedCount = 0;

        const uint32_t t1Cnt = (target->tier1Count <= kMaxTier1Hashes) ? target->tier1Count : static_cast<uint32_t>(kMaxTier1Hashes);
        const uint32_t t2Cnt = (target->tier2Count <= kMaxTier2Hashes) ? target->tier2Count : static_cast<uint32_t>(kMaxTier2Hashes);
        const uint32_t oCnt  = (target->otherCount <= kMaxTier2Hashes) ? target->otherCount : static_cast<uint32_t>(kMaxTier2Hashes);

        for (uint32_t i = 0; i < t1Cnt; ++i) {
            tier1Hashes[tier1Count++] = target->tier1Hashes[i];
            allAddedHashes[allAddedCount++] = target->tier1Hashes[i];
        }
        for (uint32_t i = 0; i < t2Cnt; ++i) {
            allAddedHashes[allAddedCount++] = target->tier2Hashes[i];
            if (mode >= 2u) {
                tier2Hashes[tier2Count++] = target->tier2Hashes[i];
            }
        }
        for (uint32_t i = 0; i < oCnt; ++i) {
            allAddedHashes[allAddedCount++] = target->otherHashes[i];
        }
        if (tier1Count == 0u && tier2Count == 0u) return;

        SlotTableCopy strippedT1{};
        uint32_t removedT1 = 0;
        const bool haveStrippedT1 =
            (tier1Count > 0u) &&
            buildStrippedSlotTable(slotTable, tier1Hashes, tier1Count, &strippedT1, &removedT1) &&
            (removedT1 > 0u);

        SlotTableCopy strippedT2{};
        uint32_t removedT2 = 0;
        const bool haveStrippedT2 =
            (tier2Count > 0u) &&
            buildStrippedSlotTable(slotTable, tier2Hashes, tier2Count, &strippedT2, &removedT2) &&
            (removedT2 > 0u);

        if (!haveStrippedT1 && !haveStrippedT2) {
            ThemeDiagData diag{};
            diag.weaponHash = target->weaponHash;
            diag.kitHash    = target->kitHash;
            diag.mode       = mode;
            diag.reason     = 2u;
            publishThemeDiag(diag);
            return;
        }

        SlotTableCopy strippedAll{};
        uint32_t removedAll = 0;
        const bool haveStrippedAll =
            (allAddedCount > 0u) &&
            buildStrippedSlotTable(slotTable, allAddedHashes, allAddedCount, &strippedAll, &removedAll) &&
            (removedAll > 0u);

        // Deterministically identify target partKeyHashes via engine slotDesc evaluator 0x0120E770
        // (verified 0x0120E3EB..0x0120E466: rcx = weaponModelDesc unchanged).
        const uintptr_t descData = *reinterpret_cast<const uintptr_t*>(reinterpret_cast<uintptr_t>(weaponModelDesc) + 0x10ULL);
        if (!ptrLooksValid(descData)) return;
        const uint32_t slotCount = *reinterpret_cast<const uint32_t*>(descData + 0x34ULL);
        const uintptr_t slotsPtr = *reinterpret_cast<const uintptr_t*>(descData + 0x38ULL);
        if (slotCount == 0u || slotCount > 128u || !ptrLooksValid(slotsPtr)) return;

        auto evalCond = reinterpret_cast<EvalCondFn>(base + kRvaEvalCond);
        uint32_t targetPartKeys[32];
        uint32_t targetKeyCount = 0;
        uint32_t tier1PartKeys[32];
        uint32_t tier1KeyCount = 0;
        uint32_t anyAddedPartKeys[32];
        uint32_t anyAddedKeyCount = 0;
        uint32_t t1KeyCount = 0;
        uint32_t t2KeyCount = 0;
        uint32_t t2SkippedBase = 0;

        for (uint32_t s = 0; s < slotCount; ++s) {
            const uintptr_t sd = slotsPtr + static_cast<uintptr_t>(s) * 0x18ULL;
            const uint32_t ovCount = *reinterpret_cast<const uint32_t*>(sd + 0x0CULL);
            const uintptr_t ovPtr  = *reinterpret_cast<const uintptr_t*>(sd + 0x10ULL);
            if (ovCount == 0u || ovCount > 64u || !ptrLooksValid(ovPtr)) continue;

            const uint32_t pk = *reinterpret_cast<const uint32_t*>(sd + 0x00ULL);
            if (pk == 0u) continue;
            const uint32_t baseDrawable = *reinterpret_cast<const uint32_t*>(sd + 0x04ULL);

            void* fullMatch = evalCond(weaponModelDesc, ovCount, reinterpret_cast<void*>(ovPtr), slotTable);
            bool isTarget = false;
            bool isTier1Target = false;
            bool isAnyAdded = false;

            if (haveStrippedT1) {
                void* t1StripMatch = evalCond(weaponModelDesc, ovCount, reinterpret_cast<void*>(ovPtr), &strippedT1);
                if (fullMatch != t1StripMatch) {
                    isTarget = true;
                    isTier1Target = true;
                    isAnyAdded = true;
                    ++t1KeyCount;
                }
            }
            if (haveStrippedT2) {
                void* t2StripMatch = evalCond(weaponModelDesc, ovCount, reinterpret_cast<void*>(ovPtr), &strippedT2);
                if (fullMatch != t2StripMatch) {
                    isAnyAdded = true;
                    // For Tier-2 (optic/light/foregrip), skip slots that have a native baseDrawable (!= 0)
                    // so swapped body parts (e.g. dust cover / receiver rail) are never misclassified as attachment shells.
                    if (baseDrawable == 0u) {
                        isTarget = true;
                        ++t2KeyCount;
                    } else {
                        ++t2SkippedBase;
                    }
                }
            }
            if (!isAnyAdded && haveStrippedAll) {
                void* allStripMatch = evalCond(weaponModelDesc, ovCount, reinterpret_cast<void*>(ovPtr), &strippedAll);
                if (fullMatch != allStripMatch) {
                    isAnyAdded = true;
                }
            }

            if (isTarget && targetKeyCount < 32u && !containsU32(targetPartKeys, targetKeyCount, pk)) {
                targetPartKeys[targetKeyCount++] = pk;
            }
            if (isTier1Target && tier1KeyCount < 32u && !containsU32(tier1PartKeys, tier1KeyCount, pk)) {
                tier1PartKeys[tier1KeyCount++] = pk;
            }
            if (isAnyAdded && anyAddedKeyCount < 32u && !containsU32(anyAddedPartKeys, anyAddedKeyCount, pk)) {
                anyAddedPartKeys[anyAddedKeyCount++] = pk;
            }
        }
        if (targetKeyCount == 0u) {
            ThemeDiagData diag{};
            diag.weaponHash    = target->weaponHash;
            diag.kitHash       = target->kitHash;
            diag.mode          = mode;
            diag.t1Keys        = t1KeyCount;
            diag.t2Keys        = t2KeyCount;
            diag.t2SkippedBase = t2SkippedBase;
            diag.reason        = 3u;
            publishThemeDiag(diag);
            return;
        }

        const uintptr_t ma = reinterpret_cast<uintptr_t>(modelArray);
        const uint32_t eCount = *reinterpret_cast<const uint32_t*>(ma + 0x04ULL);
        if (eCount == 0u || eCount > 64u) return;
        const uintptr_t eBase = ma + 0x08ULL;

        // Extract dominant native body finish + representative (srcMatInst, srcR) for full override copy.
        // Per 0x035DF490 contract, matInst finishId[0..7] occupies +0x08..+0x27 (max 8 slots before +0x28).
        constexpr uint32_t kMaxMatInstRegions = 8u;
        struct FinishHist {
            uint32_t  fid;
            uint32_t  count;
            uint32_t  bit15Votes;
            uintptr_t repMatInst;
            uint32_t  repRegion;
            uint32_t  repScore;
        };
        FinishHist hist[48]{};
        uint32_t histCount = 0;
        uint32_t bodyTotalRegs = 0;

        for (uint32_t i = 0; i < eCount; ++i) {
            const uintptr_t entry = eBase + static_cast<uintptr_t>(i) * 0x108ULL;
            const uint32_t pk = *reinterpret_cast<const uint32_t*>(entry + 0x18ULL);
            if (containsU32(anyAddedPartKeys, anyAddedKeyCount, pk)) continue;

            const uint32_t rCount = *reinterpret_cast<const uint32_t*>(entry + 0x64ULL);
            if (rCount == 0u || rCount > 32u) continue;
            const uint32_t rLimit = (rCount > kMaxMatInstRegions) ? kMaxMatInstRegions : rCount;
            const uintptr_t rPtr = *reinterpret_cast<const uintptr_t*>(entry + 0x68ULL);
            const uintptr_t matWrap = *reinterpret_cast<const uintptr_t*>(entry + 0x48ULL);
            if (!ptrLooksValid(rPtr) || !ptrLooksValid(matWrap)) continue;
            const uintptr_t matInst = *reinterpret_cast<const uintptr_t*>(matWrap + 0x08ULL);
            if (!ptrLooksValid(matInst)) continue;
            const uint32_t entryBit15 = ((*reinterpret_cast<const uint32_t*>(matInst + 0x04ULL) & 0x8000u) != 0u) ? 1u : 0u;
            const bool isReceiver = (pk == 0xAA146920u || pk == 0x963AD5A5u);

            for (uint32_t r = 0; r < rLimit; ++r) {
                const uint32_t rh = *reinterpret_cast<const uint32_t*>(rPtr + static_cast<uintptr_t>(r) * 16ULL);
                if (rh == 0u) continue;
                const uint32_t fid = *reinterpret_cast<const uint32_t*>(matInst + 0x08ULL + static_cast<uintptr_t>(r) * 4ULL);
                if (fid == 0u) continue;
                ++bodyTotalRegs;
                if (isLensOrGlassFinish(fid)) continue;
                const bool hasPaintOv = regionHasPass4PaintOverride(matInst, r);
                // Only exclude generic dark finishes when they carry NO active Pass-4 camo/tint override
                if (!hasPaintOv && isGenericNonThemeFinish(fid)) continue;
                const uint32_t candScore = scoreBodyRegionCandidate(matInst, r, isReceiver);

                uint32_t slotIdx = histCount;
                for (uint32_t h = 0; h < histCount; ++h) {
                    if (hist[h].fid == fid) {
                        slotIdx = h;
                        break;
                    }
                }
                if (slotIdx < histCount) {
                    ++hist[slotIdx].count;
                    hist[slotIdx].bit15Votes += entryBit15;
                    if (candScore > hist[slotIdx].repScore) {
                        hist[slotIdx].repMatInst = matInst;
                        hist[slotIdx].repRegion  = r;
                        hist[slotIdx].repScore   = candScore;
                    }
                } else if (histCount < 48u) {
                    hist[histCount++] = { fid, 1u, entryBit15, matInst, r, candScore };
                }
            }
        }

        uint32_t bestFinish = 0;
        uint32_t bestCount = 0;
        uint32_t secondCount = 0;
        uint32_t bestBit15Votes = 0;
        uintptr_t bestRepMatInst = 0;
        uint32_t  bestRepRegion = 0;
        for (uint32_t h = 0; h < histCount; ++h) {
            if (hist[h].count > bestCount) {
                secondCount    = bestCount;
                bestCount      = hist[h].count;
                bestFinish     = hist[h].fid;
                bestBit15Votes = hist[h].bit15Votes;
                bestRepMatInst = hist[h].repMatInst;
                bestRepRegion  = hist[h].repRegion;
            } else if (hist[h].count > secondCount) {
                secondCount = hist[h].count;
            }
        }
        // Require unanimous consensus across body regions using bestFinish so an unrelated
        // region on a mixed body entry cannot falsely trigger bit 15.
        const bool bestNeedsBit15 = (bestCount > 0u) && (bestBit15Votes == bestCount);

        RegionVisualSnapshot repSnap{};
        if (bestRepMatInst != 0u) {
            snapshotRegionVisualOverrides(bestRepMatInst, bestRepRegion, &repSnap);
        }

        // High-confidence dominant theme gate: skip multi-tone / fractured / no-dominant kits
        const bool dominantTheme =
            (bestFinish != 0u) &&
            (bestCount >= 4u) &&
            (bestCount > secondCount) &&
            (bodyTotalRegs > 0u) &&
            (bestCount * 100u >= bodyTotalRegs * 25u);
        const bool ovReplayBlocked =
            (repSnap.truncated != 0u) ||
            (repSnap.hasOv != 0u && !g_matOverrideSettersOk.load(std::memory_order_acquire));

        ThemeDiagData diag{};
        diag.weaponHash       = target->weaponHash;
        diag.kitHash          = target->kitHash;
        diag.mode             = mode;
        diag.bestFinish       = bestFinish;
        diag.repSubPreset     = repSnap.subPreset;
        diag.bodyBestCount    = bestCount;
        diag.bodySecondCount  = secondCount;
        diag.bodyTotalRegs    = bodyTotalRegs;
        diag.targetKeyCount   = targetKeyCount;
        diag.t1Keys           = t1KeyCount;
        diag.t2Keys           = t2KeyCount;
        diag.t2SkippedBase    = t2SkippedBase;
        diag.repHasOv         = repSnap.hasOv;
        diag.repBit0          = repSnap.bit0;

        if (!dominantTheme) {
            diag.reason = 1u;
            publishThemeDiag(diag);
            return;
        }
        if (ovReplayBlocked) {
            diag.reason = 4u;
            publishThemeDiag(diag);
            return;
        }

        auto getMatWrap      = reinterpret_cast<GetMatWrapFn>(base + kRvaGetMatWrap);
        auto setRegionFinish = reinterpret_cast<SetRegionFinishFn>(base + kRvaSetRegionFinish);
        auto setMatFlagBit   = reinterpret_cast<SetMatFlagBitFn>(base + kRvaSetMatFlagBit);
        auto clearMatFlag15  = reinterpret_cast<ClearMatFlag15Fn>(base + kRvaClearMatFlag15);

        for (uint32_t i = 0; i < eCount; ++i) {
            const uintptr_t entry = eBase + static_cast<uintptr_t>(i) * 0x108ULL;
            const uint32_t pk = *reinterpret_cast<const uint32_t*>(entry + 0x18ULL);
            if (!containsU32(targetPartKeys, targetKeyCount, pk)) continue;
            const bool isTier1Entry = containsU32(tier1PartKeys, tier1KeyCount, pk);

            const uint32_t rCount = *reinterpret_cast<const uint32_t*>(entry + 0x64ULL);
            if (rCount > 32u) continue;
            const bool hasNamedRegions = (rCount > 0u);
            const uint32_t rLimit = hasNamedRegions
                ? ((rCount > kMaxMatInstRegions) ? kMaxMatInstRegions : rCount)
                : kMaxMatInstRegions;
            const uintptr_t rPtr = hasNamedRegions ? *reinterpret_cast<const uintptr_t*>(entry + 0x68ULL) : 0ULL;
            const uintptr_t rawMatWrap = *reinterpret_cast<const uintptr_t*>(entry + 0x48ULL);
            if ((hasNamedRegions && !ptrLooksValid(rPtr)) || !ptrLooksValid(rawMatWrap)) continue;

            void* matWrapPtr = getMatWrap(reinterpret_cast<void*>(entry));
            if (!ptrLooksValid(reinterpret_cast<uintptr_t>(matWrapPtr))) continue;
            void* matInstPtr = *reinterpret_cast<void**>(reinterpret_cast<uintptr_t>(matWrapPtr) + 0x08ULL);
            if (!ptrLooksValid(reinterpret_cast<uintptr_t>(matInstPtr))) continue;

            ++diag.matchedEntries;
            // Guard matInst-wide bit 0 against clobbering a protected sibling region on the same entry.
            if (repSnap.bit0 != 0u) {
                const bool dstBit0 = ((*reinterpret_cast<const uint32_t*>(reinterpret_cast<uintptr_t>(matInstPtr) + 0x04ULL) & 1u) != 0u);
                if (!dstBit0) {
                    bool entryHasProtectedOv = false;
                    for (uint32_t r = 0; r < rLimit; ++r) {
                        if (regionHasPass4PaintOverride(reinterpret_cast<uintptr_t>(matInstPtr), r)) {
                            entryHasProtectedOv = true;
                            break;
                        }
                    }
                    if (entryHasProtectedOv) {
                        ++diag.skippedOverrides;
                        continue;
                    }
                }
            }

            uint32_t patchedHere = 0;
            uint32_t nonZeroRegs = 0;
            for (uint32_t r = 0; r < rLimit; ++r) {
                const uint32_t curFid = *reinterpret_cast<const uint32_t*>(
                    reinterpret_cast<uintptr_t>(matInstPtr) + 0x08ULL + static_cast<uintptr_t>(r) * 4ULL);
                if (hasNamedRegions) {
                    const uint32_t rh = *reinterpret_cast<const uint32_t*>(rPtr + static_cast<uintptr_t>(r) * 16ULL);
                    if (rh != 0u) ++nonZeroRegs;
                    if (isProtectedFunctionalRegion(rh)) continue;
                } else {
                    // Entries without a named region table (e.g. AK/MP5 extended mags, pk=0xEB920A0A, rCount==0)
                    // still render all non-zero matInst->finishId[0..7] slots directly in 0x0278CFF0.
                    if (curFid == 0u) continue;
                    ++nonZeroRegs;
                    if (isLensOrGlassFinish(curFid)) continue;
                }

                // Protect attachment regions that already have native Pass-4 camo/tint overrides
                if (regionHasPass4PaintOverride(reinterpret_cast<uintptr_t>(matInstPtr), r)) {
                    ++diag.skippedOverrides;
                    continue;
                }

                const bool alreadyIdentical = (curFid == bestFinish && repSnap.hasDecorOv == 0u);
                // Mode 3: full repaint of all non-Pass-4-camoed muzzle/magazine regions (skipping default-black allowlist),
                // while optics/lights/foregrips keep conservative default-black shell allowlist matching.
                const bool fullRepaintTier1 =
                    (mode >= 3u) && isTier1Entry && (curFid != 0u) && !isLensOrGlassFinish(curFid) && !alreadyIdentical;
                const bool isEligibleShell =
                    fullRepaintTier1 ||
                    (!alreadyIdentical && isDefaultBlackShellFinish(curFid)) ||
                    (curFid == bestFinish && repSnap.hasDecorOv != 0u);
                if (!isEligibleShell) continue;

                // Use clearAll=1 only when replaying a non-empty snapshot so RGB/palette params are replaced cleanly.
                const uint8_t clearAll = (repSnap.hasOv != 0u) ? 1u : 0u;
                setRegionFinish(matInstPtr, static_cast<int32_t>(r), bestFinish, 1u, clearAll);
                if (repSnap.hasOv != 0u) {
                    diag.copiedOverrides += replayRegionVisualOverrides(base, matInstPtr, r, repSnap);
                }
                ++patchedHere;
                ++diag.patchedRegions;
            }
            if (patchedHere > 0u) {
                if (bestNeedsBit15) {
                    setMatFlagBit(matInstPtr, 0xF);
                } else if (rCount <= kMaxMatInstRegions && nonZeroRegs > 0u && patchedHere == nonZeroRegs) {
                    // Only clear bit 15 when every non-zero region on this entry was repainted to bestFinish
                    clearMatFlag15(matInstPtr);
                }
            }
        }
        publishThemeDiag(diag);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Never allow engine exception to escape Pass-4 post-hook
    }
}

// ============================================================================
// Engine Hooks & 1-Byte Atomic Pass-2 Patch (strictly non-blocking on detach)
// ============================================================================
uint8_t __fastcall detourAddCompToSlot(void* slotTable, void** compPtr, void* cb) {
    const uintptr_t base = g_base.load(std::memory_order_acquire);
    if (g_hookFilterActive.load(std::memory_order_acquire) && base != 0 &&
        reinterpret_cast<uintptr_t>(_ReturnAddress()) == (base + kRvaPass2CallRet)) {
        if (sehShouldSkipKitComp(compPtr)) {
            return 0;
        }
    }
    return g_origAddComp ? g_origAddComp(slotTable, compPtr, cb) : 0;
}

uint8_t __fastcall detourStatEval(uintptr_t cweapon, void* key, void* visitor) {
    uint8_t res = g_origStatEval ? g_origStatEval(cweapon, key, visitor) : 0;
    if (!g_statOverlayActive.load(std::memory_order_acquire)) return res;
    const uintptr_t base = g_base.load(std::memory_order_acquire);
    if (!base || !cweapon || !key || !visitor) return res;

    StatOverlayData snap{};
    if (!readStatOverlaySnapshot(&snap)) return res;
    if (snap.cweapon != cweapon || snap.compCount == 0u) return res;

    const uint8_t extra = sehEvalExtraStatComps(base, cweapon, &snap, key, visitor);
    if (extra != 0u) {
        g_statOverlayHits.fetch_add(1u, std::memory_order_relaxed);
    }
    return static_cast<uint8_t>((res | extra) & 1u);
}

void __fastcall detourPass4Material(void* weaponModelDesc, void* slotTable, void* modelArray) {
    if (g_origPass4Mat) {
        g_origPass4Mat(weaponModelDesc, slotTable, modelArray);
    }
    if (!g_themeMatchActive.load(std::memory_order_acquire)) return;
    const uint32_t mode = g_themeMatchModeAtomic.load(std::memory_order_acquire);
    if (mode == 0u) return;
    const uintptr_t base = g_base.load(std::memory_order_acquire);
    if (!base || !weaponModelDesc || !slotTable || !modelArray) return;

    g_pass4Calls.fetch_add(1u, std::memory_order_relaxed);
    ThemeTargetEntry target{};
    if (!findThemeTargetForSlotTable(slotTable, mode, &target)) return;
    g_pass4Matched.fetch_add(1u, std::memory_order_relaxed);
    sehApplyThemeMatchPostPass4(base, weaponModelDesc, slotTable, modelArray, &target, mode);
}

bool applyEnginePatch() {
    while (g_patchOpLock.test_and_set(std::memory_order_acquire)) {}
    struct UnlockGuard {
        ~UnlockGuard() { g_patchOpLock.clear(std::memory_order_release); }
    } guard;

    if (g_patchApplied.load(std::memory_order_acquire)) return true;
    const uintptr_t base = g_base.load(std::memory_order_acquire);
    if (!base) return false;

    uint8_t* sigAddr  = reinterpret_cast<uint8_t*>(base + kRvaKitEndCheck);
    uint8_t* dispAddr = reinterpret_cast<uint8_t*>(base + kRvaKitEndJmp + 1);
    if (!sehMemcmpEqual(sigAddr, kExpectedKitEndSig, sizeof(kExpectedKitEndSig))) {
        logf(VISE_LOG_ERROR, "[GoldWeaponCustomizer] Pass-2 signature mismatch at RVA 0x%llX",
             static_cast<unsigned long long>(kRvaKitEndCheck));
        return false;
    }

    DWORD oldProt = 0;
    if (!VirtualProtect(dispAddr, 1, PAGE_EXECUTE_READWRITE, &oldProt)) {
        logf(VISE_LOG_ERROR, "[GoldWeaponCustomizer] VirtualProtect failed (err=%lu)", GetLastError());
        return false;
    }

    uint8_t prev = 0;
    const bool swapped = sehAtomicReplaceByte(dispAddr, kOrigJmpDispByte, kPatchedJmpDispByte, &prev);

    DWORD dummy = 0;
    if (!VirtualProtect(dispAddr, 1, oldProt, &dummy)) {
        logf(VISE_LOG_WARN, "[GoldWeaponCustomizer] VirtualProtect restore failed (err=%lu)", GetLastError());
    }
    if (swapped) {
        FlushInstructionCache(GetCurrentProcess(), dispAddr, 1);
        g_patchApplied.store(true, std::memory_order_release);
        logf(VISE_LOG_INFO, "[GoldWeaponCustomizer] engine Pass-2 1-byte atomic patch applied at RVA 0x%llX (0x84->0x23)",
             static_cast<unsigned long long>(kRvaKitEndJmp + 1));
        return true;
    }

    logf(VISE_LOG_ERROR, "[GoldWeaponCustomizer] atomic CAS failed at RVA 0x%llX (found 0x%02X)",
         static_cast<unsigned long long>(kRvaKitEndJmp + 1), static_cast<unsigned>(prev));
    return false;
}

void restoreEnginePatch(bool isProcessDetach) {
    if (isProcessDetach) {
        // Strictly non-blocking under loader lock: skip if another thread holds the lock
        if (g_patchOpLock.test_and_set(std::memory_order_acquire)) {
            return;
        }
    } else {
        while (g_patchOpLock.test_and_set(std::memory_order_acquire)) {}
    }

    struct UnlockGuard {
        ~UnlockGuard() { g_patchOpLock.clear(std::memory_order_release); }
    } guard;

    if (!g_patchApplied.load(std::memory_order_acquire)) return;
    const uintptr_t base = g_base.load(std::memory_order_acquire);
    if (!base) {
        g_patchApplied.store(false, std::memory_order_release);
        return;
    }

    uint8_t* jmpAddr  = reinterpret_cast<uint8_t*>(base + kRvaKitEndJmp);
    uint8_t* dispAddr = reinterpret_cast<uint8_t*>(base + kRvaKitEndJmp + 1);
    if (sehMemcmpEqual(jmpAddr, kPatchedKitEndJmp, sizeof(kPatchedKitEndJmp))) {
        DWORD oldProt = 0;
        if (VirtualProtect(dispAddr, 1, PAGE_EXECUTE_READWRITE, &oldProt)) {
            uint8_t prev = 0;
            const bool restored = sehAtomicReplaceByte(dispAddr, kPatchedJmpDispByte, kOrigJmpDispByte, &prev);
            DWORD dummy = 0;
            VirtualProtect(dispAddr, 1, oldProt, &dummy);
            if (restored) {
                FlushInstructionCache(GetCurrentProcess(), dispAddr, 1);
            }
        }
    }
    g_patchApplied.store(false, std::memory_order_release);
}

// ============================================================================
// Native wrappers (script tick thread only)
// ============================================================================
bool invokeNative(uint64_t hash, const uint64_t* args, uint32_t argCount, uint64_t* rets, uint32_t retCount) {
    if (!g_host || !g_host->invoke_native) return false;
    if (argCount > VISE_NATIVE_MAX_ARGS || retCount > VISE_NATIVE_MAX_RETURNS) return false;
    if ((argCount > 0 && !args) || (retCount > 0 && !rets)) return false;

    vise_native_ctx_v1 ctx{};
    ctx.size = sizeof(ctx);
    ctx.arg_count = argCount;
    ctx.return_count = 0;
    if (argCount > 0) {
        std::memcpy(ctx.args, args, static_cast<size_t>(argCount) * sizeof(uint64_t));
    }
    if (g_host->invoke_native(g_host->ctx, hash, &ctx) != VISE_OK) {
        return false;
    }
    if (retCount > 0) {
        if (ctx.return_count < retCount) return false;
        std::memcpy(rets, ctx.returns, static_cast<size_t>(retCount) * sizeof(uint64_t));
    }
    return true;
}

bool itemHasTag(uint32_t itemHash, uint32_t tagHash) {
    if (itemHash == 0) return false;
    uint64_t args[3] = { itemHash, tagHash, 0 };
    uint64_t ret = 0;
    if (!invokeNative(kNatDoesItemHaveTag, args, 3, &ret, 1)) return false;
    return (ret & 0xFFULL) != 0;
}

bool invGetPedId(const uint64_t ped[2], int32_t* outInvId) {
    *outInvId = -1;
    uint64_t args[2] = { ped[0], ped[1] };
    uint64_t ret = 0;
    if (!invokeNative(kNatGetInvIdFromPed, args, 2, &ret, 1)) return false;
    const int32_t inv = static_cast<int32_t>(ret & 0xFFFFFFFFULL);
    if (inv == 0 || inv == -1) return false;
    *outInvId = inv;
    return true;
}

bool invGetAttachWeaponGuid(const uint64_t ped[2], int32_t attachPoint, InvGuid* outGuid) {
    *outGuid = {};
    alignas(16) uint64_t q[4] = {};
    uint64_t args[5] = {
        ped[0],
        ped[1],
        static_cast<uint64_t>(reinterpret_cast<uintptr_t>(q)),
        static_cast<uint64_t>(static_cast<int64_t>(attachPoint)),
        0ULL
    };
    uint64_t ret = 0;
    if (!invokeNative(kNatGetWeaponGuidAtAttach, args, 5, &ret, 1)) return false;
    if ((ret & 0xFFULL) == 0) return false;
    if (q[0] == 0 && q[1] == 0) return false;
    outGuid->a = q[0];
    outGuid->b = q[1];
    return true;
}

bool invGetRec(int32_t inv, const InvGuid& id, InvRec* outRec) {
    *outRec = {};
    if (!id.valid()) return false;
    alignas(16) uint64_t g[4] = { id.a, id.b, 0ULL, 0ULL };
    uint64_t args[4] = {
        static_cast<uint64_t>(static_cast<int64_t>(inv)),
        static_cast<uint64_t>(reinterpret_cast<uintptr_t>(g)),
        static_cast<uint64_t>(reinterpret_cast<uintptr_t>(outRec->b)),
        0ULL
    };
    uint64_t ret = 0;
    if (!invokeNative(kNatInvGetItem, args, 4, &ret, 1)) return false;
    return (ret & 0xFFULL) != 0;
}

bool invGetChild(int32_t inv, const InvGuid& parentId, uint32_t childIdx, InvRec* outRec) {
    *outRec = {};
    if (!parentId.valid()) return false;
    alignas(16) uint64_t g[4] = { parentId.a, parentId.b, 0ULL, 0ULL };
    uint64_t args[4] = {
        static_cast<uint64_t>(static_cast<int64_t>(inv)),
        static_cast<uint64_t>(reinterpret_cast<uintptr_t>(g)),
        static_cast<uint64_t>(childIdx),
        static_cast<uint64_t>(reinterpret_cast<uintptr_t>(outRec->b))
    };
    uint64_t ret = 0;
    if (!invokeNative(kNatInvGetItemChild, args, 4, &ret, 1)) return false;
    return (ret & 0xFFULL) != 0;
}

// ============================================================================
// Catalog lookup & slot classification
// ============================================================================
const SyncWmWeapon* findSyncWmWeapon(uint32_t weaponHash) {
    for (const SyncWmWeapon& w : kSyncWmWeapons) {
        if (w.weapon == weaponHash) return &w;
    }
    return nullptr;
}

// Slot kind indices from Kerosene 1.0.2.1 weapon_mods_catalog.inc (0..37):
// Tactical functional slots (always synced when non-default):
//   1:  Parts|Foregrip
//   4:  Parts|Iron Sights (non-default aftermarket/folding sights only)
//   5:  Parts|Light / Laser
//   6:  Parts|Magazine
//   7:  Parts|Muzzle (suppressors, brakes, compensators; default flash hider skipped via flags & 1)
//   8:  Parts|Optic
//   35: Parts|Shell Holder
// Trigger slot (synced by default when sync_trigger=1; near-zero visual change, +1 Handling):
//   26: Parts|Trigger
// Structural upgrade slots (only synced when sync_structural=1):
//   0:  Parts|Barrel, 2: Parts|Grip, 3: Parts|Handguard, 9: Parts|Stock,
//   25: Parts|Handle, 29: Parts|Frame, 30: Parts|Magwell,
//   31: Parts|Slide, 32: Parts|Receiver, 33: Parts|Forend, 34: Parts|Pistol Grip,
//   37: Parts|Furniture
// Cosmetic / Finish / Engraving slots (NEVER synced):
//   10..24, 27..28 (finish != 0), 36: Parts|Engraving
bool isSlotKindAllowed(uint16_t kind, bool allowStructural, bool allowTrigger) {
    switch (kind) {
        case 1u:
        case 4u:
        case 5u:
        case 6u:
        case 7u:
        case 8u:
        case 35u:
            return true;
        case 26u:
            return allowStructural || allowTrigger;
        case 0u:
        case 2u:
        case 3u:
        case 9u:
        case 25u:
        case 29u:
        case 30u:
        case 31u:
        case 32u:
        case 33u:
        case 34u:
        case 37u:
            return allowStructural;
        default:
            return false;
    }
}

uint32_t classifyThemeTier(uint16_t kind) {
    if (kind == 7u || kind == 6u) return 1u;                 // Mode 1: Muzzle + Magazine
    if (kind == 8u || kind == 5u || kind == 1u) return 2u;   // Mode 2: + Optic, Light/Laser, Foregrip
    return 0u;
}

// ============================================================================
// Held weapon inspection & parent-to-gold sync logic (script thread only)
// ============================================================================
struct HeldWeaponState {
    uint64_t  ped[2]     = { 0, 0 };
    uint64_t  handle[2]  = { 0, 0 };
    uintptr_t weaponObj  = 0;
    uintptr_t cweapon    = 0;
    uintptr_t weaponInfo = 0;
    uint32_t  weaponHash = 0;
    uint32_t  kitHash    = 0;
    bool      hasCollectibleTag = false;
    std::unordered_set<uint32_t> equippedSet;
};

bool inspectHeldWeapon(HeldWeaponState& out) {
    out = {};
    const uintptr_t base = g_base.load(std::memory_order_acquire);
    if (!base) return false;

    uint64_t ped[2] = { 0, 0 };
    if (!invokeNative(kNatPlayerPedId, nullptr, 0, ped, 2) || (!ped[0] && !ped[1])) {
        return false;
    }

    uint64_t args[3] = { ped[0], ped[1], 0 };
    uint64_t objH[2] = { 0, 0 };
    if (!invokeNative(kNatGetCurrentWeaponEntity, args, 3, objH, 2) || (!objH[0] && !objH[1])) {
        return false;
    }

    RawHeldWeaponPod raw{};
    if (!sehReadHeldWeaponRaw(base, objH, &raw)) {
        return false;
    }

    out.ped[0]     = ped[0];
    out.ped[1]     = ped[1];
    out.handle[0]  = objH[0];
    out.handle[1]  = objH[1];
    out.weaponObj  = raw.weaponObj;
    out.cweapon    = raw.cweapon;
    out.weaponInfo = raw.weaponInfo;
    out.weaponHash = raw.weaponHash;

    for (uint32_t i = 0; i < raw.compCount; ++i) {
        const uint32_t ch = raw.compHashes[i];
        const bool isTagColl = itemHasTag(ch, kTagCollectibleWeapon);
        if (raw.compIsKit[i] != 0 || isTagColl) {
            if (out.kitHash == 0) {
                out.kitHash = ch;
                out.hasCollectibleTag = isTagColl;
            }
        } else {
            out.equippedSet.insert(ch);
        }
    }
    return true;
}

bool findStdBaseUnderWeaponRec(int32_t inv, const InvRec& weapRec, const SyncWmWeapon* wm,
                               uint32_t kitHash, InvGuid* outStdGuid, uint32_t* outStdKids, bool* outHasFittedKit) {
    bool foundStd = false;
    bool hasFittedKit = false;
    const InvGuid weapGuid = weapRec.guid();
    const uint32_t limit = std::min(weapRec.kids(), 64u);

    for (uint32_t i = 0; i < limit; ++i) {
        InvRec child;
        if (!invGetChild(inv, weapGuid, i, &child)) continue;
        if (child.item() == kitHash && child.isFitted()) {
            hasFittedKit = true;
        }
        if (child.item() == wm->basePart && child.slot() == wm->baseSlot) {
            if (!foundStd || child.kids() > *outStdKids) {
                *outStdGuid = child.guid();
                *outStdKids = child.kids();
                foundStd = true;
            }
        }
    }
    if (outHasFittedKit) *outHasFittedKit = hasFittedKit;
    return foundStd;
}

bool findParentStdBase(int32_t inv, const HeldWeaponState& st, const SyncWmWeapon* wm,
                       InvGuid* outStdGuid, uint32_t* outStdKids) {
    *outStdGuid = {};
    *outStdKids = 0;

    InvGuid fallbackStdGuid{};
    uint32_t fallbackStdKids = 0;
    bool hasFallbackStd = false;
    InvGuid lockerGuid{};

    // Pass 1: check carried weapons on ped body (0..17)
    for (int32_t attachIdx = 0; attachIdx < 18; ++attachIdx) {
        InvGuid wg;
        if (!invGetAttachWeaponGuid(st.ped, attachIdx, &wg)) continue;
        InvRec weapRec;
        if (!invGetRec(inv, wg, &weapRec)) continue;

        if (!lockerGuid.valid() && weapRec.hasParent()) {
            InvRec parentRec;
            if (invGetRec(inv, weapRec.parent(), &parentRec) && parentRec.item() == kLockerItemHash) {
                lockerGuid = parentRec.guid();
            }
        }

        if (weapRec.item() != st.weaponHash) continue;

        InvGuid stdGuid{};
        uint32_t stdKids = 0;
        bool hasFittedKit = false;
        if (findStdBaseUnderWeaponRec(inv, weapRec, wm, st.kitHash, &stdGuid, &stdKids, &hasFittedKit)) {
            if (hasFittedKit) {
                *outStdGuid = stdGuid;
                *outStdKids = stdKids;
                return true;
            }
            if (!hasFallbackStd || stdKids > fallbackStdKids) {
                fallbackStdGuid = stdGuid;
                fallbackStdKids = stdKids;
                hasFallbackStd = true;
            }
        }
    }

    if (hasFallbackStd) {
        *outStdGuid = fallbackStdGuid;
        *outStdKids = fallbackStdKids;
        return true;
    }

    // Pass 2: fallback scan of character weapon locker (handles separate standard weapon record)
    if (lockerGuid.valid()) {
        InvRec lockerRec;
        if (invGetRec(inv, lockerGuid, &lockerRec)) {
            const uint32_t limit = std::min(lockerRec.kids(), 256u);
            for (uint32_t i = 0; i < limit; ++i) {
                InvRec weapRec;
                if (!invGetChild(inv, lockerGuid, i, &weapRec)) continue;
                if (weapRec.item() != st.weaponHash) continue;

                InvGuid stdGuid{};
                uint32_t stdKids = 0;
                if (findStdBaseUnderWeaponRec(inv, weapRec, wm, st.kitHash, &stdGuid, &stdKids, nullptr)) {
                    if (!hasFallbackStd || stdKids > fallbackStdKids) {
                        fallbackStdGuid = stdGuid;
                        fallbackStdKids = stdKids;
                        hasFallbackStd = true;
                    }
                }
            }
        }
    }

    if (hasFallbackStd) {
        *outStdGuid = fallbackStdGuid;
        *outStdKids = fallbackStdKids;
        return true;
    }
    return false;
}

struct CollectStats {
    uint32_t fittedTotal = 0;
    uint32_t matchedSlot = 0;
    uint32_t allowedKind = 0;
    uint32_t nonDefault  = 0;
};

struct CollectResult {
    std::vector<uint32_t>        desiredVec;
    std::unordered_set<uint32_t> desiredSet;
    std::vector<uint32_t>        tier1Vec;
    std::vector<uint32_t>        tier2Vec;
    std::vector<uint32_t>        otherVec;
    std::vector<uint32_t>        statOnlyBarrelStockVec;
    CollectStats                 stats{};
};

void collectDesiredFromStdBase(int32_t inv, const InvGuid& stdBaseGuid, uint32_t stdBaseKids,
                               const HeldWeaponState& st, const SyncWmWeapon* wm,
                               CollectResult& out) {
    out = {};
    if (!stdBaseGuid.valid() || stdBaseKids == 0) return;

    std::unordered_set<uint32_t> seenSlots;
    bool gotBarrelStat = false;
    bool gotStockStat  = false;
    int budget = 256;

    auto walk = [&](auto&& self, const InvGuid& parentGuid, uint32_t kidsCount, int depth) -> void {
        const uint32_t limit = std::min(kidsCount, 64u);
        for (uint32_t i = 0; i < limit && budget > 0; ++i) {
            --budget;
            InvRec k;
            if (!invGetChild(inv, parentGuid, i, &k)) continue;

            if (k.isFitted()) {
                ++out.stats.fittedTotal;
                const uint32_t itemHash = k.item();
                const uint32_t slotHash = k.slot();

                if (itemHash != 0 && itemHash != st.kitHash && itemHash != wm->basePart &&
                    seenSlots.find(slotHash) == seenSlots.end()) {
                    for (uint16_t n = 0; n < wm->count; ++n) {
                        const SyncWmSlot& sl = kSyncWmSlots[wm->first + n];
                        if (sl.slot != slotHash) continue;

                        ++out.stats.matchedSlot;
                        seenSlots.insert(slotHash);
                        if (sl.finish != 0) break; // Never sync cosmetic finishes/paints/camos

                        const SyncWmPart* matchedPart = nullptr;
                        for (uint16_t q = 0; q < sl.count; ++q) {
                            const SyncWmPart& p = kSyncWmParts[sl.first + q];
                            if (p.hash == itemHash) {
                                matchedPart = &p;
                                break;
                            }
                        }
                        if (!matchedPart) break;
                        if ((matchedPart->flags & 1u) != 0u) break; // Never sync stock/default parts
                        if (itemHasTag(itemHash, kTagCollectibleWeapon)) break;

                        // Path-1 stat-only Barrel/Stock collection when sync_structural=0
                        if (!g_syncStructural && g_syncBarrelStockStats && (sl.kind == 0u || sl.kind == 9u)) {
                            if (sl.kind == 0u && !gotBarrelStat && out.statOnlyBarrelStockVec.size() < 2u) {
                                gotBarrelStat = true;
                                out.statOnlyBarrelStockVec.push_back(itemHash);
                            } else if (sl.kind == 9u && !gotStockStat && out.statOnlyBarrelStockVec.size() < 2u) {
                                gotStockStat = true;
                                out.statOnlyBarrelStockVec.push_back(itemHash);
                            }
                        }

                        if (!isSlotKindAllowed(sl.kind, g_syncStructural, g_syncTrigger)) break;
                        // Never downgrade Duke 556 from its default Competition (+1H) trigger to non-default Standard (0/0/0)
                        if (!g_syncStructural && g_syncTrigger && sl.kind == 26u &&
                            itemHash == kDuke556StandardTriggerHash) {
                            break;
                        }

                        ++out.stats.allowedKind;
                        ++out.stats.nonDefault;

                        // Verified: itemHash is actively fitted on this exact weapon's standard basePart
                        // in the live Inventory tree AND matched in kSyncWmSlots/kSyncWmParts for wm->weapon.
                        if (out.desiredVec.size() < kMaxInlineWeaponComps && out.desiredSet.insert(itemHash).second) {
                            out.desiredVec.push_back(itemHash);
                            const uint32_t tier = classifyThemeTier(sl.kind);
                            if (tier == 1u && out.tier1Vec.size() < kMaxTier1Hashes) {
                                out.tier1Vec.push_back(itemHash);
                            } else if (tier == 2u && out.tier2Vec.size() < kMaxTier2Hashes) {
                                out.tier2Vec.push_back(itemHash);
                            } else if (tier == 0u && out.otherVec.size() < kMaxTier2Hashes) {
                                out.otherVec.push_back(itemHash);
                            }
                        }
                        break;
                    }
                }

                // Only recurse into children of FITTED parts so unfitted/swapped-out structural
                // parts cannot leak stale child attachments or shadow active slots.
                if (depth < 2 && k.kids() > 0) {
                    self(self, k.guid(), k.kids(), depth + 1);
                }
            }
        }
    };

    walk(walk, stdBaseGuid, stdBaseKids, 0);
}

uint64_t computeSortedSig(std::vector<uint32_t> vals) {
    std::sort(vals.begin(), vals.end());
    uint64_t h = 14695981039346656037ULL;
    for (uint32_t v : vals) {
        h ^= static_cast<uint64_t>(v);
        h *= 1099511628211ULL;
    }
    return h;
}

bool applyComponentsToWeaponObj(uintptr_t weaponObj, const std::vector<uint32_t>& hashes) {
    const uintptr_t base = g_base.load(std::memory_order_acquire);
    if (!base || !ptrLooksValid(weaponObj) || hashes.empty()) return false;

    bool anyApplied = false;
    size_t offset = 0;
    while (offset < hashes.size()) {
        const size_t batch = std::min<size_t>(hashes.size() - offset, kMaxInlineWeaponComps);
        if (sehApplyCompReqBatch(base, weaponObj, hashes.data() + offset, batch)) {
            anyApplied = true;
        }
        offset += batch;
    }
    return anyApplied;
}

void resetStatOverlayCache() {
    g_hasStatInputSig  = false;
    g_lastStatInputSig = 0;
    clearStatOverlay();
}

void resetActiveWeaponTracking() {
    g_activeHandleLo     = 0;
    g_activeHandleHi     = 0;
    g_activeWeaponObj    = 0;
    g_activeKitHash      = 0;
    g_hasLastDesired     = false;
    g_lastDesiredSig     = 0;
    g_hasStatOverlaySig  = false;
    g_lastStatOverlaySig = 0;
    g_syncRetryCount     = 0;
    g_retryCooldown      = 0.0;
    resetStatOverlayCache();
    clearTransientThemeTargets();
}

void updateStatOverlayForHeldWeapon(const HeldWeaponState& st, const std::vector<uint32_t>& statOnlyVec) {
    if (!g_statOverlayActive.load(std::memory_order_acquire) || g_syncStructural || !g_syncBarrelStockStats) {
        if (g_hasStatInputSig) resetStatOverlayCache();
        return;
    }
    const uintptr_t base = g_base.load(std::memory_order_acquire);
    if (!base || !ptrLooksValid(st.cweapon) || !ptrLooksValid(st.weaponInfo) || statOnlyVec.empty()) {
        if (g_hasStatInputSig) resetStatOverlayCache();
        return;
    }

    uint32_t expanded[kMaxInlineWeaponComps]{};
    uint32_t expandedCount = 0;
    sehReadExpandedCompHashes(st.cweapon, expanded, kMaxInlineWeaponComps, &expandedCount);
    uint64_t expHash = 14695981039346656037ULL ^ expandedCount;
    for (uint32_t i = 0; i < expandedCount; ++i) {
        expHash ^= expanded[i];
        expHash *= 1099511628211ULL;
    }

    const uint64_t inSig = computeSortedSig(statOnlyVec) ^
                           expHash ^
                           (static_cast<uint64_t>(st.kitHash) << 32) ^
                           static_cast<uint64_t>(st.cweapon) ^
                           (static_cast<uint64_t>(st.weaponInfo) >> 4);
    if (g_hasStatInputSig && inSig == g_lastStatInputSig) {
        return;
    }

    StatOverlayData data{};
    data.cweapon    = st.cweapon;
    data.weaponInfo = st.weaponInfo;
    data.weaponHash = st.weaponHash;
    data.kitHash    = st.kitHash;

    std::vector<uint32_t> activeHashes;
    for (uint32_t h : statOnlyVec) {
        if (data.compCount >= 2u) break;
        // Skip if already present in CWeapon+0x48 expanded components to prevent double-stacking
        if (containsU32(expanded, expandedCount, h)) continue;
        const uintptr_t compPtr = sehResolveCompInfoByHash(base, h);
        if (!compPtr) continue;
        data.comps[data.compCount]      = compPtr;
        data.compHashes[data.compCount] = h;
        ++data.compCount;
        activeHashes.push_back(h);
    }

    publishStatOverlay(data);
    g_hasStatInputSig  = true;
    g_lastStatInputSig = inSig;

    const uint64_t ovSig = computeSortedSig(activeHashes) ^
                           (static_cast<uint64_t>(st.kitHash) << 32) ^
                           static_cast<uint64_t>(st.cweapon);
    if (!g_hasStatOverlaySig || ovSig != g_lastStatOverlaySig) {
        g_hasStatOverlaySig  = true;
        g_lastStatOverlaySig = ovSig;
        if (data.compCount > 0u) {
            logf(VISE_LOG_INFO,
                 "[GoldWeaponCustomizer] [StatOverlay] active (weapon=0x%08X kit=0x%08X): count=%u h0=0x%08X h1=0x%08X",
                 st.weaponHash, st.kitHash, data.compCount, data.compHashes[0], data.compHashes[1]);
        }
    }
}

void publishThemeTargetsForHeldWeapon(const HeldWeaponState& st, const CollectResult& col, bool exactKitNative) {
    if (!g_themeMatchActive.load(std::memory_order_acquire) || g_matchAttachmentTheme == 0u) return;
    if (!ptrLooksValid(st.cweapon) || !ptrLooksValid(st.weaponInfo)) return;

    uint32_t expanded[kMaxInlineWeaponComps]{};
    uint32_t expandedCount = 0;
    if (!sehReadExpandedCompHashes(st.cweapon, expanded, kMaxInlineWeaponComps, &expandedCount) ||
        expandedCount == 0u) {
        return;
    }

    ThemeTargetEntry entry{};
    entry.weaponInfo     = st.weaponInfo;
    entry.weaponHash     = st.weaponHash;
    entry.kitHash        = st.kitHash;
    entry.exactKitNative = exactKitNative ? 1u : 0u;
    for (uint32_t i = 0; i < expandedCount; ++i) {
        const uint32_t h = expanded[i];
        if (col.desiredSet.find(h) != col.desiredSet.end()) continue;
        if (!exactKitNative && st.equippedSet.find(h) != st.equippedSet.end()) continue;
        if (entry.kitNativeCount < kMaxInlineWeaponComps &&
            !containsU32(entry.kitNativeHashes, entry.kitNativeCount, h)) {
            entry.kitNativeHashes[entry.kitNativeCount++] = h;
        }
    }
    if (entry.kitNativeCount == 0u) return;

    for (uint32_t h : col.tier1Vec) {
        if (entry.tier1Count < kMaxTier1Hashes) entry.tier1Hashes[entry.tier1Count++] = h;
    }
    for (uint32_t h : col.tier2Vec) {
        if (entry.tier2Count < kMaxTier2Hashes) entry.tier2Hashes[entry.tier2Count++] = h;
    }
    for (uint32_t h : col.otherVec) {
        if (entry.otherCount < kMaxTier2Hashes) entry.otherHashes[entry.otherCount++] = h;
    }
    publishThemeTargetSlot(entry);
}

void syncHeldGoldenWeapon(const HeldWeaponState& st, bool instanceChanged) {
    const uint64_t kitDiagKey = (static_cast<uint64_t>(st.weaponHash) << 32) | st.kitHash;
    const bool logDiag = (g_loggedKitDiag.size() < kMaxDiagEntries && g_loggedKitDiag.insert(kitDiagKey).second);

    const SyncWmWeapon* wm = findSyncWmWeapon(st.weaponHash);
    if (!wm) {
        resetStatOverlayCache();
        if (logDiag && g_verboseLog) {
            logf(VISE_LOG_INFO, "[GoldWeaponCustomizer] diag weapon=0x%08X kit=0x%08X: not in sync catalog",
                 st.weaponHash, st.kitHash);
        }
        return;
    }

    int32_t inv = -1;
    if (!invGetPedId(st.ped, &inv)) {
        resetStatOverlayCache();
        if (logDiag && g_verboseLog) {
            logf(VISE_LOG_INFO, "[GoldWeaponCustomizer] diag weapon=0x%08X kit=0x%08X: invGetPedId failed",
                 st.weaponHash, st.kitHash);
        }
        return;
    }

    InvGuid stdBaseGuid{};
    uint32_t stdBaseKids = 0;
    if (!findParentStdBase(inv, st, wm, &stdBaseGuid, &stdBaseKids)) {
        resetStatOverlayCache();
        if (g_verboseLog && g_loggedMissingParent.size() < kMaxDiagEntries &&
            g_loggedMissingParent.insert(st.kitHash).second) {
            logf(VISE_LOG_INFO,
                 "[GoldWeaponCustomizer] no standard parent basePart (0x%08X) found in inventory for kit=0x%08X weapon=0x%08X",
                 wm->basePart, st.kitHash, st.weaponHash);
        }
        return;
    }

    CollectResult col;
    collectDesiredFromStdBase(inv, stdBaseGuid, stdBaseKids, st, wm, col);

    // Update Path-1 float stat overlay BEFORE ApplyCompReq
    updateStatOverlayForHeldWeapon(st, col.statOnlyBarrelStockVec);

    if (logDiag && g_verboseLog) {
        logf(VISE_LOG_INFO,
             "[GoldWeaponCustomizer] diag weapon=0x%08X kit=0x%08X tag=%d inv=%d stdKids=%u fitted=%u slot=%u allowed=%u nonDef=%u desired=%zu t1=%zu t2=%zu statBS=%zu eq=%zu",
             st.weaponHash, st.kitHash, st.hasCollectibleTag ? 1 : 0, inv, stdBaseKids,
             col.stats.fittedTotal, col.stats.matchedSlot, col.stats.allowedKind, col.stats.nonDefault,
             col.desiredVec.size(), col.tier1Vec.size(), col.tier2Vec.size(),
             col.statOnlyBarrelStockVec.size(), st.equippedSet.size());
    }

    const uint64_t sig = computeSortedSig(col.desiredVec);
    if (instanceChanged || !g_hasLastDesired || sig != g_lastDesiredSig) {
        g_lastDesiredSig = sig;
        g_hasLastDesired = true;
        g_syncRetryCount = 0;
        g_retryCooldown  = 0.0;
    }

    // Reconcile applied-by-sync set against actual live equippedSet:
    // prune anything no longer present on the weapon (e.g. fresh weaponObj or engine-rejected item)
    auto kitIt = g_appliedByKit.find(st.kitHash);
    std::vector<uint32_t> toRemove;
    if (kitIt != g_appliedByKit.end()) {
        auto& appliedSet = kitIt->second;
        for (auto it = appliedSet.begin(); it != appliedSet.end(); ) {
            if (st.equippedSet.find(*it) == st.equippedSet.end()) {
                it = appliedSet.erase(it);
            } else {
                if (col.desiredSet.find(*it) == col.desiredSet.end()) {
                    toRemove.push_back(*it);
                }
                ++it;
            }
        }
        if (appliedSet.empty()) {
            g_appliedByKit.erase(kitIt);
        }
    }

    // Identify desired parent attachments not currently equipped on this live weaponObj
    std::vector<uint32_t> toAdd;
    for (uint32_t want : col.desiredVec) {
        if (st.equippedSet.find(want) == st.equippedSet.end()) {
            toAdd.push_back(want);
        }
    }

    if (toRemove.empty() && toAdd.empty()) {
        g_syncRetryCount = 0;
        // Publish exact post-sync kit-native fingerprint before triggering model rebuild
        publishThemeTargetsForHeldWeapon(st, col, true);
        // If this weaponObj already had pre-synced attachments before ThemeTarget was published,
        // queue one native model rebuild (0x010197F0) so Pass-4 (0x012102A0) runs with theme targets live.
        if (g_themeMatchActive.load(std::memory_order_acquire) && g_matchAttachmentTheme > 0u) {
            const bool hasThemeTargets =
                !col.tier1Vec.empty() || (g_matchAttachmentTheme >= 2u && !col.tier2Vec.empty());
            if (hasThemeTargets && !hasThemeRefreshed(st.weaponObj, st.kitHash)) {
                const uintptr_t base = g_base.load(std::memory_order_acquire);
                if (sehQueueWeaponModelRebuild(base, st.weaponObj)) {
                    recordThemeRefreshed(st.weaponObj, st.kitHash);
                    return;
                }
            }
        }
        logMaterialProbeOnce(st.weaponHash, st.kitHash, st.weaponObj, st.cweapon);
        return;
    }

    if (g_syncRetryCount >= kMaxSyncAttempts || g_retryCooldown > 0.0) {
        return;
    }

    // Publish transient pre-ApplyCompReq theme target so immediate rebuild threads match cleanly
    publishThemeTargetsForHeldWeapon(st, col, false);

    const uintptr_t base = g_base.load(std::memory_order_acquire);
    size_t removedOk = 0;
    for (uint32_t rem : toRemove) {
        if (sehRemoveSingleComp(base, st.handle, rem)) {
            auto rmIt = g_appliedByKit.find(st.kitHash);
            if (rmIt != g_appliedByKit.end()) {
                rmIt->second.erase(rem);
                if (rmIt->second.empty()) {
                    g_appliedByKit.erase(rmIt);
                }
            }
            ++removedOk;
        }
    }

    bool appliedOk = false;
    size_t verifiedAdded = 0;
    if (!toAdd.empty()) {
        appliedOk = applyComponentsToWeaponObj(st.weaponObj, toAdd);
        if (appliedOk) {
            RawHeldWeaponPod after{};
            if (sehReadHeldWeaponRaw(base, st.handle, &after)) {
                std::unordered_set<uint32_t> afterSet;
                for (uint32_t i = 0; i < after.compCount; ++i) {
                    if (after.compIsKit[i] == 0) afterSet.insert(after.compHashes[i]);
                }
                for (uint32_t h : toAdd) {
                    if (afterSet.find(h) != afterSet.end()) {
                        ++verifiedAdded;
                        if (g_appliedByKit.find(st.kitHash) != g_appliedByKit.end() || g_appliedByKit.size() < kMaxTrackedKits) {
                            g_appliedByKit[st.kitHash].insert(h);
                        }
                    }
                }
            } else {
                if (g_appliedByKit.find(st.kitHash) != g_appliedByKit.end() || g_appliedByKit.size() < kMaxTrackedKits) {
                    auto& appliedSet = g_appliedByKit[st.kitHash];
                    for (uint32_t h : toAdd) {
                        appliedSet.insert(h);
                    }
                }
            }
            if (verifiedAdded > 0) {
                recordThemeRefreshed(st.weaponObj, st.kitHash);
            }
        }
    }

    // Always restore exact kit-native fingerprint after sync attempt (covers toRemove-only and failed toAdd)
    publishThemeTargetsForHeldWeapon(st, col, true);

    ++g_syncRetryCount;
    g_retryCooldown = kRetryCooldownSec;

    if (removedOk > 0 || appliedOk) {
        logf(VISE_LOG_INFO,
             "[GoldWeaponCustomizer] synced parent->gold (weapon=0x%08X kit=0x%08X): desired=%zu added=%zu/%zu removed=%zu (attempt=%d)",
             st.weaponHash, st.kitHash, col.desiredVec.size(),
             verifiedAdded, toAdd.size(), removedOk, g_syncRetryCount);
    }
}

void VISE_CALL onTick(void*, double dt) noexcept {
    try {
        if (!g_syncEnabled || !g_patchApplied.load(std::memory_order_acquire)) return;

        if (g_verboseLog) {
            ThemeDiagData td{};
            if (pollThemeDiag(&td, &g_lastLoggedThemeDiagSeq)) {
                logf(VISE_LOG_INFO,
                     "[GoldWeaponCustomizer] [ThemeMatch] weapon=0x%08X kit=0x%08X mode=%u reason=%u best=0x%08X (%u/%u, 2nd=%u, ov=%u, b0=%u, sp=0x%08X) keys=%u(t1=%u,t2=%u,skipB=%u) matchedE=%u patchedR=%u copOv=%u skipOv=%u p4=%llu/%llu",
                     td.weaponHash, td.kitHash, td.mode, static_cast<unsigned>(td.reason),
                     td.bestFinish, td.bodyBestCount, td.bodyTotalRegs, td.bodySecondCount,
                     static_cast<unsigned>(td.repHasOv), static_cast<unsigned>(td.repBit0), td.repSubPreset,
                     td.targetKeyCount, td.t1Keys, td.t2Keys, td.t2SkippedBase,
                     td.matchedEntries, td.patchedRegions, td.copiedOverrides, td.skippedOverrides,
                     static_cast<unsigned long long>(g_pass4Matched.load(std::memory_order_relaxed)),
                     static_cast<unsigned long long>(g_pass4Calls.load(std::memory_order_relaxed)));
            }
            if (!g_loggedStatOverlayHit) {
                const uint64_t hits = g_statOverlayHits.load(std::memory_order_relaxed);
                if (hits > 0u) {
                    g_loggedStatOverlayHit = true;
                    logf(VISE_LOG_INFO,
                         "[GoldWeaponCustomizer] [StatOverlay] float-visitor hook verified (hits=%llu)",
                         static_cast<unsigned long long>(hits));
                }
            }
        }

        if (dt < 0.0 || dt > 1.0) dt = 0.016;
        if (g_retryCooldown > 0.0) {
            g_retryCooldown = std::max(0.0, g_retryCooldown - dt);
        }

        g_inspectAccum += dt;
        g_syncAccum    += dt;

        if (g_inspectAccum < kIdleInspectInterval) return;
        g_inspectAccum = 0.0;

        HeldWeaponState st;
        if (!inspectHeldWeapon(st)) {
            if (g_activeKitHash != 0) resetActiveWeaponTracking();
            return;
        }

        const bool eligible = (st.kitHash != 0) && (!g_onlyCollectible || st.hasCollectibleTag);
        if (!eligible) {
            if (g_activeKitHash != 0) resetActiveWeaponTracking();
            return;
        }

        const bool instanceChanged =
            (st.handle[0] != g_activeHandleLo) ||
            (st.handle[1] != g_activeHandleHi) ||
            (st.weaponObj != g_activeWeaponObj) ||
            (st.kitHash   != g_activeKitHash);

        const double syncIntervalSec = static_cast<double>(g_pollMs) / 1000.0;
        if (!instanceChanged && g_syncAccum < syncIntervalSec) {
            return;
        }
        g_syncAccum = 0.0;

        if (instanceChanged) {
            resetActiveWeaponTracking();
            g_activeHandleLo  = st.handle[0];
            g_activeHandleHi  = st.handle[1];
            g_activeWeaponObj = st.weaponObj;
            g_activeKitHash   = st.kitHash;
        }

        syncHeldGoldenWeapon(st, instanceChanged);
    } catch (...) {
        // Never allow C++ exceptions to cross VISE ABI boundary
    }
}

// ============================================================================
// INI configuration loader
// ============================================================================
void loadConfig() {
    wchar_t modPath[MAX_PATH] = {};
    if (!g_module || GetModuleFileNameW(g_module, modPath, MAX_PATH) == 0) return;

    std::error_code ec;
    std::filesystem::path iniPath = std::filesystem::path(modPath).parent_path() / L"gold-weapon-customizer.ini";
    if (!std::filesystem::exists(iniPath, ec)) return;

    std::ifstream in(iniPath, std::ios::binary);
    if (!in.is_open()) return;

    std::string line;
    std::string section;
    bool first = true;
    while (std::getline(in, line)) {
        line = stripBomAndComment(std::move(line), first);
        first = false;
        if (line.empty()) continue;

        if (line.front() == '[' && line.back() == ']') {
            section = toLowerAscii(trimAscii(line.substr(1, line.size() - 2)));
            continue;
        }

        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = toLowerAscii(trimAscii(line.substr(0, eq)));
        const std::string val = trimAscii(line.substr(eq + 1));

        if (!section.empty() && section != "sync") continue;

        if (key == "enabled") {
            bool b = false;
            if (parseBoolStrict(val, b)) g_syncEnabled = b;
        } else if (key == "sync_structural") {
            bool b = false;
            if (parseBoolStrict(val, b)) g_syncStructural = b;
        } else if (key == "sync_trigger") {
            bool b = false;
            if (parseBoolStrict(val, b)) g_syncTrigger = b;
        } else if (key == "sync_barrel_stock_stats") {
            bool b = false;
            if (parseBoolStrict(val, b)) g_syncBarrelStockStats = b;
        } else if (key == "match_attachment_theme") {
            uint32_t m = 0;
            if (parseUint32Strict(val, m) && m <= 3u) {
                g_matchAttachmentTheme = m;
            }
        } else if (key == "only_collectible_tag") {
            bool b = false;
            if (parseBoolStrict(val, b)) g_onlyCollectible = b;
        } else if (key == "poll_ms") {
            uint32_t ms = 0;
            if (parseUint32Strict(val, ms)) {
                g_pollMs = std::clamp(ms, 200u, 5000u);
            }
        } else if (key == "verbose_log") {
            bool b = false;
            if (parseBoolStrict(val, b)) g_verboseLog = b;
        }
    }
}

} // namespace

// ============================================================================
// VISE Plugin Entry & Shutdown Exports
// ============================================================================
VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!host || !info) return VISE_ERR_INVALID_ARG;

    info->size      = sizeof(*info);
    info->abi_major = VISE_ABI_MAJOR;
    info->abi_minor = 6;
    info->name      = sv("Gold Weapon Customizer");
    info->version   = sv("3.1.0");
    info->author    = sv("CoGravity");

    // Require VISE ABI 1.6+ (hooks + tick + native invoke) rather than exact header minor version
    constexpr uint32_t kMinHostSize =
        static_cast<uint32_t>(offsetof(vise_host_api_v1, unregister_hook) + sizeof(host->unregister_hook));
    if (host->size < kMinHostSize || host->abi_major != 1 || host->abi_minor < 6) {
        return VISE_ERR_ABI_MISMATCH;
    }

    try {
        g_host = host;
        loadConfig();

        if (!host->register_hook || !host->unregister_hook || !host->target_image) {
            logf(VISE_LOG_ERROR, "[GoldWeaponCustomizer] required host API pointers missing");
            g_host = nullptr;
            return VISE_ERR_UNAVAILABLE;
        }
        if (host->query_capability) {
            int32_t hasHooks = 0;
            if (host->query_capability(host->ctx, sv("hooks"), &hasHooks) == VISE_OK && !hasHooks) {
                logf(VISE_LOG_ERROR, "[GoldWeaponCustomizer] host hooks capability unavailable");
                g_host = nullptr;
                return VISE_ERR_UNAVAILABLE;
            }
        }

        vise_target_image_info_v1 img{};
        img.size = sizeof(img);
        if (host->target_image(host->ctx, &img) != VISE_OK || !img.base_address) {
            logf(VISE_LOG_ERROR, "[GoldWeaponCustomizer] target_image unavailable");
            g_host = nullptr;
            return VISE_ERR_UNAVAILABLE;
        }

        if (img.image_size < kImageSizeMin || img.coff_timestamp != kImageStamp) {
            logf(VISE_LOG_ERROR, "[GoldWeaponCustomizer] unsupported game build (size=%llu stamp=0x%08X)",
                 static_cast<unsigned long long>(img.image_size), img.coff_timestamp);
            g_host = nullptr;
            return VISE_ERR_NOT_SUPPORTED;
        }

        g_base.store(static_cast<uintptr_t>(img.base_address), std::memory_order_release);

        // 1. Register required VISE hook on 0x01019110 BEFORE applying 1-byte Pass-2 patch
        vise_hook_desc_v1 hd{};
        hd.size         = sizeof(hd);
        hd.target_rva   = kRvaAddCompToSlot;
        hd.detour       = reinterpret_cast<void*>(&detourAddCompToSlot);
        hd.original     = reinterpret_cast<void**>(&g_origAddComp);
        hd.expected     = kExpectedAddCompPrologue;
        hd.expected_len = sizeof(kExpectedAddCompPrologue);

        vise_status_t hs = host->register_hook(host->ctx, &hd, &g_hookAddComp);
        if (hs != VISE_OK || !g_origAddComp) {
            logf(VISE_LOG_ERROR, "[GoldWeaponCustomizer] register_hook(0x%llX) failed: %s",
                 static_cast<unsigned long long>(kRvaAddCompToSlot), vise_status_name(hs));
            g_hookAddComp = {};
            g_host = nullptr;
            g_base.store(0, std::memory_order_release);
            return hs != VISE_OK ? hs : VISE_ERR_INTERNAL;
        }
        g_hookFilterActive.store(true, std::memory_order_release);

        if (!applyEnginePatch()) {
            g_hookFilterActive.store(false, std::memory_order_release);
            vise_status_t ust = (host->unregister_hook && vise_handle_valid(g_hookAddComp))
                ? host->unregister_hook(host->ctx, g_hookAddComp)
                : VISE_ERR_UNAVAILABLE;
            if (ust != VISE_OK) {
                logf(VISE_LOG_ERROR,
                     "[GoldWeaponCustomizer] Pass-2 patch failed and unregister_hook returned %s; staying loaded in inert passthrough mode",
                     vise_status_name(ust));
                g_host = nullptr;
                return VISE_OK;
            }
            g_hookAddComp = {};
            g_host = nullptr;
            g_base.store(0, std::memory_order_release);
            return VISE_ERR_NOT_FOUND;
        }

        int activeHooks = 1;

        // 2. Optional Path-1 stat-only barrel/stock float overlay hook (0x05334830)
        bool statOverlayOk = false;
        if (g_syncEnabled && !g_syncStructural && g_syncBarrelStockStats) {
            vise_hook_desc_v1 hStat{};
            hStat.size         = sizeof(hStat);
            hStat.target_rva   = kRvaStatEval;
            hStat.detour       = reinterpret_cast<void*>(&detourStatEval);
            hStat.original     = reinterpret_cast<void**>(&g_origStatEval);
            hStat.expected     = kExpectedStatEvalPrologue;
            hStat.expected_len = sizeof(kExpectedStatEvalPrologue);

            vise_status_t ss = host->register_hook(host->ctx, &hStat, &g_hookStatEval);
            if (ss == VISE_OK && g_origStatEval) {
                g_statOverlayActive.store(true, std::memory_order_release);
                statOverlayOk = true;
                ++activeHooks;
            } else {
                g_hookStatEval = {};
                logf(VISE_LOG_WARN,
                     "[GoldWeaponCustomizer] optional StatEval hook (0x%llX) unavailable (%s); continuing without barrel/stock stat overlay",
                     static_cast<unsigned long long>(kRvaStatEval), vise_status_name(ss));
            }
        }

        // 3. Optional Plan-B Pass-4 attachment theme matcher hook (0x012102A0)
        bool themeMatchOk = false;
        if (g_syncEnabled && g_matchAttachmentTheme > 0u) {
            vise_hook_desc_v1 hMat{};
            hMat.size         = sizeof(hMat);
            hMat.target_rva   = kRvaPass4Material;
            hMat.detour       = reinterpret_cast<void*>(&detourPass4Material);
            hMat.original     = reinterpret_cast<void**>(&g_origPass4Mat);
            hMat.expected     = kExpectedPass4Prologue;
            hMat.expected_len = sizeof(kExpectedPass4Prologue);

            vise_status_t ms = host->register_hook(host->ctx, &hMat, &g_hookPass4Mat);
            if (ms == VISE_OK && g_origPass4Mat) {
                const uintptr_t b = g_base.load(std::memory_order_acquire);
                const bool ovOk =
                    sehMemcmpEqual(reinterpret_cast<const void*>(b + kRvaSetMatFloatParam), kExpectedMatFloatSig, sizeof(kExpectedMatFloatSig)) &&
                    sehMemcmpEqual(reinterpret_cast<const void*>(b + kRvaSetMatU32A1Param), kExpectedMatU32A1Sig, sizeof(kExpectedMatU32A1Sig)) &&
                    sehMemcmpEqual(reinterpret_cast<const void*>(b + kRvaSetMatU32A2Param), kExpectedMatU32A2Sig, sizeof(kExpectedMatU32A2Sig)) &&
                    sehMemcmpEqual(reinterpret_cast<const void*>(b + kRvaSetMatU64A3Param), kExpectedMatU64A3Sig, sizeof(kExpectedMatU64A3Sig));
                g_matOverrideSettersOk.store(ovOk, std::memory_order_release);
                if (!ovOk) {
                    logf(VISE_LOG_WARN,
                         "[GoldWeaponCustomizer] matInst override setter signature mismatch; visual override copy disabled");
                }
                g_themeMatchModeAtomic.store(g_matchAttachmentTheme, std::memory_order_release);
                g_themeMatchActive.store(true, std::memory_order_release);
                themeMatchOk = true;
                ++activeHooks;
            } else {
                g_hookPass4Mat = {};
                logf(VISE_LOG_WARN,
                     "[GoldWeaponCustomizer] optional Pass4Material hook (0x%llX) unavailable (%s); continuing with native region inheritance",
                     static_cast<unsigned long long>(kRvaPass4Material), vise_status_name(ms));
            }
        }

        bool tickOk = false;
        if (g_syncEnabled && host->register_tick) {
            vise_status_t ts = host->register_tick(host->ctx, &onTick, nullptr, &g_tickHandle);
            if (ts == VISE_OK) {
                tickOk = true;
            } else {
                g_tickHandle = {};
                logf(VISE_LOG_WARN, "[GoldWeaponCustomizer] register_tick failed (%s); Pass-2 fix stays active",
                     vise_status_name(ts));
            }
        }

        logf(VISE_LOG_INFO,
             "[GoldWeaponCustomizer] v3.1.0 ready (Pass-2 active [%d hooks], parent_sync=%d, tick=%d, sync_structural=%d, sync_trigger=%d, stat_bs=%d(%d), theme=%u(%d), only_collectible=%d, poll_ms=%u, catalog=%zu weapons)",
             activeHooks,
             g_syncEnabled ? 1 : 0,
             tickOk ? 1 : 0,
             g_syncStructural ? 1 : 0,
             g_syncTrigger ? 1 : 0,
             g_syncBarrelStockStats ? 1 : 0,
             statOverlayOk ? 1 : 0,
             g_matchAttachmentTheme,
             themeMatchOk ? 1 : 0,
             g_onlyCollectible ? 1 : 0,
             g_pollMs,
             sizeof(kSyncWmWeapons) / sizeof(kSyncWmWeapons[0]));
        return VISE_OK;
    } catch (...) {
        g_hookFilterActive.store(false, std::memory_order_release);
        g_statOverlayActive.store(false, std::memory_order_release);
        g_themeMatchActive.store(false, std::memory_order_release);
        g_themeMatchModeAtomic.store(0u, std::memory_order_release);
        g_matOverrideSettersOk.store(false, std::memory_order_release);
        restoreEnginePatch(false);
        bool hookStillLive = false;
        if (host) {
            if (host->unregister_tick && vise_handle_valid(g_tickHandle)) {
                host->unregister_tick(host->ctx, g_tickHandle);
                g_tickHandle = {};
            }
            auto tryUnreg = [&](vise_handle_t& h) {
                if (host->unregister_hook && vise_handle_valid(h)) {
                    if (host->unregister_hook(host->ctx, h) != VISE_OK) {
                        hookStillLive = true;
                    } else {
                        h = {};
                    }
                }
            };
            tryUnreg(g_hookPass4Mat);
            tryUnreg(g_hookStatEval);
            tryUnreg(g_hookAddComp);
        }
        g_host = nullptr;
        if (!hookStillLive) {
            g_base.store(0, std::memory_order_release);
        }
        return hookStillLive ? VISE_OK : VISE_ERR_INTERNAL;
    }
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    try {
        g_hookFilterActive.store(false, std::memory_order_release);
        g_statOverlayActive.store(false, std::memory_order_release);
        g_themeMatchActive.store(false, std::memory_order_release);
        g_themeMatchModeAtomic.store(0u, std::memory_order_release);
        g_matOverrideSettersOk.store(false, std::memory_order_release);
        restoreEnginePatch(false);

        if (host) {
            if (host->unregister_tick && vise_handle_valid(g_tickHandle)) {
                host->unregister_tick(host->ctx, g_tickHandle);
                g_tickHandle = {};
            }
        }
        // Clear shared Seqlock state only after tick callback is unregistered (single writer quiesced).
        // Per VISE ABI 1.6 (vise.h), host removes registered hooks before calling vise_plugin_shutdown.
        clearStatOverlay();
        clearAllThemeTargets();
        g_hookAddComp = {};
        g_hookStatEval = {};
        g_hookPass4Mat = {};
        g_host = nullptr;
        g_base.store(0, std::memory_order_release);
    } catch (...) {
        g_hookFilterActive.store(false, std::memory_order_release);
        g_statOverlayActive.store(false, std::memory_order_release);
        g_themeMatchActive.store(false, std::memory_order_release);
        g_themeMatchModeAtomic.store(0u, std::memory_order_release);
        g_matOverrideSettersOk.store(false, std::memory_order_release);
        restoreEnginePatch(false);
        g_host = nullptr;
        g_base.store(0, std::memory_order_release);
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpvReserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = hModule;
        DisableThreadLibraryCalls(hModule);
    } else if (reason == DLL_PROCESS_DETACH) {
        g_hookFilterActive.store(false, std::memory_order_release);
        g_statOverlayActive.store(false, std::memory_order_release);
        g_themeMatchActive.store(false, std::memory_order_release);
        g_themeMatchModeAtomic.store(0u, std::memory_order_release);
        g_matOverrideSettersOk.store(false, std::memory_order_release);
        if (lpvReserved == nullptr) {
            restoreEnginePatch(true);
        }
    }
    return TRUE;
}
