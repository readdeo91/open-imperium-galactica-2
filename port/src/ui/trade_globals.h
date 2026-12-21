// The trade screen's globals in the game's memory image (misc.c's names), shared by
// trade.cpp and trade_draw.cpp.
#pragma once

#include <cstdint>

namespace ig2::ui::trade {

inline int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

constexpr int kNone = 50000; // g_TradeUI_SelectedRow: no row

// the market (g_MarketSlots, 0x84 a slot)
constexpr uint32_t kSlots = 0x99ca88, kSlotCount = 0xba4978; // g_MarketSlots, g_Market_SlotCount
constexpr uint32_t kSlotKind = 0x16, kSlotPrice = 0x24, kSlotFirepower = 0x2c, kSlotSoldInFives = 0x36;
constexpr uint32_t kSlotStat = 0x3c, kSlotRace = 0x40, kSlotChassis = 0x44, kSlotHull = 0x48;
constexpr uint32_t kSlotSlots = 0x4c, kSlotItems = 0x50, kSlotCounts = 0x5d, kSlotQuantity = 0x6c;
constexpr uint32_t kRecordCounts = 0xba4830; // g_TradeRecordCounts [empire]
constexpr uint32_t kRecords = 0xba4b38;      // g_TradeRecords: (i + empire * 50) * 0x98
inline uint32_t slot_rec(int s) { return kSlots + static_cast<uint32_t>(s) * 0x84; }

// the screen's state
constexpr uint32_t kSelectedRow = 0x719cd8, kDestPlanet = 0x719cdc, kHoverPlanet = 0x719ce0;
constexpr uint32_t kShipCount = 0x719cd0, kTankCount = 0x719cd4, kOrdersX = 0x719ce4;
constexpr uint32_t kBuyX = 0x719cbc, kBuyY = 0x719cc0, kDestX = 0x719cc4;
constexpr uint32_t kPlanetListX = 0x719cb0, kPlanetListY = 0x719cb4, kPlanetListW = 0x719cb8;
constexpr uint32_t kNoOrdersShiftMax = 0x719a08, kTickerFont = 0x719dac, kSpriteTable = 0x719c40;
constexpr uint32_t kGoods = 0x719ce8; // 8 (sub-object, part) pairs
constexpr uint32_t kShipScroll = 0xbc8008, kTankScroll = 0xbc800c, kSelectedSlot = 0xbc8010;
constexpr uint32_t kKindTab = 0xbc8014, kSelectedQuantity = 0xbc8018, kBuyQuantity = 0xbc801c; // g_TradeUI_ProcessingFlag
constexpr uint32_t kTotal = 0xbc8020, kUnitPrice = 0xbc8024;
constexpr uint32_t kClosing = 0xbc8028, kOpened = 0xbc8029, kPlayOpening = 0xbc802a, kSceneDrawn = 0xbc802b;
constexpr uint32_t kCameFromView = 0xbc7ffc, kCloseToView = 0xba48bc;
constexpr uint32_t kChild0X = 0xbc8030, kChild0Y = 0xbc8034, kChild0Z = 0xbc8038; // never set
constexpr uint32_t kRowFade = 0xbc7ff8, kRowFadeTarget = 0xbc7fe0, kRowShown = 0xba4b34;
constexpr uint32_t kTickerScroll = 0xbc8040, kTickerQueue = 0xba49a4, kTickerQueueCount = 0xba48b0;
constexpr uint32_t kTickerTexts = 0xba4468, kTickerTextWidth = 0xba48d0; // texts: 0x54 bytes each
constexpr uint32_t kTickerQueueEnd = 0xba4b30; // the queue ends at g_TradeUI_SelectedMarketSlot
constexpr uint32_t kOpenFrame = 0xba499c, kIdleAnim = 0xba4974, kLightClock = 0xba48a8;
constexpr uint32_t kNoOrdersShift = 0xba48d4, kNoOrdersShiftTarget = 0xba4994;
constexpr uint32_t kPreviewShown = 0xba47e8, kPreviewNew = 0xba47e9, kRecordEmpty = 0xba47ea;
constexpr uint32_t kRefreshFlag = 0xba47eb, kPreviewSlide = 0xba47ec, kSlideTarget = 0xba47f0;
constexpr uint32_t kExtraPreview = 0xba47f4, kPreviewAlpha = 0xba48e0;
constexpr uint32_t kSelectedMarketSlot = 0xba4b30, kShownRow = 0xba48a0, kShownKindTab = 0xba48ac;
constexpr uint32_t kPodListOpen = 0xba48b4, kPodListX = 0xba48d8, kPodListY = 0xba48dc;
constexpr uint32_t kPlanetListOpen = 0xba48e8, kPlanetListHoverRow = 0xba487c;
constexpr uint32_t kOrderDeliveryDays = 0xba4460;
constexpr uint32_t kVar48a4 = 0xba48a4, kVar48b8 = 0xba48b8, kFlag4880 = 0xba4880; // unused
// the buy command (g_TradeMessageData_Buffer, 0x98 bytes)
constexpr uint32_t kDeliveryDays = 0xbc8004, kCheatTradeAll = 0xbc8000, kCheatMode = 0x99c68c;
constexpr uint32_t kBuyBuffer = 0xbc7f48;
// the game's
constexpr uint32_t kPlayer = 0x6d2c68, kViewMode = 0x99c008, kInitDone = 0x9903b4, kSetUpViewMode = 0x96e328;
constexpr uint32_t kOpeningOption = 0x6d2c64; // g_Option_KellKinyitasDefault
constexpr uint32_t kMouseX = 0xa03b7c, kMouseY = 0xa03b78;
constexpr uint32_t kPressed = 0xa03b3b, kReleased = 0xa03b50, kLeftDown = 0xa03b6a, kRightDown = 0xa03b5d;
constexpr uint32_t kHover = 0x990394, kHoverID = 0x993e68, kHoverLocked = 0xa03b6c;
constexpr uint32_t kMult = 0x6ca1f0, kLayer = 0x6d1718;
constexpr uint32_t kMaxPlanets = 0x6d2cf4;
constexpr uint32_t kItems = 0x982d38; // g_Item_Name: 0x114 an item; +0x24 MaxPerSlot
inline uint32_t planet_rec(int p) { return 0x96f520 + static_cast<uint32_t>(p) * 0x188; } // the name; +0x20 owner
// the viewport (g_Viewport_*)
constexpr uint32_t kVpLeft = 0x993a30, kVpRight = 0x993a2c, kVpTop = 0x993a60, kVpBottom = 0x993a5c;
constexpr uint32_t kVpWidth = 0x993f2c, kVpHeight = 0x993f10;
constexpr uint32_t kScreenW = 0x830794, kScreenH = 0x830790;

} // namespace ig2::ui::trade
