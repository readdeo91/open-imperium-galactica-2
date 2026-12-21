// The diplomacy screen's globals in the game's memory image (misc.c's names), shared by
// the diplomacy_*.cpp files.
#pragma once

#include <cstdint>

namespace ig2::ui::diplomacy {

inline int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

// the game
constexpr uint32_t kPlayer = 0x6d2c68, kViewMode = 0x99c008, kSetUpViewMode = 0x96e328;
constexpr uint32_t kOpeningOption = 0x6d2c64; // g_Option_KellKinyitasDefault
constexpr uint32_t kInitComplete = 0x9903b4;  // g_Game_InitializationComplete
constexpr uint32_t kMouseX = 0xa03b7c, kMouseY = 0xa03b78; // g_LastMouseX / Y
constexpr uint32_t kPressed = 0xa03b3b, kReleased = 0xa03b50, kLeftDown = 0xa03b6a;
constexpr uint32_t kHover = 0x990394, kHoverLocked = 0xa03b6c; // g_UI_HoverLocked
constexpr uint32_t kElementCount = 0xa03b84, kMaskResource = 0xa03b70;
constexpr uint32_t kScreenW = 0x830794, kScreenH = 0x830790, kLayer = 0x6d1718, kIntensity = 0x6ca1f0;
constexpr uint32_t kClock = 0x993a14, kMonth = 0x993284, kNetwork = 0x99c582, kTutorialWait = 0xbc8198;
constexpr uint32_t kFontW = 0x6d2c7c, kFontH = 0x6d2c90; // g_Font_CharWidth / Height [font]
constexpr uint32_t kActive = 0x99c620, kDiscovery = 0x96e78c, kRace = 0x96e438; // [e], [a * 19 + b], [e]
constexpr uint32_t kMoney = 0x99c010; // double [e]
constexpr uint32_t kHostageKind = 0x9965c0, kHostageHolder = 0x9961f8; // int [e]
constexpr uint32_t kMaxPlanets = 0x6d2cf4;
constexpr uint32_t kVpLeft = 0x993a30, kVpRight = 0x993a2c, kVpTop = 0x993a60, kVpBottom = 0x993a5c;
constexpr uint32_t kVpWidth = 0x993f2c, kVpHeight = 0x993f10;
inline uint32_t planet_rec(int p) { return 0x96f520 + static_cast<uint32_t>(p) * 0x188; } // name +0, owner +0x20
// g_Empire_PlanetKnowledge_Map: a short per planet and empire
inline uint32_t planet_known(int p, int e) { return 0x96f5f8 + static_cast<uint32_t>(p * 0xc4 + e) * 2; }
constexpr uint32_t kItems = 0x982d38; // g_Item_Name: 0x114 an item
inline uint32_t item_status(int item, int e) { return 0x982d7d + static_cast<uint32_t>(item * 0x114 + e); } // 5: known
// g_Empire_ResearchKnowledge_Array [b + item * 0x114 + a * 9]
inline uint32_t research_knowledge(int item, int a, int b)
{
    return 0x982df8 + static_cast<uint32_t>(b + item * 0x114 + a * 9);
}
// the diplomacy matrix (0x26 bytes a pair a, b)
inline uint32_t pair(int a, int b) { return static_cast<uint32_t>((a * 0x13 + b) * 0x26); }
inline uint32_t relation(int a, int b) { return 0x9fc175 + pair(a, b); }       // g_DiplomacyMatrix_RelationType
inline uint32_t trade_agreement(int a, int b) { return 0x9fc174 + pair(a, b); } // g_DiplomacyMatrix_TradeAgreement

// the diplomatic events (g_DiplomaticEvents_ID_Array, 0xc4 bytes each)
constexpr uint32_t kEvents = 0x8aa638, kNumEvents = 0x834504, kCurrentEvent = 0x6c81c8;
inline uint32_t event_rec(int k) { return static_cast<uint32_t>(static_cast<int64_t>(kEvents) + k * 0xc4); }
constexpr uint32_t kEvSent = 0x0c, kEvLastSent = 0x10, kEvStore = 0x14, kEvCallsBlocked = 0x15;
constexpr uint32_t kEvAwaiting = 0x16, kEvFlag = 0x17, kEvReplyArrived = 0x18, kEvRestoreMenus = 0x19;
constexpr uint32_t kEvSavedMenu21Item = 0x1c, kEvSavedActiveSub = 0x20, kEvVariant = 0x28, kEvCounterArrived = 0x2c;
// the message kept (the 13 dwords of g_Diplomacy_LastMessage from +0x30)
constexpr uint32_t kEvMsgFrom = 0x38, kEvMsgTo = 0x3c, kEvMsgCategory = 0x40, kEvMsgKind1 = 0x44, kEvMsgValue1 = 0x48;
constexpr uint32_t kEvMsgKind2 = 0x4c, kEvMsgValue2 = 0x50, kEvMsgParam5 = 0x54, kEvMsgVariant = 0x5c, kEvMsgLast = 0x60;
// the answer kept (the 12 dwords of g_Diplomacy_LastReply from +0x64)
constexpr uint32_t kEvRCategory = 0x6c, kEvRAccepted = 0x76, kEvRKind1 = 0x78, kEvRValue1 = 0x7c;
constexpr uint32_t kEvRKind2 = 0x80, kEvRValue2 = 0x84, kEvRRand = 0x8c, kEvRVariant = 0x90;
// the counter-offer kept (12 dwords from +0x94)
constexpr uint32_t kEvCCategory = 0x9c, kEvCKind1 = 0xa8, kEvCValue1 = 0xac, kEvCKind2 = 0xb0, kEvCValue2 = 0xb4;
constexpr uint32_t kEvCParam5 = 0xb8;

// the menus (g_DiploMenu_*, 66 of 0x1ba8 bytes from 0x834938; items of 0x40 bytes)
constexpr int kMenus = 66;
constexpr uint32_t kMenuBase = 0x834938, kMenuSize = 0x1ba8;
inline uint32_t menu(int n) { return static_cast<uint32_t>(static_cast<int64_t>(kMenuBase) + static_cast<int64_t>(n) * kMenuSize); }
inline uint32_t item(int n, int k) { return static_cast<uint32_t>(static_cast<int64_t>(menu(n)) + static_cast<int64_t>(k) * 0x40); }
constexpr uint32_t kItText = 0, kItValue = 0x34, kItSub = 0x38, kItDisabled = 0x3c;
constexpr uint32_t kMCount = 0x1b80, kMHoverColour = 0x1b84, kMColour = 0x1b88, kMFont = 0x1b8c, kMX = 0x1b90;
constexpr uint32_t kMY = 0x1b94, kMHover = 0x1b98, kMSelected = 0x1b9c, kMGap = 0x1ba0, kMOpen = 0x1ba4;
constexpr uint32_t kMaxRows = 0x6c81d0, kColumnGap = 0x6c81d4, kActiveSub = 0x6c81d8, kSavedActiveSub = 0x6c81dc;
constexpr uint32_t kDefaultX = 0x6c81f8, kDefaultY = 0x6c81fc, kNextSub = 0x834514;
constexpr uint32_t kDrawPass = 0x834640, kDrawQueue = 0x8aa5a4, kDrawQueueCount = 0x8a76fc;
constexpr uint32_t kRowFade = 0x8348f0, kRowFadeEnd = 0x834918; // int [10]
constexpr uint32_t kLineText = 0x8a7344, kStaticGuard = 0x8a7770, kColumnsNeverRead = 0x8aa630;

// the texts (LoadTextStrings)
constexpr uint32_t kHostageFormats = 0x834588, kHostageLifeTexts = 0x834840; // 5 x 0x23 each
constexpr uint32_t kDealWords = 0x8a73a8;     // 13 x 0x41
constexpr uint32_t kStatusNames = 0x83446c;   // 6 x 0x19
constexpr uint32_t kActionNames = 0x8a9c98;   // 6 x 0x14
inline uint32_t deal_word(int n) { return kDealWords + static_cast<uint32_t>(n - 1) * 0x41; } // g_Diplo_DealWord<n>
constexpr uint32_t kHostageName = 0x8aa5cc;
constexpr uint32_t kItemText1 = 0x8a7850, kItemText2 = 0x8a77ec; // g_Diplo_EventItemText1 / 2 (100 bytes)
// the text files (g_DiplomacyTextBuffers 0x834520: 3 heap pointers; the sizes 0x8a778c)
constexpr uint32_t kTextSizes = 0x8a778c, kTextLookupFlag = 0x8a76f5;
// the special negotiations (0x48 bytes from g_DiploSpecial_Id 0x8a78c0: the title at +4)
constexpr uint32_t kSpecials = 0x8a78c0, kSpecialActiveCount = 0x8a7700, kSpecialActive = 0x833ad8; // 0xc a record
constexpr uint32_t kBirthdayMonth = 0x8a9710, kEmperorAge = 0x8a9d10, kBirthdaySent = 0x8a9d60;

// the conversation
constexpr uint32_t kActionSubmenu = 0x833ad4, kAction = 0x8a94e0, kExchangeStage = 0x8ab594;
constexpr uint32_t kExchangeDone = 0x8ab598, kProposalReady = 0x8ab599, kSkipClick = 0x8ab59a, kBusy = 0x8ab59b;
constexpr uint32_t kOfferMoney = 0x834584, kOfferText = 0x8a7708, kOfferKind = 0x8a9774, kOfferValue = 0x8a9778;
constexpr uint32_t kTmpKind = 0x8a976c, kTmpValue = 0x8a9770, kTmp834468 = 0x834468; // CircleLight + 0xc / + 0x10
constexpr uint32_t kOtherStrengthMenu = 0x8ab58c; // g_Diplomacy_OtherStrengthLevel + 4: the answer menu
constexpr uint32_t kVariant = 0x834638, kVariantMirror = 0x834930;
constexpr uint32_t kOverride1 = 0x6c8120, kOverride2 = 0x6c8124; // g_Debug_RelationOverride1 / 2
// the composed texts: 5 lines of 100 bytes, the line count at +500
constexpr uint32_t kOfferText1 = 0x834648, kOfferText2 = 0x8a6cd0, kCounterText = 0x8a6a98;
constexpr uint32_t kAnswerText = 0x8a9d78, kBottomText2 = 0x8a9518;
constexpr uint32_t kBuf8a9794 = 0x8a9794, kBuf8a9994 = 0x8a9994, kBuf8a9a98 = 0x8a9a98, kBuf8a9f70 = 0x8a9f70;
constexpr uint32_t kRaceBuf = 0x8a72e0; // g_DiplomacyUI_CircleObj + 8
constexpr uint32_t kTextLineCount = 0x8a9a94;
constexpr uint32_t kOfferTextShown = 0x834465, kCounterTextShown = 0x834466, kOfferText2Shown = 0x834518;
constexpr uint32_t kBottomText2Shown = 0x834519, kAnswerTextShown = 0x83451a, kTextPanelShown = 0x8348ef;
constexpr uint32_t kWidePanelShown = 0x834580;
constexpr uint32_t kTextPanelFade = 0x8a76f8, kWidePanelFade = 0x83491c, kInfoPanelFade = 0x8a7788;

// the scene
constexpr uint32_t kClosing = 0x8ab59f, kOpened = 0x8ab5a0, kPlayOpening = 0x8ab5a1, kSceneDrawn = 0x8ab5a2;
constexpr uint32_t kProgress = 0x8a78b8, kTubeFrame = 0x8a78bc, kEventFade = 0x8a78b4;
constexpr uint32_t kTubeSpin = 0x8a6a88, kTubeAngle = 0x8a6a8c, kBackgroundY = 0x8a6c90, kIdleAnim = 0x83463c;
constexpr uint32_t kLightClock = 0x8ab590, kShown = 0x834918;
constexpr uint32_t kEventPosX = 0x6c8258, kEventPosY = 0x6c825c, kEventPosZ = 0x6c8260;
constexpr uint32_t kInfoX = 0x6c8200, kInfoY = 0x6c8204, kInfoTitleFont = 0x6c8208;
constexpr uint32_t kInfoValueColour = 0x6c820c, kInfoLabelColour = 0x6c8210, kBottomTextY = 0x8a77e4;
constexpr uint32_t kEventNameX = 0x6c8128, kEventNameFont = 0x6c81e8; // int [6]; font, +4, +8 colour
constexpr uint32_t kSpriteTable = 0x6c8190, kEntryValues = 0x6c82b8, kSaved6c81cc = 0x6c81cc;
constexpr uint32_t kBallTransparency = 0x8a6f08; // float, + i * 0x6c (g_DiplomacyUI_EventBallTransparency: +0x40 of the event's objects)


// added for the screen's code
constexpr uint32_t kAgeBuf = 0x8a7270;            // RaceTextures + 0x40: the "%d." of the age
constexpr uint32_t kSpecialTitle = 0x8a78c4;      // + k * 0x48: char* (title); +0x34 text38, +0x38 text3c
constexpr uint32_t kSpecialLines1 = 0x8a7900, kSpecialLines2 = 0x8a7904; // + k * 0x48: char** [v2]
constexpr uint32_t kInventionGroupNames = 0xa11d76; // 12 x 0x1e
inline uint32_t relative_strength(int a, int b) { return 0x9fc16c + pair(a, b); } // a short
constexpr uint32_t kBlink = 0x99c55d, kCheatMode = 0x99c68c, kEffects = 0x6ca1f8;
constexpr uint32_t kSquarePanels = 0x8a9fd8, kGlow = 0x8aa0c8, kTime = 0x8aa4b0;
constexpr uint32_t kLastMessage = 0x8a6c98, kLastReply = 0x8a94e8;
constexpr uint32_t kCatNames = 0x6c8140, kParrotNames = 0x6c8168; // char* [9]
constexpr uint32_t kRadioText1 = 0x6c8ebc, kRadioText2 = 0x6c8f00, kRadioText3 = 0x6c8f48;
constexpr uint32_t kSabotageText1 = 0x6c8f90, kSabotageText2 = 0x6c8fd4, kSabotageText3 = 0x6c9014;
constexpr uint32_t kMoneyTexts2 = 0x6c906c, kMoneyTexts22 = 0x6c90a8; // "10.000 " ... (0xc a string? read in order)
constexpr uint32_t kOverrideText1 = 0x6c9124, kOverrideText2 = 0x6c9140, kTooHigh = 0x6c9114;
constexpr uint32_t kTransitionActive = 0x99c580, kDrawForced = 0x99c574;
constexpr uint32_t kSpriteTableCurrent = 0x99c694, kEnterValue = 0x96df68;
inline uint32_t text_count(uint32_t text) { return text + 500; } // a composed text's line count

} // namespace ig2::ui::diplomacy
