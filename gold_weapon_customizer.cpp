// Gold Weapon Customizer v3.0.0 (gold-weapon-customizer.asi) for GTA VI 1.0.2.1 (VISE ABI 1.6+)
//
// Pure background parent-to-gold native attachment auto-sync (zero shop hooks, zero hotkeys, zero UI):
// 1. Engine Pass-2 fix (zero SWB / VISE / Home-Makeup hook overlap):
//    - 1-byte atomic jump-target patch at RVA 0x01018BAE (0x84 -> 0x23 inside CWeapon::ApplyComponents
//      RVA 0x01018570) so Pass 2 runs after Pass 1 expands a Golden/Unique Kit (trait 0x0F).
//    - Single VISE hook on RVA 0x01019110 (SlotTable::AddOrReplaceComponent), strictly filtered to
//      return address (base + 0x0101872D), skipping the Kit meta-component during Pass 2.
// 2. Native Inventory Parent-to-Gold Auto-Sync:
//    - Customize the standard parent weapon at Ammu-Nation as normal (native prices, UI, and save).
//    - When holding any Golden/Unique Kit weapon, reads the parent weapon's standard base part
//      fitted children directly from the game's live Inventory tree via read-only natives
//      (0x5C09919CEC2DCB5D, 0xA71ADD9A96D61DDE, 0x3B546F7668FF1710, 0xD4C7C4BB3265B7A0).
//    - Three-layer filter preserves unique skins and geometry:
//      (a) Never syncs cosmetic finishes/paints/camos/engravings (finish != 0 or Engraving).
//      (b) Never syncs stock/default parts (flags & 1).
//      (c) Tactical functional slots synced by default; structural upgrades gated by sync_structural=0/1;
//          every candidate cross-checked against live CWeaponInfo compatible component groups.
//    - Applies synced attachments via 0x03B16CB0 and removes unequipped ones via 0x04AA4F10.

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
// Binary-verified GTA VI 1.0.2.1 constants & RVAs (1 hook total, zero overlap)
// ============================================================================
constexpr uint64_t kImageSizeMin = 184995840ULL;
constexpr uint32_t kImageStamp   = 0x6AF783D4u;

// Pass-2 engine fix (CWeapon::ApplyComponents + SlotTable::AddOrReplaceComponent)
constexpr uint64_t kRvaKitEndCheck   = 0x01018BA4ULL; // 14-byte signature anchor
constexpr uint64_t kRvaKitEndJmp     = 0x01018BADULL; // 5-byte jmp 0x01018736 -> jmp 0x010186D5
constexpr uint64_t kRvaPass2CallRet  = 0x0101872DULL; // return address of Pass 2 call 0x01019110
constexpr uint64_t kRvaAddCompToSlot = 0x01019110ULL; // uint8_t(void* slotTable, void** compPtr, void* cb)

// Verified direct-call engine helpers (script tick thread only, never hooked)
constexpr uint64_t kRvaResolveEntity = 0x0133BBD0ULL; // uintptr_t(const uint64_t* handle16)
constexpr uint64_t kRvaGetWeaponObj  = 0x04F39FD0ULL; // uintptr_t(uint32_t entityId)
constexpr uint64_t kRvaAddHashToReq  = 0x02551070ULL; // void(WeaponCompRequest* req, uint32_t compHash)
constexpr uint64_t kRvaApplyCompReq  = 0x03B16CB0ULL; // void(uintptr_t weaponObj, WeaponCompRequest* req)
constexpr uint64_t kRvaRemoveSingle  = 0x04AA4F10ULL; // uint8_t(const uint64_t* handle16, uint32_t compHash)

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
using AddCompToSlotFn = uint8_t(__fastcall*)(void* slotTable, void** compPtr, void* cb);
using ResolveEntityFn = uintptr_t(__fastcall*)(const uint64_t* handle16);
using GetWeaponObjFn  = uintptr_t(__fastcall*)(uint32_t entityId);
using ReqAddHashFn    = void(__fastcall*)(WeaponCompRequest* req, uint32_t compHash);
using ApplyCompReqFn  = void(__fastcall*)(uintptr_t weaponObj, WeaponCompRequest* req);
using RemoveSingleFn  = uint8_t(__fastcall*)(const uint64_t* handle16, uint32_t compHash);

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
// Plugin globals & configuration (zero containers touched by hook!)
// ============================================================================
HMODULE                 g_module = nullptr;
const vise_host_api_v1* g_host   = nullptr;
std::atomic<uintptr_t>  g_base{ 0 };

