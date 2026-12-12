// The original's globals, by address (see core/memory.h). Names follow ig2source
// names/names.csv; each is declared where a ported function first needs it.
#pragma once

#include "core/memory.h"

namespace ig2::g {

// ---- random numbers (core/random.h) ----
inline constexpr Arr<uint32_t> RandomTable{0x993eac};     // u32[21]
inline constexpr Var<uint32_t> CRT_holdrand{0x71c160};     // the C runtime's rand() state
inline constexpr Var<int32_t> WeightedPick_Count{0x993280}; // was g_PseudoRandom_State1
inline constexpr Var<int32_t> WeightedPick_TotalWeight{0x98fd54}; // was g_PseudoRandom_State2

// ---- game size ----
inline constexpr Var<int32_t> ScenarioNumPlanets{0x993f04}; // planets on the map
inline constexpr Var<int32_t> MaxPlanets_Global{0x6d2cf4};
inline constexpr Var<int32_t> MajorEmpireCount{0x6d2cf8};   // 8 by default
inline constexpr Var<int32_t> EmpireCount{0x6d2cfc};        // 18 normally

// ---- empires (index = empire) ----
inline constexpr Arr<uint8_t> EmpireActiveFlags{0x99c620};
inline constexpr Arr<uint8_t> Empire_Race{0x96e438};
inline constexpr Arr<int32_t> Empire_StartPlanet{0xb769ec}; // [1] = g_Empire_StartPlanet_E1 (0xb769f0)

// ---- ground war: one object list per planet, 0x8ec bytes apart (index = planet - 1) ----
inline constexpr Arr<uint8_t, 0x8ec> GameObject_IsActiveFlag{0x789258};
inline constexpr Arr<int32_t, 0x8ec> GrBattle_GroupCount{0x7893c0}; // was g_GameObject_SubElementCount

// ---- game settings ----
inline constexpr Var<int32_t> Difficulty{0x712668};          // 1..4
inline constexpr Var<uint8_t> IsNetworkGame{0x99c582};
inline constexpr Arr<uint8_t> EmpireControllerType{0x992d34}; // [empire]: 1 = human
inline constexpr Var<int32_t> NumAIPlayers{0xb834d8};
inline constexpr Var<int32_t> StartingMoney{0x98ffc8};
inline constexpr Var<int32_t> ScenarioInitialNumPlanets{0x999f68};

// ---- player and screens ----
inline constexpr Var<int32_t> Player_EmpireID{0x6d2c68};
inline constexpr Var<int32_t> CurrentViewMode{0x99c008}; // 3 = colony view
inline constexpr Var<int32_t> CurrentPlanetID{0x982960};
inline constexpr Var<int32_t> Tutorial_WaitEvent{0xbca2b8};
inline constexpr Var<uint8_t> TutorialWaitClickFlag{0xbc8198};
inline constexpr Var<uint8_t> TutorialEventActive{0xbc806c};
inline constexpr Var<uint8_t> Key_ShiftDown{0x98fff4};

// ---- buildings (index = building type) ----
inline constexpr Arr<int32_t, 0x24> BuildingType_BuildTime{0x6a228c};
inline constexpr Arr<int32_t, 0x24> BuildingType_HitPoints{0x6a2290};
inline constexpr Arr<int16_t, 0x24> BuildingType_EnergyUse{0x6a2294};
inline constexpr Arr<int16_t, 0x24> BuildingType_Workers{0x6a2298};
inline constexpr Arr<int32_t, 0x6c> BuildingModel_CellsX{0x6ad124}; // footprint in grid cells
inline constexpr Arr<int32_t, 0x6c> BuildingModel_CellsY{0x6ad128};
// per planet (index = planet)
inline constexpr Arr<int32_t> Planet_BuildingCount{0x99dfac};
inline constexpr Arr<int32_t> Planet_BuildingSlotsUsed{0x99e2d0};
inline constexpr Arr<int32_t> Planet_BuildingSlotsAlloc{0x99e5f4};
inline constexpr uint32_t kPlanet_Buildings = 0x99e918; // pointers in the original; Game::buildings here

// ---- tables ----
inline constexpr Arr<int32_t> RacePlanetTypeGrowthRate{0x6d3c50}; // [race * 9 + surface 1..8]
inline constexpr Arr<int32_t> Planet_BaseProductionChoices{0x6d3b60}; // [1..5]: 50 75 100 150 200
inline constexpr uint32_t InitialPlanetConstructionData = 0x6d3b20; // 0x40 bytes: a new planet's production lines

// ---- planets: records of 0x188 bytes from 0x96f520 (index = planet) ----
inline constexpr uint32_t kPlanetRecords = 0x96f520;
inline constexpr uint32_t kPlanetRecordSize = 0x188;
template <class T> struct PlanetField {
    uint32_t offset;
    T& operator()(Memory& m, int planet) const
    {
        return m.at<T>(kPlanetRecords + static_cast<uint32_t>(planet) * kPlanetRecordSize + offset);
    }
    const T& operator()(const Memory& m, int planet) const
    {
        return m.at<T>(kPlanetRecords + static_cast<uint32_t>(planet) * kPlanetRecordSize + offset);
    }
    uint32_t addr(int planet) const { return kPlanetRecords + static_cast<uint32_t>(planet) * kPlanetRecordSize + offset; }
};
inline constexpr PlanetField<char> Planet_Name{0x00};       // char[0x18]
inline constexpr PlanetField<float> Planet_X{0x18};
inline constexpr PlanetField<float> Planet_Y{0x1c};
inline constexpr PlanetField<uint8_t> Planet_Owner{0x20};
inline constexpr PlanetField<uint8_t> Planet_Race{0x21};
inline constexpr PlanetField<uint8_t> Planet_SurfaceType{0x22};
inline constexpr PlanetField<uint8_t> Planet_ColonyMapID{0x23};
inline constexpr PlanetField<int32_t> Planet_BaseProductionPercent{0x24};
inline constexpr PlanetField<int32_t> Planet_Population{0x28};
inline constexpr PlanetField<int32_t> Planet_PopulationChange{0x2c};
inline constexpr PlanetField<int32_t> Planet_Morale{0x30};
inline constexpr PlanetField<uint8_t> Planet_TaxLevel{0x34};
inline constexpr PlanetField<int32_t> Planet_PopPointsAccrued{0x38};
inline constexpr PlanetField<int32_t> Planet_PopPointsLastMonth{0x3c};
inline constexpr PlanetField<int32_t> Planet_TaxAccrued{0x40};
inline constexpr PlanetField<int32_t> Planet_TaxLastMonth{0x44};
inline constexpr PlanetField<uint8_t> Planet_MilitaryStatus{0x54};
inline constexpr PlanetField<uint8_t> Planet_DefenseLevel{0x55};
inline constexpr PlanetField<int32_t> Planet_TankCount{0x58};
inline constexpr PlanetField<int32_t> Planet_TankStrength{0x5c};
inline constexpr PlanetField<uint8_t> Planet_GroundWarOn{0x64};
inline constexpr PlanetField<int32_t> Planet_AutoBuildWait{0x68};
inline constexpr PlanetField<uint8_t> Planet_AutoBuildMode{0x6c};
inline constexpr PlanetField<uint8_t> Planet_Priority{0x6d};
inline constexpr PlanetField<int32_t> Planet_ShipProductionCapacity{0x70};
inline constexpr PlanetField<int32_t> Planet_TankProductionCapacity{0x74};
inline constexpr uint32_t kPlanet_ProductionQueue = 0x78; // 0x40 bytes to +0xb7
inline constexpr PlanetField<int16_t> Planet_VirusTime{0xb8};
inline constexpr PlanetField<uint8_t> Planet_BlinkCount{0xba};
inline constexpr PlanetField<uint8_t> Planet_StoryRadarAlert{0xbb};
inline constexpr PlanetField<uint8_t> Planet_StoryFriendly{0xbc};
inline constexpr PlanetField<int32_t> Planet_ResetToMinus1_NeverRead{0xc0};
inline constexpr uint32_t kPlanet_SatelliteLevel = 0xc4; // byte per empire (was g_PlanetOwnerEmpireVisibility_Array)
inline constexpr uint32_t kPlanet_Knowledge = 0xd8;      // int16 per empire (g_Empire_PlanetKnowledge_Map)
inline constexpr PlanetField<int32_t> Planet_OrbitCount{0x114};
inline constexpr uint32_t kPlanet_InfoTags = 0x168;      // int16[6], slots 1..5
inline constexpr PlanetField<uint8_t> Planet_RevoltLock{0x186};
inline constexpr PlanetField<uint8_t> Planet_OwnerLock{0x187};

inline int16_t& Planet_Knowledge(Memory& m, int planet, int empire)
{
    return m.at<int16_t>(kPlanetRecords + static_cast<uint32_t>(planet) * kPlanetRecordSize + kPlanet_Knowledge +
                         static_cast<uint32_t>(empire) * 2);
}

// ---- home planets of a new game ----
inline constexpr Var<uint8_t> NewGame_GalaxyBuilt{0x99ca7c};
inline constexpr Arr<int32_t> Planet_HomeSlot{0xad5890}; // [planet]: empire whose start it is, 0 none

// ---- story ----
inline constexpr uint32_t kStory_PlanetIDMap = 0xb84fb8; // 1-based 8-byte entries: id (i32), planet (byte at +4)
inline constexpr Var<int32_t> Story_PlanetIDMapCount{0xba27e8};
inline constexpr uint32_t kStoryVar = 0xba14d0; // 1-based 8-byte entries: id, value
inline constexpr Var<int32_t> StoryVar_Count{0xba249c};
inline constexpr Var<uint32_t> Story_LookupFailed{0xba24c0};

// ---- colony surfaces ----
inline constexpr Arr<uint8_t> ColonySurface_TypeCursor{0x77975c}; // byte per surface type 0..8
inline constexpr Var<int32_t> NumColonySurfaces{0x8304b0};
inline constexpr Var<int32_t> NumColonyBackgrounds{0x8304ac};

} // namespace ig2::g
