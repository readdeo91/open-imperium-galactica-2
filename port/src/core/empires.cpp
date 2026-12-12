#include "core/empires.h"

#include "core/game.h"

namespace ig2 {

void empire_update_budget_shares(Game& game)
{
    auto& m = game.mem;
    for (uint32_t off = 0; off <= 0x330; off += 0x30) {
        double sum = 0.0;
        for (uint32_t k = 0; k < 3; k++)
            sum = sum + m.at<double>(0x96dfb0 + off + k * 8);
        for (uint32_t k = 0; k < 5; k++) {
            const int v = static_cast<int>(m.at<double>(0x96dfb0 + off + k * 8) * 100.0 / sum); // __ftol
            m.at<double>(0x999c00 + off + k * 8) = static_cast<double>(v) / 100.0;
        }
        double& s0 = m.at<double>(0x999c00 + off);
        double& s1 = m.at<double>(0x999c08 + off);
        double& s2 = m.at<double>(0x999c10 + off);
        double total;
        for (;;) {
            total = 0.0;
            total = total + s0;
            total = total + s1;
            total = total + s2;
            if (!(total < 1.0))
                break;
            if (s0 > 0.0)
                s0 = s0 + 0.01;
            else if (s1 > 0.0)
                s1 = s1 + 0.01;
            else
                s2 = s2 + 0.01;
        }
        if (total > 1.0) {
            const double v = s0 - (total - 1.0);
            s0 = v;
            if (v < 0.0) {
                s1 = v + s1;
                s0 = 0.0;
            }
            if (s1 < 0.0) {
                s2 = s2 + s1;
                s1 = 0.0;
            }
        }
    }
}

void initialize_empire_resources(Game& game, bool reset, int empire)
{
    auto& m = game.mem;
    if (reset) {
        static constexpr double kPercents[6] = {0.0, 40.0, 40.0, 20.0, 10.0, 10.0};
        for (int e = 1; e <= 18; e++)
            if (empire == e || empire == 0)
                for (uint32_t k = 0; k < 6; k++)
                    m.at<double>(0x96dfa8 + static_cast<uint32_t>(e - 1) * 0x30 + k * 8) = kPercents[k];
    }
    empire_update_budget_shares(game);
    for (int e = 1; e <= 18; e++) {
        if (empire != e && empire != 0)
            continue;
        const uint32_t off = static_cast<uint32_t>(e) * 0x30;
        if (reset) {
            m.at<int32_t>(0x9932e0 + off) = 0; // g_Empire_MoneyLimits
            m.at<int32_t>(0x9932e4 + off) = 0;
        }
        for (uint32_t k = 0; k < 10; k++)
            m.at<int32_t>(0x9932e8 + off + k * 4) = 0;
        const double money = m.at<double>(0x99c018 + static_cast<uint32_t>(e - 1) * 8); // g_Empire_Money_Array
        for (uint32_t k = 0; k < 5; k++)
            m.at<double>(0x982998 + off + k * 8) = m.at<double>(0x999bd0 + off + k * 8) * money; // pools = shares * money
    }
}

} // namespace ig2
