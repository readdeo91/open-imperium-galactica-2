// The design screen's globals in the game's memory image (misc.c's names), shared by
// design.cpp and design_draw.cpp.
#pragma once

#include <cstdint>

namespace ig2::ui::design {

inline int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

// the screen's state
constexpr uint32_t kSceneDrawn = 0x830e88, kPlayOpening = 0x6c7780, kEnterValue = 0x833a34;
constexpr uint32_t kRowReveal = 0x830dfc; // 15 ints
constexpr uint32_t kDesignChanged = 0x830f2c, kRestoring = 0x831586, kPulsePhase = 0x830ef4;
constexpr uint32_t kClock = 0x833a24, kBackgroundPulse = 0x830e64, kPulseScale = 0x831ba0;
constexpr uint32_t kModelSwapDir = 0x830de4, kModelSwapOffset = 0x833a40, kModelSwapDistance = 0x6c777c;
constexpr uint32_t kShownModel = 0x830e98, kWantedModel = 0x830e54, kCarouselModelsLoaded = 0x831560;
constexpr uint32_t kChassisModels = 0x831bac; // 0x138 a model: +8 shown, +9 loaded, +0x120 pod coloured (20)
constexpr uint32_t kModelScale = 0x6c7788;    // g_DesignUI_ChassisModelScale (floats)
constexpr uint32_t kModelFileNames = 0x6c77ec; // g_DesignUI_ChassisModelFileNames (pointers)
constexpr uint32_t kPodMarkState = 0x8315c8, kFlyInDone = 0x831585, kEditing = 0x830e48;
constexpr uint32_t kCarouselFlyIn = 0x830dec, kCarouselHovering = 0x830f38, kPickSlotFromList = 0x830df9;
constexpr uint32_t kPodHeld = 0x830e68, kPodHoldTicks = 0x831554, kModelSlidIn = 0x833a46;
constexpr uint32_t kPressedButton = 0x830e84, kPrevPressedButton = 0x830ef8, kButtonPressNew = 0x833a70;
constexpr uint32_t kButtonPressFrame = 0x833a6c, kButtonPressReturning = 0x833a71;
constexpr uint32_t kPickedPodObject = 0x831588, kSelectedPodIndex = 0x830e4c, kPodPickUnused = 0x8315bc;
constexpr uint32_t kModelDragging = 0x830e94, kDragLastX = 0x830e90, kDragLastY = 0x830e8c;
constexpr uint32_t kModelSpinX = 0x830da4, kModelSpinY = 0x830da8;
constexpr uint32_t kClosing = 0x833a68, kOpened = 0x833a69, kOpenFrame = 0x83157c;
constexpr uint32_t kMakeEmptyHover = 0x830ec8, kListSlotToPick = 0x831580;
constexpr uint32_t kEditMode = 0x833a38, kItemMenuOpen = 0x831584, kSlotItemMenuOpen = 0x830e50;
constexpr uint32_t kChassisMenuOpen = 0x830df8, kSellMenuOpen = 0x833a20, kNewVersionMenuOpen = 0x830ec9;
constexpr uint32_t kListScroll = 0x96df6c, kSelectedSlot = 0x830e80, kSelectedDesign = 0x9903b8;
constexpr uint32_t kListPos = 0x982d34, kListCount = 0x990be0;
constexpr uint32_t kCameFromView = 0x833a48, kCloseToView = 0x833a4c;
constexpr uint32_t kChild0BaseX = 0x833a50, kChild0BaseY = 0x833a54, kChild0BaseZ = 0x833a58;
constexpr uint32_t kCarouselOpen = 0x830e78, kCarouselPicked = 0x830e7c, kCarouselDir = 0x833a30;
constexpr uint32_t kCarouselCount = 0x833a60, kCarouselShown = 0x833a64;
constexpr uint32_t kCarouselItems = 0x830f40; // 0x24 an item: +0 shown, +4 item, +0x20 highlighted, +0x21 loaded
constexpr uint32_t kPodHitCount = 0x830e44, kPodHitObject = 0x831590, kPodHitSlot = 0x830ecc, kPodHitDepth = 0x830dbc;
constexpr uint32_t kMenuHover = 0x831b9c, kPodResetUnused = 0x833a3c;
constexpr uint32_t kFlyInTargetX = 0x830ea8, kFlyInTargetY = 0x830eac, kFlyInTargetZ = 0x830eb0;
constexpr uint32_t kCountUpHold = 0x833a74, kCountDownHold = 0x833a78;
constexpr uint32_t kSlotCountDownHold = 0x833a7c, kSlotCountUpHold = 0x833a80;
constexpr uint32_t kPanels = 0x8315d0, kBrightness = 0x831738, kFlash = 0x8319b0, kFlashKind = 0x831a28;
constexpr uint32_t kPanelsTime = 0x831aa8;
// the panels' places
constexpr uint32_t kLeftPanelW = 0x830da0, kLeftPanelX = 0x830df0, kBottomRightPanelX = 0x830ec0;
constexpr uint32_t kSidePanelsY = 0x830db0, kBottomRightPanelW = 0x830e38, kBottomLeftPanelX = 0x830ec4;
constexpr uint32_t kBottomLeftPanelW = 0x830e40, kRightPanelX = 0x830db4, kSidePanelsH = 0x830dac;
constexpr uint32_t kRightPanelW = 0x830e3c, kBottomPanelsY = 0x830e9c, kBottomPanelsH = 0x830eb8;
constexpr uint32_t kTopPanelX = 0x830df4, kTopPanelY = 0x830de8, kTopPanelW = 0x830bd0, kTopPanelH = 0x830db8;
constexpr uint32_t kBottomRightPanelY = 0x830ea0, kBottomRightPanelH = 0x830ebc;
// places of the texts and menus (constants of the data section)
constexpr uint32_t kSlotItemMenuX = 0x6c76f0, kSellMenuX = 0x6c76f8, kSellMenuY = 0x6c76fc;
constexpr uint32_t kNewVersionMenuChars = 0x6c7700, kSlotListX = 0x6c7704, kSlotListY = 0x6c7708;
constexpr uint32_t kListX = 0x6c770c, kListY = 0x6c7710, kLabelX = 0x6c7714, kNameY = 0x6c7718;
constexpr uint32_t kValueY = 0x6c771c, kValueY2 = 0x6c7720, kNameX = 0x6c7724;
constexpr uint32_t kScrollBarX = 0x6c7728, kScrollBarY = 0x6c772c;
constexpr uint32_t kSpriteTable = 0x6c7178; // g_DesignUI_SpriteTable
// the edited design (g_DesignUI_EditDesign, a 0x84-byte record)
constexpr uint32_t kEditDesign = 0x96e338;
// the game's
constexpr uint32_t kPlayer = 0x6d2c68, kViewMode = 0x99c008, kInitDone = 0x9903b4, kSetUpViewMode = 0x96e328;
constexpr uint32_t kOpeningOption = 0x6d2c64; // g_Option_KellKinyitasDefault
constexpr uint32_t kMouseX = 0xa03b7c, kMouseY = 0xa03b78;
constexpr uint32_t kPressed = 0xa03b3b, kReleased = 0xa03b50, kLeftDown = 0xa03b6a, kRightDown = 0xa03b5d;
constexpr uint32_t kHover = 0x990394, kHoverID = 0x993e68, kHoverLocked = 0xa03b6c, kCursorShape = 0xa08920;
constexpr uint32_t kMult = 0x6ca1f0, kLayer = 0x6d1718;
constexpr uint32_t kTextEditActive = 0x96e31c, kTextEditField = 0x99658c, kTextEditBuffer = 0x996964;
constexpr uint32_t kTextEditCursor = 0x993a18, kTextEditMaxLen = 0x990064, kTextEditX = 0x992ce0;
constexpr uint32_t kTextEditY = 0x992ce4, kTextEditFont = 0x993e64, kTextEditColour = 0x990c18;
constexpr uint32_t kTextEditReplace = 0x9828ec;
constexpr uint32_t kItems = 0x982d38; // g_Item_Name: 0x114 an item; +0x24 MaxPerSlot, +0x26 the prerequisite flag, +0x45 + e status
constexpr uint32_t kChassis = 0x6d3e70; // 0x24 a chassis: +8 model number, +0xc hull item
constexpr uint32_t kSlotLayout = 0x6bd988; // g_DesignSlotLayout_Base: (slot + (chassis + set * 0x1b) * 0xc) * 8: type, capacity
constexpr uint32_t kSlotTypes = 0x6bd150;  // 0x54 a type: +0 id, +4 name; to 0x6be3b0
constexpr uint32_t kRaceSlotSet = 0x6c7730;
constexpr uint32_t kEmpireRace = 0x96e438;
constexpr uint32_t kNumDesigns = 0x9828f4; // g_EmpireNumUnitDesigns_E1 [empire - 1]

inline uint32_t item_rec(int i) { return kItems + static_cast<uint32_t>(i) * 0x114; }
inline uint32_t chassis_rec(int c) { return kChassis + static_cast<uint32_t>(c) * 0x24; }
inline uint32_t model_rec(int m) { return kChassisModels + static_cast<uint32_t>(m) * 0x138; }
inline uint32_t carousel_rec(int i) { return kCarouselItems + static_cast<uint32_t>(i) * 0x24; }
// a slot's layout record: (slot + (chassis + set * 0x1b) * 0xc) * 8
inline uint32_t layout_rec(int set, int chassis, int slot)
{
    return kSlotLayout + static_cast<uint32_t>((slot + (chassis + set * 0x1b) * 0xc) * 8);
}

} // namespace ig2::ui::design
