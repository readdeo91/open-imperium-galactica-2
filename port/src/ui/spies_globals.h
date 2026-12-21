// The spies screen's globals in the game's memory image (misc.c's names), shared by
// spies.cpp and spies_draw.cpp.
#pragma once

#include <cstdint>

namespace ig2::ui::spies {

inline int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

// the game
constexpr uint32_t kPlayer = 0x6d2c68, kViewMode = 0x99c008, kSetUpViewMode = 0x96e328;
constexpr uint32_t kOpeningOption = 0x6d2c64; // g_Option_KellKinyitasDefault
constexpr uint32_t kInitComplete = 0x9903b4;  // g_Game_InitializationComplete
constexpr uint32_t kCheatMode = 0x99c68c, kNetwork = 0x99c582, kLanguage = 0x6d2c60, kSlope = 0x99c578;
constexpr uint32_t kMouseX = 0xa03b7c, kMouseY = 0xa03b78; // g_LastMouseX / Y
constexpr uint32_t kPressed = 0xa03b3b, kReleased = 0xa03b50, kLeftDown = 0xa03b6a;
constexpr uint32_t kHover = 0x990394, kHoverLocked = 0xa03b6c, kInUpdateLoop = 0xa03b74;
constexpr uint32_t kTutorialWait = 0xbc8198, kOnlySpyMission = 0x71a3dc; // g_TutorialWaitClickFlag, g_Tutorial_OnlySpyMission
constexpr uint32_t kElementCount = 0xa03b84, kMaskResource = 0xa03b70;
constexpr uint32_t kScreenW = 0x830794, kScreenH = 0x830790, kLayer = 0x6d1718, kIntensity = 0x6ca1f0;
constexpr uint32_t kVpLeft = 0x993a30, kVpRight = 0x993a2c, kVpTop = 0x993a60, kVpBottom = 0x993a5c;
constexpr uint32_t kVpWidth = 0x993f2c, kVpHeight = 0x993f10;
constexpr uint32_t kForcedSpyResult = 0x9a3028; // g_Debug_ForcedSpyResult

// the empires, planets and items
constexpr uint32_t kActive = 0x99c620, kDiscovery = 0x96e78c, kRace = 0x96e438;
constexpr uint32_t kSpiesHired = 0x96f4f4, kSpyLimit = 0x9965e4, kSlotCount = 0x99036c; // int [empire]
constexpr uint32_t kMaxPlanets = 0x6d2cf4;
inline uint32_t planet_rec(int p) { return 0x96f520 + static_cast<uint32_t>(p) * 0x188; } // name +0, owner +0x20
constexpr uint32_t kPlanetOwner = 0x20, kPlanetPopulation = 0x28, kPlanetMorale = 0x30, kPlanetTanks = 0x58;
inline uint32_t planet_knowledge(int p, int e) { return 0x96f5f8 + static_cast<uint32_t>(p * 0xc4 + e) * 2; } // short
inline uint32_t item_name(int i) { return 0x982d38 + static_cast<uint32_t>(i) * 0x114; }
inline uint32_t research_knowledge(int i, int e, int target) // g_Empire_ResearchKnowledge_Array
{
    return 0x982df8 + static_cast<uint32_t>(i * 0x114 + e * 9 + target);
}
inline uint32_t item_status(int i, int e) { return 0x982d7d + static_cast<uint32_t>(i * 0x114 + e); }
inline uint32_t building_item(int b) { return 0x6a2288 + static_cast<uint32_t>(b) * 0x24; } // g_BuildingTypeData (byte)
inline uint32_t chassis_kind(int c) { return 0x6d3e70 + static_cast<uint32_t>(c) * 0x24; } // short
inline uint32_t chassis_small(int c) { return 0x6d3e74 + static_cast<uint32_t>(c) * 0x24; } // byte
inline uint32_t chassis_hull(int c) { return 0x6d3e7c + static_cast<uint32_t>(c) * 0x24; } // int

// the spies (g_Spy_Records: 0x4c bytes, [slot + empire * 13])
inline uint32_t spy_rec(int slot, int e) { return 0x993f30 + static_cast<uint32_t>(slot + e * 13) * 0x4c; }
constexpr uint32_t kSpyState = 0x10, kSpyRace = 0x12, kSpyDoubleAgent = 0x18, kSpyMission = 0x1a, kSpyTarget = 0x1c;
constexpr uint32_t kSpyParam1 = 0x1e, kSpyParam2 = 0x20, kSpyTimeLeft = 0x28, kSpyInfiltrate = 0x31;
constexpr uint32_t kSpyCounterInt = 0x32, kSpyCombat = 0x33, kSpyLoyalty = 0x34, kSpySkillPoints = 0x38;
constexpr uint32_t kSpyExperience = 0x3c, kSpyRank = 0x40;

// the missions (0x20 bytes, 1..0x1a)
inline uint32_t mission(int m) { return static_cast<uint32_t>(m) * 0x20; }
constexpr uint32_t kMOffered = 0x6d3180, kMTargetKind = 0x6d3184, kMTargetKind2 = 0x6d3188, kMDays = 0x6d3190;
constexpr uint32_t kMCost = 0x6d3194, kMMinRank = 0x6d3198, kMHasEnemy = 0x6d319c, kMIsStory = 0x6d319d;
constexpr uint32_t kMNoCountdown = 0x6d319e;
constexpr uint32_t kCostMult = 0x6d39fc, kHireFactor = 0x6d3a38; // float [race]
constexpr uint32_t kTrainingCost = 0x70a178, kTrainingLevelCost = 0x70a17c, kTrainingDays = 0x70a1a8; // int [level]

// the reports (0x30 bytes each)
constexpr uint32_t kReportCount = 0x992cc4, kReport1 = 0x96e928, kReport2 = 0x96e958;
constexpr uint32_t kRType = 0x96e928, kRSpy = 0x96e92c, kRCode = 0x96e930, kRSuccess = 0x96e931;
constexpr uint32_t kRMission = 0x96e934, kRTargetEmpire = 0x96e938, kRTarget = 0x96e93c, kRTarget2 = 0x96e940;
constexpr uint32_t kRParam1 = 0x96e944, kRParam2 = 0x96e948, kRParam3 = 0x96e94c, kRParam4 = 0x96e950;
constexpr uint32_t kRParam5 = 0x96e954;

// the screen's state
constexpr uint32_t kSelected = 0x99bf98, kIsActive = 0xad2630, kShownReport = 0xad2620, kShownSpy = 0xad29f8;
constexpr uint32_t kSavedSlot = 0xad25f4, kOrderChanged = 0xad25cc, kMissionListOpen = 0xad27c8;
constexpr uint32_t kEmpireListOpen = 0xad2980, kTargetListKind = 0xad2624, kFireConfirmOpen = 0xad25a0;
constexpr uint32_t kOpened = 0xad2b41, kClosing = 0xad2b40, kPlayOpening = 0xad2b42, kSceneDrawn = 0xad2b43;
constexpr uint32_t kOpenFrame = 0xad29f4, kPanelSlide = 0xad2a24, kLightTime = 0xad25f0; // floats
constexpr uint32_t kLoopFrame = 0xad2760, kSpin = 0xad25e4, kNamePulse = 0xad2784, kNamePulseRising = 0x70a1c0;
constexpr uint32_t kFaceFlip = 0xad29f0, kFaceFlipBase = 0xad2758; // floats
constexpr uint32_t kAngle = 0xad2778, kSpeed = 0xad25f8; // double, float
constexpr uint32_t kCarouselIndex = 0xad2a20, kCentred = 0xad25e0, kLastSpy = 0x70a304;
constexpr uint32_t kDragTurn = 0xad25fc, kInSceneUpdate = 0xad2610;
constexpr uint32_t kOpenOffsetX = 0xad2b50, kOpenOffsetY = 0xad2b54, kOpenOffsetZ = 0xad2b58; // never set
constexpr uint32_t kPlaceScreenX = 0xad2740, kPlaceScreenY = 0xad2744;
constexpr uint32_t kPlacePosX = 0xad25d0, kPlacePosY = 0xad25d4, kPlacePosZ = 0xad25d8;
constexpr uint32_t kMousePressedNeverRead = 0xad275c, kSpriteTable = 0xad2ad0;
// the order being given
constexpr uint32_t kOMission = 0xad2754, kOTarget = 0xad26f8, kOParam1 = 0xad2770, kOParam2 = 0xad2780;
constexpr uint32_t kODays = 0xad2750, kOCost = 0xad29e8, kOEvade = 0xad261c, kOSuccess = 0xad2618, kOSent = 0xad275d;
// the pop-up lists
constexpr uint32_t kMenuX = 0x709df0, kMenuY = 0x709df4, kMenuColumns = 0x709df8, kMenuRows = 0x709dfc;
constexpr uint32_t kWidthChars = 0x709e00, kFireLastRow = 0x709e04, kSelectedAction = 0xad25c8;
// the carousel's 12 places (0x24 bytes each)
inline uint32_t place(int k) { return static_cast<uint32_t>(k) * 0x24; }
constexpr uint32_t kPlaceLightOn = 0xad27dc, kPlaceAtFront = 0xad27dd, kPlaceSpy = 0xad27ec, kPlaceFade = 0xad27f0;
constexpr int kPlaces = 12;

} // namespace ig2::ui::spies