vise_handle_t g_hookAddComp{};
vise_handle_t g_tickHandle{};

AddCompToSlotFn   g_origAddComp = nullptr;
std::atomic<bool> g_hookFilterActive{ false };
std::atomic<bool> g_patchApplied{ false };
std::atomic_flag  g_patchOpLock = ATOMIC_FLAG_INIT;

// Configurable settings (loaded from plugins\gold-weapon-customizer.ini)
bool     g_syncEnabled       = true;
bool     g_syncStructural    = false; // Default 0: tactical attachments only
bool     g_onlyCollectible   = false; // Default 0: all kit weapons (all 130 unique/gold)
uint32_t g_pollMs            = 500u;
bool     g_verboseLog        = false;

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

// Tracks component hashes actually applied by sync per kitHash (survives weapon swaps so
// removing an attachment at Ammu-Nation still removes it if the game reuses the live weaponObj;
// never records native Kit built-in components because only missing hashes enter toAdd).
std::unordered_map<uint32_t, std::unordered_set<uint32_t>> g_appliedByKit;
constexpr size_t kMaxTrackedKits = 256u;

// Deduplicated one-time diagnostic trackers (script thread only)
std::unordered_set<uint32_t> g_loggedMissingParent;
std::unordered_set<uint64_t> g_loggedKitDiag;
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

