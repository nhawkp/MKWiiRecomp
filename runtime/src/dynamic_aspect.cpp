#include "hle_stubs.h"
#include "memory.h"
#include "abi_bridge.h"
#include "guest_function_imports.h"
#include "runtime_log.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include "aurora_events.h"
#include "hle/gx/gx_dynamic_aspect.h"

#include <dolphin/vi.h>

// Advanced by GXCopyDisp (gx_copy.cpp), defined in gx_utils.cpp. Declared here
// rather than via gx_internal.h, which is private to the GX HLE sources.
extern "C" int g_gxFrameCount;

namespace {

bool g_widescreen = true;
bool g_forceAspect = false;
std::atomic_bool g_requestedForceAspect{false};
bool g_policyDirty = false;
uint32_t g_lastEggWidth43 = 0;
uint32_t g_lastEggWidth169 = 0;
float g_lastEggScaleY = 0.f;

// EGG::Screen's static canvas records (PAL). See gx_dynamic_aspect.h for the
// record layout and the anamorphic presentation model.
const uint32_t kEggScreenRecord43 = MKW_GADDR(802A3EE8);
const uint32_t kEggScreenRecord169 = MKW_GADDR(802A3EF4);
const uint32_t kEggActiveScreenPtr = MKW_GADDR(80386F14);

const uint32_t kEggScreenProjScaleX = MKW_GADDR(80386F20);
const uint32_t kEggScreenProjScaleY = MKW_GADDR(80386F24);

const uint32_t kEggScreenAspectHandler = MKW_GADDR(8023E53C);

const uint32_t kMkwUpdateAllScreens = MKW_GADDR(805653D0);
const uint32_t kMkwGfxDrawList = MKW_GADDR(809C1830);
const uint32_t kSystemManagerInstance = MKW_GADDR(80386000);
const uint32_t kSectionMgrInstance = MKW_GADDR(809C1E38);

// The title and its movie are authored as a stack of fixed-size 2D panes.
// Let the presentation pass provide clean bars outside that picture. Racing
// and menus with an expandable canvas still use the player's aspect setting.
bool FixedTitlePageVisible() {
    const uint32_t manager = Memory::Read32(kSectionMgrInstance);
    if (!manager || !Memory::Contains(manager, 4)) return false;
    const uint32_t section = Memory::Read32(manager);
    constexpr uint32_t title = 0x57, movie = 0x59, pagesOffset = 0x08;
    if (!section || !Memory::Contains(section, pagesOffset + (movie + 1) * 4)) return false;
    for (const uint32_t id : {title, movie}) {
        const uint32_t page = Memory::Read32(section + pagesOffset + id * 4);
        if (!page || !Memory::Contains(page, 12) || Memory::Read32(page + 4) != id) continue;
        const uint32_t state = Memory::Read32(page + 8);
        if (state >= 2 && state <= 5) return true; // activating through exiting
    }
    return false;
}

// The original menu bars are assembled from a curved middle picture and two
// flat strips. Fractional gaps and overlaps become visible at higher scales.
uint32_t DirectPaneChild(uint32_t parent, const char* name) {
    if (!parent || !Memory::Contains(parent, 0x1c)) return 0;
    const uint32_t sentinel = parent + 0x14;
    uint32_t link = Memory::Read32(sentinel);
    for (uint32_t count = Memory::Read32(parent + 0x10); count && link != sentinel; --count) {
        if (link < 4 || !Memory::Contains(link - 4, 0xcd)) break;
        const uint32_t pane = link - 4;
        const char* paneName = reinterpret_cast<const char*>(Memory::GetPointer(pane + 0xbc));
        if (std::strncmp(paneName, name, 16) == 0) return pane;
        link = Memory::Read32(link);
    }
    return 0;
}

void AlignMenuBar(uint32_t root) {
    uint32_t parent = DirectPaneChild(root, "obi_top");
    if (parent) parent = DirectPaneChild(parent, "title_null");
    else parent = DirectPaneChild(DirectPaneChild(root, "bottom_all_null"), "obi_bottom");
    const uint32_t left = DirectPaneChild(parent, "obi_base_l");
    if (!left) return;
    const uint32_t middle = DirectPaneChild(left, "obi_base_c");
    const uint32_t right = DirectPaneChild(left, "obi_base_r");
    if (!middle || !right) return;
    constexpr uint32_t x = 0x2c, scaleX = 0x44, width = 0x4c, origin = 0xba;
    if (Memory::Read8(left + origin) % 3 != 0 || Memory::Read8(right + origin) % 3 != 0 ||
        Memory::ReadFloat32(right + scaleX) != 1.f) return;
    const float middleWidth = Memory::ReadFloat32(middle + width) * Memory::ReadFloat32(middle + scaleX);
    const float start = Memory::ReadFloat32(middle + x) - .5f * (Memory::Read8(middle + origin) % 3) * middleWidth;
    const float end = start + middleWidth;
    const float rightX = Memory::ReadFloat32(right + x);
    // Keep intentional spacing in differently authored layouts and keep both outer edges fixed.
    const float leftGap = start - Memory::ReadFloat32(left + width);
    const float rightGap = rightX - end;
    if (!(std::abs(leftGap) <= 1.01f && std::abs(rightGap) <= 1.01f)) return;
    if (leftGap == 0.f && rightGap == 0.f) return;
    Memory::WriteFloat32(left + width, start);
    Memory::WriteFloat32(right + width, Memory::ReadFloat32(right + width) + rightGap);
    Memory::WriteFloat32(right + x, end);
    RT_LOGF("presentation", "Aligned menu bar joins (%.3f, %.3f layout units)\n", leftGap, rightGap);
}

// The draw list is an nw4r::ut::List: +0x00 head, +0x04 tail, +0x08 u16 count,
// +0x0A u16 link offset, with next = *(node + linkOffset + 4) (List_GetNext,
// 0x800AF180).
constexpr uint32_t kMkwGfxDrawListLinkOffset = 0x0Au;

const uint32_t kMkwGfxOffscreenList = MKW_GADDR(809C183C);
constexpr uint32_t kMkwGfxOffscreenNodeScreenSlot = 0x10u;
constexpr uint32_t kEggScreenVTableOffset = 0x38u;
const uint32_t kEggScreenVTable = MKW_GADDR(802A3F0C);
const uint32_t kMkwScreenVTable = MKW_GADDR(808B4C20);
constexpr uint32_t kEggScreenFlagsOffset = 0x34u;
constexpr uint16_t kEggScreenFlagFramebufferCanvas = 0x0008u;
constexpr uint16_t kEggScreenFlagKeepFrustumScale = 0x0040u;
constexpr uint32_t kMkwGfxNodeScreenSlots[] = {0x10u, 0x28u, 0x2Cu};

bool IsEggScreen(uint32_t address) {
    if (address == 0 || (address & 3u) != 0 || !Memory::Contains(address, 0x40u)) {
        return false;
    }
    const uint32_t vtable = Memory::Read32(address + kEggScreenVTableOffset);
    return vtable == kMkwScreenVTable || vtable == kEggScreenVTable;
}

void KeepFrustumScale(uint32_t screen) {
    if (!IsEggScreen(screen)) {
        return;
    }
    const uint16_t flags = Memory::Read16(screen + kEggScreenFlagsOffset);
    if ((flags & kEggScreenFlagKeepFrustumScale) != 0) {
        return;
    }
    Memory::Write16(screen + kEggScreenFlagsOffset,
                    static_cast<uint16_t>(flags | kEggScreenFlagKeepFrustumScale));
}

void KeepFrustumScaleOnFramebufferCanvasScreen(uint32_t screen) {
    if (!IsEggScreen(screen) ||
        (Memory::Read16(screen + kEggScreenFlagsOffset) &
         kEggScreenFlagFramebufferCanvas) == 0) {
        return;
    }
    KeepFrustumScale(screen);
}

// Walk one gfx-node list. On the on-screen list only screens that have already
// declared themselves framebuffer-canvas (bit 3) may be bypassed. On the
// offscreen list every screen is offscreen by construction, so no predicate is
// needed - and none would work anyway, because bit 3 is only set inside the
// bake itself.
void SweepGfxNodeList(uint32_t list, bool offscreenList) {
    if (!Memory::Contains(list, 0x0Cu)) {
        return;
    }
    const uint32_t linkOffset = Memory::Read16(list + kMkwGfxDrawListLinkOffset);
    // The on-screen walk also reads the menu node's parked-screen slots at
    // +0x28/+0x2C, which sit past the link words on small nodes.
    const uint32_t nodeSpan =
        std::max(linkOffset + 8u, offscreenList ? 0u : kMkwGfxNodeScreenSlots[2] + 4u);
    uint32_t node = Memory::Read32(list);
    for (int guard = 0; node != 0 && guard < 64; ++guard) {
        if (!Memory::Contains(node, nodeSpan)) {
            break;
        }
        if (offscreenList) {
            KeepFrustumScale(Memory::Read32(node + kMkwGfxOffscreenNodeScreenSlot));
        } else {
            for (const uint32_t slot : kMkwGfxNodeScreenSlots) {
                KeepFrustumScaleOnFramebufferCanvasScreen(Memory::Read32(node + slot));
            }
        }
        node = Memory::Read32(node + linkOffset + 4u);
    }
}

// Vertical expansion rides EGG::Screen's global scale, which any screen without bit 6 imports
// at projection-build time. MKW's offscreen passes only set bit 3 (fixed-size framebuffer canvas,
// record 2), so without this bypass they'd inherit the expansion and render vertically squashed.
// Re-arms every scene transition since the offscreen renderer is a per-scene singleton.
void AssertOffscreenScreenBypass() {
    SweepGfxNodeList(kMkwGfxDrawList, /*offscreenList=*/false);
    SweepGfxNodeList(kMkwGfxOffscreenList, /*offscreenList=*/true);
}

void WriteEggScreenRecord(uint32_t recordAddr, uint32_t width) {
    Memory::Write16(recordAddr, static_cast<uint16_t>(width));
    Memory::Write16(recordAddr + 0x02u,
                    static_cast<uint16_t>(MkwDynamicAspect::kEggScreenHeight));
    Memory::WriteFloat32(recordAddr + 0x04u, MkwDynamicAspect::EggHorizontalScale(width));
    Memory::WriteFloat32(recordAddr + 0x08u, 1.0f);
}

void ApplyEggScreenRecords(uint32_t surfaceWidth, uint32_t surfaceHeight) {
    using namespace MkwDynamicAspect;
    if (g_forceAspect) {
        surfaceWidth = g_widescreen ? 16u : 4u;
        surfaceHeight = g_widescreen ? 9u : 3u;
    }
    const float referenceAspect = g_widescreen ? kPresentationAspect169 : kPresentationAspect43;
    const uint32_t width43 =
        EggRecordWidth(kEggRecordWidth43, surfaceWidth, surfaceHeight, referenceAspect);
    const uint32_t width169 =
        EggRecordWidth(kEggRecordWidth169, surfaceWidth, surfaceHeight);
    WriteEggScreenRecord(kEggScreenRecord43, width43);
    WriteEggScreenRecord(kEggScreenRecord169, width169);
    Memory::WriteFloat32(kEggScreenProjScaleX, 1.0f);
    const float scaleY = VerticalExpansion(surfaceWidth, surfaceHeight, referenceAspect);
    Memory::WriteFloat32(kEggScreenProjScaleY, scaleY);
    AssertOffscreenScreenBypass();
    if (width43 == g_lastEggWidth43 && width169 == g_lastEggWidth169 && scaleY == g_lastEggScaleY) {
        return;
    }
    g_lastEggWidth43 = width43;
    g_lastEggWidth169 = width169;
    g_lastEggScaleY = scaleY;
    CpuContext callbackCpu = GetPersistentCpuContext();
    if (Memory::Read32(kSystemManagerInstance) != 0 && Memory::Read32(kMkwGfxDrawList) != 0) {
        InvokeIndirectCpu(kMkwUpdateAllScreens, &callbackCpu);
        return;
    }
    if (Memory::Read32(kEggActiveScreenPtr) != 0) {
        InvokeIndirectCpu(kEggScreenAspectHandler, &callbackCpu);
    }
}

} // namespace

