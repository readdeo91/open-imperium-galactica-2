"""storydec.py's table: how each of the original's helpers is called in the port."""
import struct


def install(CALLS, SIG, C, isc):
    def plain(fn, first='game'): return (fn, first)
    simple = dict(
        Story_JustStarted='story_just_started', Story_ResolvePlanet='story_resolve_planet', Story_ResolveFleet='story_resolve_fleet',
        Story_NewMessage='story_new_message', Story_StartTimer='story_start_timer', StoryTimer_Stop='story_timer_stop',
        Story_Start='story_start', Story_GetValue='story_get_value', Story_IsSpecialEvent='story_is_special_event',
        SetDiplomaticState='story_set_diplomatic_state', SuccessMissionObjective='story_fleet_leave',
        HighlightMissionObjective='story_highlight_objective', SetEventParameter='story_set_event_param',
        SetMissionObjectiveValue='story_add_ships', SetStoryEventValue='story_add_units', FailStoryEvent='story_delete_fleet',
        TriggerStoryEvent='story_release_fleet', SetEventStatus='story_pick_empire', Story_SetPlanetOwner='story_set_planet_owner',
        SetMissionState='story_fleet_to_planet', LinkStoryEvents='story_fleet_to_fleet', ActivateMission='story_fleet_go_to_planet',
        GetStoryEventStatus='story_fleet_idle', Story_FillPlanetFromFleetTxt='story_fill_planet_from_txt',
        Story_PlaceStartingBuildings='story_place_starting_buildings', Story_AddEndAction='story_add_end_action',
        FailMissionObjective='story_fail_objective', Story_FindDesignInFleets='story_find_design_in_fleets',
        Story_GetOrAddRaceDesign='story_get_or_add_race_design', Planet_HasInfoTag='planet_has_info_tag',
        StoryTimer_DaysLeft='story_timer_days_left', Story_PlayerFleetFirepower='story_player_firepower',
        Story_FleetArrivedAtPlanet='story_fleet_arrived_at_planet', Story_GroundBattleEnded_At='story_ground_battle_ended_at',
        Story_SpaceBattleStarted_StoryFleet='story_battle_started_with', Story_UnhidePlanet='story_unhide_planet',
        FindBuildingByType='story_find_building', GameInfo_Remove='game_info_remove', SetObjectDiscovered='story_remove_messages',
        CountAvailableMissions='count_available_missions', Research_SetStatus='research_set_status', GetStoryValue='story_take_story_units',
        CheckAndResetAutoFleetObjective='story_check_auto_fleet', Story_GiveRivalsFleets='story_give_rivals_fleets',
        FindNearestPlayerObject='story_near_player', Planet_AdjustMoralePenalty='planet_adjust_morale_penalty',
        Empire_PickRandomAtPeace='empire_pick_random_at_peace', Empire_PickRandomBelowPeace='empire_pick_random_below_peace',
        Story_FindNearestFleet='story_find_nearest_fleet', Trader_NextStoryId='trader_next_story_id',
        Research_PrerequisitesDone='research_prerequisites_done', StoryTriggerEarthquake='story_trigger_earthquake',
        Empire_NearestKnownPlanetDistance='fleet_distance_to_empire', Story_RevealNearestHiddenPlanet='story_reveal_nearest_hidden_planet',
        SetSpecialEmpireStatus='story_set_special_empire_status', Story_RemovePlanetID='story_remove_planet_id',
        Fleet_Delete='fleet_delete', Fleet_RemoveUnit='fleet_remove_unit', Fleet_AddOneUnit='fleet_add_one_unit',
        AddUnitToFleet='add_unit_to_fleet', RemoveBuildingFromPlanet='remove_building_from_planet', Tanks_Delete='tanks_delete',
        CleanupGameResources='cleanup_game_resources', CreateNewSpy='create_new_spy', Design_CopySlot='design_copy_slot',
        GetNearestObject='get_nearest_object', Planet_ChangeOwner='planet_change_owner', UnitDesign_AllocateSlot='unit_design_allocate_slot',
        Planet_RemoveInfoTag='planet_remove_info_tag', SendMissionSignal_Story='story_end_queue_push', Story_QueueMissionEnd='story_end_queue_push',
        Story_SetPlanetRadarAlert='story_set_planet_radar_alert', Espionage_AddLogMessage='espionage_add_log_message',
        GetEmpireMoney='get_empire_money', FindRandomActiveEmpire='find_random_active_empire', UpdateAllScripts='update_all_scripts',
        Story_SpaceBattleWon_StoryFleet='story_space_battle_won', Story_SpaceBattleLostBy='story_space_battle_lost',
        Story_GroundBattleStarted_At='story_ground_battle_started_at', Story_FleetArrivedAtFleet='story_fleet_arrived_at_fleet',
        Story_SpaceBattleStarted_Empire='story_battle_started_empire', EnableSpyMission='enable_spy_mission',
        RemoveSpyMission='remove_spy_mission', IsSpyMissionEnabled='is_spy_mission_enabled', SpyMission_FromStoryId='spy_mission_from_story_id',
        StartCounterEspionage='start_counter_espionage', Story_SpyChance='story_spy_chance', CalculateSpyChance='calculate_spy_chance',
        CountUnitsInFleets='story_pick_known_empire', ResetStoryValue='story_increment_var', Diplomacy_SetPeace='diplomacy_set_peace',
        Diplomacy_SetWar='diplomacy_set_war', Diplomacy_SetAlliance='diplomacy_set_alliance',
        Diplomacy_SetPlayerStateExceptKrahen='diplomacy_set_player_state_except_krahen', Market_SetStoryDiscount='market_set_story_discount',
        IncrementEmpireStatistic='increment_empire_statistic', DiscoverEmpire='discover_empire', AddFleetToSpaceWar='add_fleet_to_space_war',
        ResetEmpireStoryStates='reset_empire_story_states', FailEmpireMissions='fail_empire_missions', StoryScript_story_03='story_script_03',
        Story_RemovePlanet='story_remove_planet', Story_RevealPlanetNearPlayer='story_reveal_planet_near_player',
        Story_FindPlayerPlanetMostFortified='story_find_most_fortified_planet', Story_FindPlayerPlanetsNearestEmpire='story_find_player_planets_nearest_empire',
        Story_FindKrahenPlanetsNearestPlayer='story_find_krahen_planets_nearest_player', Story_FindTopProductionPlanets='story_find_top_production_planets',
        Story_FindNearestNonCampaignEmpire='story_find_nearest_non_campaign_empire',
        Story_FindNearestNonCampaignEmpireAtPeace='story_find_nearest_non_campaign_empire_at_peace',
        Story_FindNearestNonCampaignEmpireAtPeace_Thunk='story_find_nearest_non_campaign_empire_at_peace',
        Story_PickBrumiPlanets='story_pick_brumi_planets', Story_PickFreePlanetAtDistance='story_pick_free_planet_at_distance',
        Story_TagFleetsAtPlanet='story_tag_fleets_at_planet', Story_GatherFleetsInto='story_gather_fleets_into',
        Story_SetPlanetGrassMap63='story_set_planet_grass_map', Planet_ColonizeIfNotOwned='planet_colonize_if_not_owned',
        FindBuildingOnEmpirePlanets='find_building_on_empire_planets', Planet_DistanceInt='planet_distance_int',
        StoryTimer_IsRunning='story_timer_is_running', StoryVar_AtLeast='story_var_at_least', Wormhole_Create='wormhole_create',
        Starmap_SyncWormholeSprites='starmap_sync_wormhole_sprites', Story_SetPlanetFriendly='story_set_planet_friendly',
        OnEmpireMet='diplomacy_on_empire_met', Story_AddSpecialDiplomacy='story_add_special_diplomacy', AddMarketItem='add_market_item',
        ClearUnitScriptFlag='clear_unit_script_flag', Story_IsRunning='story_is_running', PlayClickSound='play_click_sound',
        Planet_GetOwnerLock='planet_get_owner_lock', StoryVar_Equals='story_var_equals')
    CALLS['CountUnitsOfTypeOnPlanet'] = lambda E, a: f'count_units_of_type_on_planet(game, {E.x(a[0])}, {E.x(a[1])}, {B(E, a[2])})'
    simple.update(Planet_InfectWithVirus='planet_infect_with_virus', Story_FindNearestEmpirePlanet='story_find_nearest_empire_planet',
        FindPositionForNewPlanet='story_find_position_for_new_planet', MarkPlanetAsExplored='story_remove_messages',
        Diplomacy_RemoveStoryOption='diplomacy_remove_special', Diplomacy_SetNonaggressionPact='diplomacy_set_nonaggression_pact')
    CALLS['Story_RemoveMessage'] = lambda E, a: f'story_remove_message(game, {E.x(a[0])})'
    CALLS['FindPlanetByDiplomaticStatus'] = lambda E, a: f'find_planet_by_diplomatic_status(game, {E.x(a[0])}, {B(E, a[1])})'
    simple.update(Empire_FindStrongestKnownExceptTop='empire_find_strongest_known_except_top', StoryFlag_Get='story_flag_get', StoryFlag_IsClear='story_flag_is_clear')
    for k, v in simple.items(): CALLS[k] = (v, 'game')
    onm = dict(Story_AddPlanetID='story_add_planet_id', Story_GetVar='story_get_var', Story_SetVar='story_set_var',
               Story_SetMessageSender='story_message_sender', Story_DisableAnswer='story_disable_answer',
               Diplomacy_IsBelowPeace='diplomacy_is_below_peace', Story_PickByDifficulty='story_pick_by_difficulty',
               GetMissionCounter='battle_side_of_story', Story_SpaceBattleEnded_StoryFleet='story_space_battle_ended',
               Story_SpaceBattleEnded_Empire='space_battle_ended_empire', Story_SpaceBattleEnded_Fleet='space_battle_ended_fleet',
               Story_SpaceBattleStarted_Fleet='story_battle_started_fleet', Planet_DistanceToEmpire='planet_distance_to_empire',
 Story_GetFleetLevel='story_get_fleet_level',
               Empire_GetKnownPlanetCentre='empire_get_known_planet_centre', Empire_GetActiveResearch='empire_get_active_research',
               )
    for k, v in onm.items(): CALLS[k] = (v, 'm')
    bools = {'Story_WinMission': (1,), 'Story_Start': (1,), 'Planet_RemoveInfoTag': (2,), 'Planet_AddInfoTag': (2,), 'OnEmpireMet': (1,)}
    B = lambda E, e: ('true' if e[1] else 'false') if isc(e) else E.x(e)

    def f(name):
        def d(g): CALLS[name] = g; return g
        return d

    @f('Story_WinMission')
    def _(E, a): return f'story_win_mission(game, {E.x(a[0])}, {B(E, a[1])})'
    @f('Story_Start')
    def _(E, a): return f'story_start(game, {E.x(a[0])}, {B(E, a[1])})'
    @f('Planet_RemoveInfoTag')
    def _(E, a): return f'planet_remove_info_tag(game, {E.x(a[0])}, {E.x(a[1])}, {B(E, a[2])})'
    @f('Planet_AddInfoTag')
    def _(E, a): return f'planet_add_info_tag(game, {E.x(a[0])}, {E.x(a[1])}, {B(E, a[2])})'
    @f('Planet_SetStoryLocks')
    def _(E, a): return f'planet_set_story_locks(game, {E.x(a[0])}, {B(E, a[1])})'
    @f('GetRandom')
    def _(E, a): return f'game.rng.draw({E.x(a[0])}, {E.x(a[1])}, {E.x(a[2])})'
    @f('Random_Range')
    def _(E, a): return f'game.rng.draw({E.x(a[0])}, {E.x(a[1])}, {E.x(a[2])})'
    @f('StoryFlag_Set')
    def _(E, a): return f'story_flag_put(m, {E.x(a[0])}, 1)'
    @f('StoryFlag_Clear')
    def _(E, a): return f'story_flag_put(m, {E.x(a[0])}, 0)'
    @f('StrTab_GetString')
    def _(E, a): return f'game.keyed.get({E.x(a[0])}, {E.x(a[1])})'
    @f('Story_NewFleet')
    def _(E, a): return f'story_new_fleet(game, {S(E, a[0])}, {E.x(a[1])}, {E.x(a[2])}, {E.F(a[3])}, {E.x(a[4])}, {E.x(a[5])})'
    @f('CreateFleet')
    def _(E, a): return f'story_create_fleet(game, {S(E, a[0])}, {E.x(a[1])}, {E.x(a[2])}, {E.x(a[3])}, {E.x(a[4])}, {E.F(a[5])})'
    @f('Story_FillFleetFromFleetTxt')
    def _(E, a): return f'story_fill_fleet_from_txt(game, {", ".join(E.x(x) for x in a)})'

    def S(E, e):
        """a char* argument as a std::string"""
        if e[0] in ('cstr', 'cstrv', 's+', 'text', 'empty', 'itoa', 'strobj'): return E.x(e)
        if e[0] == '?': return f'({E.x(e[1], 1)} ? {S(E, e[2])} : {S(E, e[3])})'
        return E.text(e)
    @f('Story_SetMessageParam')
    def _(E, a): return f'story_set_message_param(game, {E.x(a[0])}, {S(E, a[1])})'
    @f('UpdateMissionObjective')
    def _(E, a):
        args = ', '.join(S(E, x) for x in a[1:-2] if x != C(0))
        st = '' if a[-1] == C(-1) else ', ' + E.x(a[-1])
        return f'story_update_objective(game, {E.x(a[0])}, {{{args}}}, {E.x(a[-2])}{st})'
    @f('FailMissionObjective')
    def _(E, a):
        st = '' if a[-1] == C(-1) else ', ' + E.x(a[-1])
        return f'story_fail_objective(game, {E.x(a[0])}{st})'
    @f('Story_AddSpecialDiplomacy')
    def _(E, a):
        assert a[2] == C(-1)
        return f'story_add_special_diplomacy(game, {E.x(a[0])}, {E.x(a[1])})'
    @f('Story_TagPlanet')
    def _(E, a): return f'story_tag_planet(game, {", ".join(E.x(x) for x in a)})'
    @f('AddEmpireMoney_Logged')
    def _(E, a):
        x = E.x(a[2])
        if isc(a[2]) and len(a) > 5:                       # a constant double, in two pushes
            assert isc(a[3])
            x = repr(struct.unpack('<d', struct.pack('<ii', a[2][1], a[3][1]))[0])
        if a[0] == ('m', 'i32', C(0x6d2c68)) and a[1] == C(-1): return f'player_money(game, {x})'
        return f'add_empire_money(game, {E.x(a[0])}, {E.x(a[1])}, {x})'
    @f('Fleet_SetOrder')
    def _(E, a):
        o = lambda e: '0' if e == C(0) else f'order_arg({E.F(e) if E.isf(e) or e[0] == "m" else E.x(e)})'
        return f'fleet_set_order(game, {E.x(a[0])}, {E.x(a[1])}, {E.x(a[2])}, {o(a[3])}, {o(a[4])})'
    @f('PlayVideo')
    def _(E, a): return f'story_play_video(game, {S(E, a[0])})'
    @f('UI_ShowNotice')
    def _(E, a): return f'ui_show_notice(game, {S(E, a[0])}, {E.x(a[1])})'
    @f('ShowNotification')
    def _(E, a): return f'show_notification(game, {S(E, a[0])}, {E.x(a[1])}, {B(E, a[2])}, {B(E, a[3])})'
    @f('GameAssert')
    def _(E, a): return f'game_assert({E.x(a[2] if len(a) > 2 else a[-1])})'
    @f('Game_Win')
    def _(E, a): return f'game_win(game, {B(E, a[0])})'
    @f('PlaceBuildingOnPlanet')
    def _(E, a): return f'place_building_on_planet(game, {E.x(a[0])}, {E.x(a[1])}, {B(E, a[2])}, {E.x(a[3])}, {E.x(a[4])}, {E.x(a[5])})'
    @f('UnitDesign_RecalcStats')
    def _(E, a): return f'unit_design_recalc_stats(game, {E.x(a[0])}, {E.x(a[1])}, {B(E, a[2])}, {B(E, a[3])})'
    @f('UnitDesign_FitBestEquipment')
    def _(E, a): return f'unit_design_fit_best_equipment(game, {E.x(a[0])}, {E.x(a[1])}, {B(E, a[2])})'
    @f('Design_DeleteUnits')
    def _(E, a): return f'design_delete_units(game, {E.x(a[0])}, {E.x(a[1])}, {E.x(a[2])}, {B(E, a[3])})'
    @f('SetScriptTimer')
    def _(E, a): return f'empire_morale_penalty(m, {E.x(a[0])})'
    for n, bit, off in (('Story_SetFleetBlink', '0x80', '0x52'), ('Story_SetFleetReportWhenSeen', '0x40', '0x52'), ('Story_SetFleetNotTargetable', '2', '0x53')):
        CALLS[n] = lambda E, a, bit=bit, off=off: f'story_fleet_bit(game, {E.x(a[0])}, {off}, {bit}, {B(E, a[1])})'
    CALLS['Story_SetFleetStoryMark'] = lambda E, a: f'story_fleet_bit(game, {E.x(a[0])}, 0x53, 1, true)'
    CALLS['Story_ClearFleetStoryMark'] = lambda E, a: f'story_fleet_bit(game, {E.x(a[0])}, 0x53, 1, false)'
    CALLS['Distance2D_Rounded'] = lambda E, a: f'distance_2d({", ".join(E.F(x) for x in a)})'
    CALLS['CalculatePointOnLine'] = lambda E, a: f'point_on_line({", ".join(ref(E, x) for x in a[:2])}, {", ".join(E.F(x) for x in a[2:])})'
    CALLS['Empire_GetKnownPlanetCentre'] = lambda E, a: f'empire_known_planet_centre(game, {E.x(a[2])}, {ref(E, a[0])}, {ref(E, a[1])})'
    CALLS['f_641ce0'] = lambda E, a: f'{ref(E, a[0])} = OfferPick{{{E.x(a[1])}}}'
    CALLS['RandomPick_Offer'] = lambda E, a: f'{ref(E, a[0])}.offer(game, {E.x(a[1])})'
    CALLS['f_664800'] = lambda E, a: f'{S(E, a[0])}.compare({S(E, a[1])})'
    def nothing(E, a): return '(void)0'
    for n in ('PlayClickSound', 'StoryScript_NoOp', 'TriggerMissionEvent'): CALLS[n] = nothing
    CALLS['SendMissionSignal_Story'] = lambda E, a: f'story_end_queue_push(game, {E.x(a[1])}, {E.x(a[2])})' if a[0] == C(0xb83ac8) else f'LOCAL_LIST_push({E.x(a[0])}, {E.x(a[1])}, {E.x(a[2])})'
    CALLS['Random_WeightedPick'] = lambda E, a: f'game.pick.pick(game.rng, {E.x(a[0])}, {E.x(a[1])})'
    CALLS['Random_WeightedPick_Reset'] = lambda E, a: 'game.pick.reset()'
    CALLS['IsPointInTriangle2D'] = lambda E, a: f'point_in_triangle({", ".join(E.F(x) for x in a)})'
    def design_of(E, e):
        t = E.text(e)
        return t[len('design_text('):-1] if t.startswith('design_text(') else None
    CALLS['strcpy'] = lambda E, a: f'design_name({z}, {S(E, a[1])})' if (z := design_of(E, a[0])) else (f'fleet_name(game, {E.x(z)}, {S(E, a[1])})' if (z := fleet_of(E, a[0])) is not None else f'put_text(m, {E.x(a[0])}, {S(E, a[1])})')
    CALLS['FindNearestFleetToPlanet'] = lambda E, a: f'find_nearest_fleet_to_planet(game, {E.x(a[0])}, {E.F(a[1])}, {", ".join(B(E, x) for x in a[2:])})'
    CALLS['FindBuildingOnEmpirePlanets'] = lambda E, a: f'find_building_on_empire_planets(game, {E.x(a[0])}, {ref(E, a[1])}, {ref(E, a[2])}, {E.x(a[3])})'

    def ref(E, e):
        x = E.x(e)
        return x[1:] if x[0] == '&' else x
    def fleet_of(E, e):
        """the fleet whose record (its name comes first) e points at"""
        P = ('m', 'i32', C(0x999b70))
        if e[0] == '+' and P in e[1] and e[2] == 0:
            r = [t for t in e[1] if t != P]
            if len(r) == 1 and r[0][0] == '*' and r[0][2] == 0x80: return r[0][1]
        return None
    install.fleet_of = fleet_of
