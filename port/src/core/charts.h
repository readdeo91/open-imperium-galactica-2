// The info screen's history charts (g_InfoUI_ChartHistory 0x967150): ten series of
// 55 floats per empire 1..8, sampled once a month in the simulation tick.
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

// InfoUI_SampleChartsMonthly (0x4aa630 area, misc.c 63280): when the month changed
// (g_InfoUI_ChartSampleMonth 0x9620cc), InfoUI_TakeChartSamples(0).
void info_sample_charts_monthly(Game& game);

// InfoUI_TakeChartSamples (0x4aa7b0)(set): every series moves one place left, then
// each empire gets its samples (all -1 for an inactive empire): 0 last month's taxes,
// 1 population, 2 planets, 3 space power (Fleet_GetSpacePower over its fleets),
// 4 ground power (its fleets' and planets' tank stacks of designs without +0x36),
// 5 researched items, 6 hired spies' levels, 7 battles won, 8 attitude of the others
// to it (the running sum kept at least 0), 9 a weighted total of 0-6.
void info_take_chart_samples(Game& game, int set);

// Fleet_GetSpacePower (0x4aa650)(fleet): over its ships, ftol(sqrt(+0x30 * +0x2c) +
// power); then over its tank stacks of designs with +0x36 set, ftol(sqrt(...) *
// count + power).
int fleet_get_space_power(Game& game, int fleet);

} // namespace ig2