// Adjust the live pane objects once after layout construction. The disc
// resources stay immutable and drawing the bars needs no additional work.
static void BuildMenuLayout(CpuContext* ctx) {
    const uint32_t layout = ctx->gpr[3];
    MKW_GUEST_NEXT(8007A170)(ctx);
    if (ctx->gpr[3] && layout && Memory::Contains(layout, 0x14))
        AlignMenuBar(Memory::Read32(layout + 0x10));
}
REGISTER_NATIVE_WRAPPER_AS(0x8007A170, BuildMenuLayout, "BuildMenuLayout");


void AssertMkwOffscreenScreenBypass() {
    static int lastSweptFrame = -1;
    if (lastSweptFrame == g_gxFrameCount) {
        return;
    }
    lastSweptFrame = g_gxFrameCount;
    AssertOffscreenScreenBypass();
}

void UpdateMkwDynamicAspectSurface(uint32_t surfaceWidth, uint32_t surfaceHeight) {
    const bool requestedForceAspect = g_requestedForceAspect.load(std::memory_order_acquire) || FixedTitlePageVisible();
    if (g_forceAspect != requestedForceAspect) {
        g_forceAspect = requestedForceAspect;
        g_policyDirty = true;
        RT_LOGF("presentation", "Game picture: %s aspect\n", g_forceAspect ? "fixed" : "dynamic");
    }
    if (surfaceWidth == 0 || surfaceHeight == 0) {
        return;
    }
    if (g_policyDirty) {
        if (g_forceAspect && !g_widescreen) {
            AuroraSetViewportPolicy(AURORA_VIEWPORT_FIT);
            VILockAspectRatio(4, 3);
        } else {
            AuroraSetViewportPolicy(g_forceAspect ? AURORA_VIEWPORT_16_9 : AURORA_VIEWPORT_STRETCH);
            VIUnlockAspectRatio();
        }
        g_policyDirty = false;
    }
    ApplyEggScreenRecords(surfaceWidth, surfaceHeight);
}

void SetMkwForceAspect(bool enabled) {
    g_requestedForceAspect.store(enabled, std::memory_order_release);
}

void ConfigureMkwDynamicAspect(bool widescreen, bool forceAspect, uint32_t surfaceWidth, uint32_t surfaceHeight) {
    g_widescreen = widescreen;
    g_forceAspect = forceAspect;
    g_requestedForceAspect.store(forceAspect, std::memory_order_relaxed);
    g_policyDirty = true;
    g_dynamicAspectRatioEnabled = true;
    g_lastEggWidth43 = 0;
    g_lastEggWidth169 = 0;
    g_lastEggScaleY = 0.f;
    ApplyEggScreenRecords(surfaceWidth, surfaceHeight);
}