// ============================================================================
// Engine Hook & 1-Byte Atomic Pass-2 Patch (strictly non-blocking on detach)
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
// Structural upgrade slots (only synced when sync_structural=1):
//   0:  Parts|Barrel, 2: Parts|Grip, 3: Parts|Handguard, 9: Parts|Stock,
//   25: Parts|Handle, 26: Parts|Trigger, 29: Parts|Frame, 30: Parts|Magwell,
//   31: Parts|Slide, 32: Parts|Receiver, 33: Parts|Forend, 34: Parts|Pistol Grip,
//   37: Parts|Furniture
// Cosmetic / Finish / Engraving slots (NEVER synced):
//   10..24, 27..28 (finish != 0), 36: Parts|Engraving
bool isSlotKindAllowed(uint16_t kind, bool allowStructural) {
    switch (kind) {
        case 1u:
        case 4u:
        case 5u:
        case 6u:
        case 7u:
        case 8u:
        case 35u:
            return true;
        case 0u:
        case 2u:
        case 3u:
        case 9u:
        case 25u:
        case 26u:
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

void collectDesiredFromStdBase(int32_t inv, const InvGuid& stdBaseGuid, uint32_t stdBaseKids,
                               const HeldWeaponState& st, const SyncWmWeapon* wm,
                               std::vector<uint32_t>& outDesiredVec,
                               std::unordered_set<uint32_t>& outDesiredSet,
                               CollectStats* outStats) {
    outDesiredVec.clear();
    outDesiredSet.clear();
    if (outStats) *outStats = {};
    if (!stdBaseGuid.valid() || stdBaseKids == 0) return;

    std::unordered_set<uint32_t> seenSlots;
    int budget = 256;

    auto walk = [&](auto&& self, const InvGuid& parentGuid, uint32_t kidsCount, int depth) -> void {
        const uint32_t limit = std::min(kidsCount, 64u);
        for (uint32_t i = 0; i < limit && budget > 0; ++i) {
            --budget;
            InvRec k;
            if (!invGetChild(inv, parentGuid, i, &k)) continue;

            if (k.isFitted()) {
                if (outStats) ++outStats->fittedTotal;
                const uint32_t itemHash = k.item();
                const uint32_t slotHash = k.slot();

                if (itemHash != 0 && itemHash != st.kitHash && itemHash != wm->basePart &&
                    seenSlots.find(slotHash) == seenSlots.end()) {
                    for (uint16_t n = 0; n < wm->count; ++n) {
                        const SyncWmSlot& sl = kSyncWmSlots[wm->first + n];
                        if (sl.slot != slotHash) continue;

                        if (outStats) ++outStats->matchedSlot;
                        seenSlots.insert(slotHash);
                        if (sl.finish != 0) break; // Never sync cosmetic finishes/paints/camos
                        if (!isSlotKindAllowed(sl.kind, g_syncStructural)) break;
                        if (outStats) ++outStats->allowedKind;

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
                        if (outStats) ++outStats->nonDefault;

                        // Verified: itemHash is actively fitted on this exact weapon's standard basePart
                        // in the live Inventory tree AND matched in kSyncWmSlots/kSyncWmParts for wm->weapon.
                        // Engine 0x02551070 (reqAddHash) also validates component existence before applying.
                        if (outDesiredVec.size() < kMaxInlineWeaponComps && outDesiredSet.insert(itemHash).second) {
                            outDesiredVec.push_back(itemHash);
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

void resetActiveWeaponTracking() {
    g_activeHandleLo  = 0;
    g_activeHandleHi  = 0;
    g_activeWeaponObj = 0;
    g_activeKitHash   = 0;
    g_hasLastDesired  = false;
    g_lastDesiredSig  = 0;
    g_syncRetryCount  = 0;
    g_retryCooldown   = 0.0;
}

void syncHeldGoldenWeapon(const HeldWeaponState& st, bool instanceChanged) {
    const uint64_t kitDiagKey = (static_cast<uint64_t>(st.weaponHash) << 32) | st.kitHash;
    const bool logDiag = (g_loggedKitDiag.size() < kMaxDiagEntries && g_loggedKitDiag.insert(kitDiagKey).second);

    const SyncWmWeapon* wm = findSyncWmWeapon(st.weaponHash);
    if (!wm) {
        if (logDiag && g_verboseLog) {
            logf(VISE_LOG_INFO, "[GoldWeaponCustomizer] diag weapon=0x%08X kit=0x%08X: not in sync catalog",
                 st.weaponHash, st.kitHash);
        }
        return;
    }

    int32_t inv = -1;
    if (!invGetPedId(st.ped, &inv)) {
        if (logDiag && g_verboseLog) {
            logf(VISE_LOG_INFO, "[GoldWeaponCustomizer] diag weapon=0x%08X kit=0x%08X: invGetPedId failed",
                 st.weaponHash, st.kitHash);
        }
        return;
    }

    InvGuid stdBaseGuid{};
    uint32_t stdBaseKids = 0;
    if (!findParentStdBase(inv, st, wm, &stdBaseGuid, &stdBaseKids)) {
        if (g_verboseLog && g_loggedMissingParent.size() < kMaxDiagEntries &&
            g_loggedMissingParent.insert(st.kitHash).second) {
            logf(VISE_LOG_INFO,
                 "[GoldWeaponCustomizer] no standard parent basePart (0x%08X) found in inventory for kit=0x%08X weapon=0x%08X",
                 wm->basePart, st.kitHash, st.weaponHash);
        }
        return;
    }

    std::vector<uint32_t> desiredVec;
    std::unordered_set<uint32_t> desiredSet;
    CollectStats cstats{};
    collectDesiredFromStdBase(inv, stdBaseGuid, stdBaseKids, st, wm, desiredVec, desiredSet, &cstats);

    if (logDiag && g_verboseLog) {
        logf(VISE_LOG_INFO,
             "[GoldWeaponCustomizer] diag weapon=0x%08X kit=0x%08X tag=%d inv=%d stdKids=%u fitted=%u slot=%u allowed=%u nonDef=%u desired=%zu eq=%zu",
             st.weaponHash, st.kitHash, st.hasCollectibleTag ? 1 : 0, inv, stdBaseKids,
             cstats.fittedTotal, cstats.matchedSlot, cstats.allowedKind, cstats.nonDefault,
             desiredVec.size(), st.equippedSet.size());
    }

    const uint64_t sig = computeSortedSig(desiredVec);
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
                if (desiredSet.find(*it) == desiredSet.end()) {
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
    for (uint32_t want : desiredVec) {
        if (st.equippedSet.find(want) == st.equippedSet.end()) {
            toAdd.push_back(want);
        }
    }

    if (toRemove.empty() && toAdd.empty()) {
        g_syncRetryCount = 0;
        return;
    }

    if (g_syncRetryCount >= kMaxSyncAttempts || g_retryCooldown > 0.0) {
        return;
    }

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
        }
    }

    ++g_syncRetryCount;
    g_retryCooldown = kRetryCooldownSec;

    if (removedOk > 0 || appliedOk) {
        logf(VISE_LOG_INFO,
             "[GoldWeaponCustomizer] synced parent->gold (weapon=0x%08X kit=0x%08X): desired=%zu added=%zu/%zu removed=%zu (attempt=%d)",
             st.weaponHash, st.kitHash, desiredVec.size(),
             verifiedAdded, toAdd.size(), removedOk, g_syncRetryCount);
    }
}

void VISE_CALL onTick(void*, double dt) noexcept {
    try {
        if (!g_syncEnabled || !g_patchApplied.load(std::memory_order_acquire)) return;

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
    info->version   = sv("3.0.2");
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

        // Register our sole VISE hook on 0x01019110 BEFORE applying 1-byte Pass-2 patch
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
                // Per VISE ABI 1.6, hook remains live when unregister_hook fails: stay loaded inert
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
             "[GoldWeaponCustomizer] v3.0.2 ready (Pass-2 active [1 hook], parent_sync=%d, tick=%d, sync_structural=%d, only_collectible=%d, poll_ms=%u, catalog=%zu weapons)",
             g_syncEnabled ? 1 : 0,
             tickOk ? 1 : 0,
             g_syncStructural ? 1 : 0,
             g_onlyCollectible ? 1 : 0,
             g_pollMs,
             sizeof(kSyncWmWeapons) / sizeof(kSyncWmWeapons[0]));
        return VISE_OK;
    } catch (...) {
        g_hookFilterActive.store(false, std::memory_order_release);
        restoreEnginePatch(false);
        bool hookStillLive = false;
        if (host) {
            if (host->unregister_tick && vise_handle_valid(g_tickHandle)) {
                host->unregister_tick(host->ctx, g_tickHandle);
                g_tickHandle = {};
            }
            if (host->unregister_hook && vise_handle_valid(g_hookAddComp)) {
                if (host->unregister_hook(host->ctx, g_hookAddComp) != VISE_OK) {
                    hookStillLive = true;
                } else {
                    g_hookAddComp = {};
                }
            }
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
        restoreEnginePatch(false);

        if (host) {
            if (host->unregister_tick && vise_handle_valid(g_tickHandle)) {
                host->unregister_tick(host->ctx, g_tickHandle);
                g_tickHandle = {};
            }
        }
        g_hookAddComp = {};
        g_host = nullptr;
        g_base.store(0, std::memory_order_release);
    } catch (...) {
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
        if (lpvReserved == nullptr) {
            restoreEnginePatch(true);
        }
    }
    return TRUE;
}
