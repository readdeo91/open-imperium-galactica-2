#include "core/trade.h"

#include "core/commands.h"

#include "core/ai.h"
#include "core/designs.h"
#include "core/game.h"
#include "core/story.h"
#include "core/starmap_sim.h"
#include "core/fleets.h"

#include <algorithm>
#include <cstring>

namespace ig2 {

namespace {

constexpr uint32_t kPools = 0x982990;      // g_Empire_BudgetPools: double [empire*6 + pool]
constexpr uint32_t kShares = 0x999bd0;     // g_Empire_BudgetShares_1: double [empire*6 + pool - 1]
constexpr uint32_t kLimits = 0x9932e8;     // g_Empire_MoneyLimits_1: double [empire*6 + pool - 1]
constexpr uint32_t kMoney = 0x99c010;      // g_Empire_Money: double [empire]
constexpr uint32_t kSlots = 0x99ca88;      // g_MarketSlots
constexpr uint32_t kSlotCount = 0xba4978;  // g_Market_SlotCount
constexpr uint32_t kRecords = 0xba68e8;    // g_TradeRecords_E1Planet
constexpr uint32_t kRecordCounts = 0xba4834; // g_TradeRecordCounts_Array (empires 1..18)
constexpr uint32_t kNumDesigns = 0x9828f0; // g_EmpireNumUnitDesigns
constexpr uint32_t kStoryDesigns = 0xb85930; // g_StoryDesigns_Array, 0x94 each

double& pool_at(Game& game, int empire, int pool)
{
    return game.mem.at<double>(kPools + static_cast<uint32_t>(empire * 6 + pool) * 8);
}

uint8_t* design_at(Game& game, int empire, int index)
{
    return game.unit_designs.at(static_cast<std::size_t>(empire)).at(static_cast<std::size_t>(index)).data();
}

template <class T> T rd(const uint8_t* p, std::size_t off)
{
    T v;
    std::memcpy(&v, p + off, sizeof v);
    return v;
}
template <class T> void wr(uint8_t* p, std::size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

// A trade record's bytes; records live in the memory image.
void copy_record(Game& game, uint32_t dst, uint32_t src)
{
    std::memmove(game.mem.ptr(dst, 0x98), game.mem.ptr(src, 0x98), 0x98);
}

} // namespace

double get_empire_money(Game& game, int empire, int pool)
{
    auto& m = game.mem;
    const uint32_t ue = static_cast<uint32_t>(empire);
    if (pool <= 0)
        return m.at<double>(kMoney + ue * 8);
    auto limit = [&](int k) { return m.at<double>(0x9932e0 + ue * 0x30 + static_cast<uint32_t>(k) * 8); };
    double sum = 0.0;
    for (int k = 1; k <= 3; k++)
        if (k != pool) {
            const double v = pool_at(game, empire, k) - limit(k);
            sum = (v > 0.0 ? v : 0.0) + sum;
        }
    double r = pool_at(game, empire, pool) + sum;
    if (m.at<double>(kMoney + ue * 8) - r < limit(0))
        r = m.at<double>(kMoney + ue * 8) - limit(0);
    if (m.at<double>(kShares + ue * 0x30 + static_cast<uint32_t>(pool - 1) * 8) < m.at<double>(0x67e418))
        r = 0.0;
    return r;
}

bool add_empire_money(Game& game, int empire, int pool, double amount)
{
    auto& m = game.mem;
    const uint32_t ue = static_cast<uint32_t>(empire);
    // copies kept by the original and never read
    m.at<uint64_t>(0xa9b408) = m.at<uint64_t>(kMoney + ue * 8);
    m.at<uint64_t>(0xa9b418) = m.at<uint64_t>(kPools + ue * 0x30 + 8);
    m.at<uint64_t>(0xa9b410) = m.at<uint64_t>(kPools + ue * 0x30 + 16);
    m.at<uint64_t>(0xa9b420) = m.at<uint64_t>(kPools + ue * 0x30 + 24);
    if (amount > 0.0 && m.at<uint8_t>(0x992d34 + ue) != 1) { // not a human player
        amount = static_cast<double>(m.at<float>(0x6bd128 + static_cast<uint32_t>(m.at<int32_t>(0x712668)) * 4)) * amount;
        if (m.at<uint8_t>(0x99c582)) // g_IsNetworkGame
            amount = amount / m.at<double>(0x67e398);
    }
    double& sum_unused = m.at<double>(0xa9b400);
    sum_unused = 0.0;
    for (int k = 1; k <= 3; k++)
        sum_unused = sum_unused + pool_at(game, empire, k);
    const bool pool_le0 = pool <= 0;
    if (pool < 0)
        pool = 0;
    auto finish = [&] {
        double& money = m.at<double>(kMoney + ue * 8);
        money = 0.0;
        for (int k = 1; k <= 3; k++)
            money = pool_at(game, empire, k) + money;
        return true;
    };
    auto above_limit = [&](int k) {
        const double x = pool_at(game, empire, k) - m.at<double>(kLimits + ue * 0x30 + static_cast<uint32_t>(k - 1) * 8);
        return x > 0.0 ? x : 0.0;
    };
    if (amount > 0.0) {
        if (pool > 0) {
            pool_at(game, empire, pool) = amount + pool_at(game, empire, pool);
        } else {
            for (int i = 0; i < 5; i++)
                pool_at(game, empire, i + 1) =
                    amount * m.at<double>(kShares + ue * 0x30 + static_cast<uint32_t>(i) * 8) + pool_at(game, empire, i + 1);
        }
        return finish();
    }
    double a = -amount;
    double total = 0.0;
    for (int k = 1; k <= 3; k++)
        total = total + pool_at(game, empire, k);
    double avail = 0.0, from_pool = 0.0;
    for (int k = 1; k <= 3; k++)
        if (k != pool)
            avail = above_limit(k) + avail;
    if (pool > 0)
        from_pool = pool_at(game, empire, pool) < a ? pool_at(game, empire, pool) : a;
    if (pool == 0) {
        if (a > total) {
            if (pool_le0) {
                for (int k = 1; k <= 3; k++) {
                    a = a - pool_at(game, empire, k);
                    pool_at(game, empire, k) = 0.0;
                }
                for (int k = 1; k <= 3; k++)
                    pool_at(game, empire, k) =
                        pool_at(game, empire, k) - a * m.at<double>(kShares + ue * 0x30 + static_cast<uint32_t>(k - 1) * 8);
                double& money = m.at<double>(kMoney + ue * 8);
                money = 0.0;
                for (int k = 1; k <= 3; k++)
                    money = pool_at(game, empire, k) + money;
            }
            return false;
        }
    } else if (from_pool + avail < a) {
        return false;
    }
    pool_at(game, empire, pool) = pool_at(game, empire, pool) - from_pool;
    a = a - from_pool;
    auto ratio_of = [&](double have) {
        if (!(have > m.at<double>(0x67ea58)))
            return 0.0;
        if (have < a)
            return 1.0;
        return a / have;
    };
    double ratio = ratio_of(avail);
    for (int k = 1; k <= 3; k++)
        if (k != pool) {
            const double d = above_limit(k) * ratio;
            pool_at(game, empire, k) = pool_at(game, empire, k) - d;
            a = a - d;
        }
    if (pool == 0 && a > m.at<double>(0x67e418)) {
        double s = 0.0;
        for (int k = 1; k <= 3; k++)
            s = s + pool_at(game, empire, k);
        ratio = ratio_of(s);
        for (int k = 1; k <= 3; k++) {
            const double d = ratio * pool_at(game, empire, k);
            pool_at(game, empire, k) = pool_at(game, empire, k) - d;
            a = a - d;
        }
    }
    return finish();
}

int count_units_of_type_on_planet(Game& game, int planet, int type, bool working)
{
    const int n = game.mem.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(planet) * 4); // g_Planet_BuildingSlotsUsed
    const auto& list = game.buildings.at(static_cast<std::size_t>(planet));
    int count = 0;
    for (int i = 1; i <= n; i++) {
        const auto& b = list.at(static_cast<std::size_t>(i));
        if (b.raw[0] == static_cast<uint8_t>(type) && b.get<int16_t>(8) == 0 && (!working || (b.raw[0x19] & 1)))
            count++;
    }
    return count;
}

int story_pick_random_pool_design(Game& game, int32_t& chassis)
{
    auto& m = game.mem;
    // (an assertion when fewer than 10001: only a log line)
    const int id = game.rng.draw(11, 10000, m.at<int32_t>(0xba42c4) - 1); // story.cpp line 0x5bd
    const int n = m.at<int32_t>(0xba42c0);                                // g_StoryNumDesigns
    int k = 0;
    while (k < n && m.at<int32_t>(kStoryDesigns + static_cast<uint32_t>(k) * 0x94) != id)
        k++;
    if (k < n) {
        chassis = m.at<int32_t>(kStoryDesigns + static_cast<uint32_t>(k) * 0x94 + 0x24);
        return id;
    }
    return 0;
}

int story_get_or_add_race_design(Game& game, int empire, int story_id, int fallback)
{
    auto& m = game.mem;
    const int num = m.at<int32_t>(kNumDesigns + static_cast<uint32_t>(empire) * 4);
    int i = 0x28;
    while (i <= num && rd<int32_t>(design_at(game, empire, i), 0x80) != story_id)
        i++;
    if (i <= num)
        return i;
    const int n = m.at<int32_t>(0xba42c0);
    int k = 0;
    while (k < n && m.at<int32_t>(kStoryDesigns + static_cast<uint32_t>(k) * 0x94) != story_id)
        k++;
    if (k >= n)
        return fallback; // (an error log line)
    const uint32_t sd = kStoryDesigns + static_cast<uint32_t>(k) * 0x94;
    i = unit_design_allocate_slot(game, empire, m.at<int32_t>(sd + 0x20));
    uint8_t* d = design_at(game, empire, i);
    std::strcpy(reinterpret_cast<char*>(d), reinterpret_cast<const char*>(m.ptr(sd + 4)));
    wr<int32_t>(d, 0x80, story_id);
    d[0x18] = m.at<uint8_t>(sd + 0x1c);
    d[0x19] = 1;
    wr<int32_t>(d, 0x44, m.at<int32_t>(sd + 0x24));
    for (int p = 1; p <= m.at<int32_t>(sd + 0x28); p++) {
        d[0x50 + p] = m.at<uint8_t>(sd + 0x60 + static_cast<uint32_t>(p) * 4);
        d[0x5d + p] = m.at<uint8_t>(sd + 0x2c + static_cast<uint32_t>(p) * 4);
    }
    unit_design_recalc_stats(game, empire, i, false, true);
    return i;
}

void update_trade_timers(Game& game)
{
    auto& m = game.mem;
    const int speed = m.at<int32_t>(0x98ffc4);
    const int month = m.at<int32_t>(0x993284), day = m.at<int32_t>(0x993f08), year = m.at<int32_t>(0x990458);
    if (m.at<int32_t>(0x719ccc) != month) { // g_LastTradeUpdateMonth
        m.at<int32_t>(0xbc8004) = game.crt.rand() % 20 + 20; // g_Trade_DeliveryDays
        m.at<int32_t>(0x719ccc) = month;
    }
    bool new_day = false;
    if (m.at<int32_t>(0xba4998) != day) { // g_LastTradeUpdateDay
        new_day = true;
        m.at<int32_t>(0xba4998) = day;
        for (int e = 1; e <= 18; e++) {
            const uint32_t cnt = kRecordCounts + static_cast<uint32_t>(e - 1) * 4;
            for (int i = 0; i < m.at<int32_t>(cnt); i++) {
                const uint32_t r = kRecords + static_cast<uint32_t>(e - 1) * 0x1db0 + static_cast<uint32_t>(i) * 0x98;
                int32_t& left = m.at<int32_t>(r + 4);
                if (left > 0)
                    left--;
                if (left == 0) {
                    uint8_t rec[0x98];
                    std::memcpy(rec, m.ptr(r, 0x98), 0x98);
                    process_trade_completion(game, e, rec);
                }
            }
        }
    }
    // records with no days left go (the record moved into the gap is skipped: the
    // pass repeats while it removed one); the move copies one record past the count
    for (int e = 1; e <= 18; e++) {
        const uint32_t cnt = kRecordCounts + static_cast<uint32_t>(e - 1) * 4;
        const uint32_t base = kRecords + static_cast<uint32_t>(e - 1) * 0x1db0;
        bool removed;
        do {
            removed = false;
            for (int i = 0; i < m.at<int32_t>(cnt); i++) {
                const uint32_t r = base + static_cast<uint32_t>(i) * 0x98;
                if (m.at<int32_t>(r + 4) != 0)
                    continue;
                const int n = m.at<int32_t>(cnt);
                removed = true;
                for (int k = i; k < n; k++)
                    copy_record(game, base + static_cast<uint32_t>(k) * 0x98, base + static_cast<uint32_t>(k + 1) * 0x98);
                m.at<int32_t>(cnt) = n - 1;
            }
        } while (removed);
    }
    // a record whose planet is no longer the empire's goes to the empire's last
    // planet with a spaceport (type 0x32, working), or is refunded and removed
    const int max_planets = m.at<int32_t>(0x6d2cf4);
    const bool cheat = m.at<uint8_t>(0x99c68c) != 0;
    for (int e = 1; e <= 18; e++) {
        const uint32_t cnt = kRecordCounts + static_cast<uint32_t>(e - 1) * 4;
        const uint32_t base = kRecords + static_cast<uint32_t>(e - 1) * 0x1db0;
        bool changed;
        do {
            changed = false;
            for (int i = 0; i < m.at<int32_t>(cnt); i++) {
                const uint32_t r = base + static_cast<uint32_t>(i) * 0x98;
                const int32_t planet = m.at<int32_t>(r);
                if (m.at<uint8_t>(0x96f540 + static_cast<uint32_t>(planet) * 0x188) == e)
                    continue;
                changed = true;
                bool any = false;
                for (int p = 1; p <= max_planets; p++)
                    if (m.at<uint8_t>(0x96f6c8 + static_cast<uint32_t>(p - 1) * 0x188) == e &&
                        (count_units_of_type_on_planet(game, p, 0x32, true) > 0 || cheat)) {
                        any = true;
                        break;
                    }
                if (any) {
                    int last = 0;
                    for (int p = 1; p <= max_planets; p++)
                        if (m.at<uint8_t>(0x96f6c8 + static_cast<uint32_t>(p - 1) * 0x188) == e &&
                            (count_units_of_type_on_planet(game, p, 0x32, true) > 0 || cheat || m.at<uint8_t>(0xbc8000)))
                            last = p;
                    m.at<int32_t>(r) = last;
                    continue;
                }
                add_empire_money(game, e, 0, static_cast<double>(m.at<int32_t>(r + 0x10)));
                const int n = m.at<int32_t>(cnt);
                for (int k = i; k < n; k++)
                    copy_record(game, base + static_cast<uint32_t>(k) * 0x98, base + static_cast<uint32_t>(k + 1) * 0x98);
                m.at<int32_t>(cnt) = n - 1;
            }
        } while (changed);
    }

    // new offers
    int32_t& slot_count = m.at<int32_t>(kSlotCount);
    int free = 40 - slot_count;
    for (int i = 0; i < slot_count; i++)
        if (m.at<int16_t>(kSlots + static_cast<uint32_t>(i) * 0x84 + 0x16) < 1)
            free++;
    int32_t& extra_timer = m.at<int32_t>(0xba145c); // g_Market_ExtraOfferTimer
    extra_timer -= speed;
    if (free > 0) {
        int empire = 0, index84 = 0, count = 0;
        bool hull_name = false, race_name = false, have = false;
        float factor = 0.0f;
        const int r0 = game.rng.draw(11, 0, 2000); // trade.cpp line 0x708
        if (r0 < speed) {
            // a design of a major empire: kind 1 or 2, 1..3 of it, flags pick its sort
            empire = game.rng.draw(11, 1, m.at<int32_t>(0x6d2cf8));
            const int kind = game.rng.draw(11, 1, 2);
            count = game.rng.draw(11, 1, 3);
            bool f13 = game.rng.draw(11, 1, 3) == 1;
            bool f15 = game.rng.draw(11, 1, 10) == 1;
            bool f14 = game.rng.draw(11, 1, 20) == 1;
            bool f16 = game.rng.draw(11, 1, 30) == 1;
            if (kind == 2) {
                f13 = f14 = f15 = f16 = false;
            } else if (f16) {
                f13 = f14 = f15 = false;
                count = 1;
            } else if (f14) {
                f13 = f15 = false;
            } else if (f15) {
                f13 = false;
            }
            int r;
            if (game.rng.draw(11, 1, 3) == 1 && !f15 && !f14)
                r = game.rng.draw(11, 0x46, 0x78);
            else
                r = game.rng.draw(11, 0x6e, 0x8c);
            factor = static_cast<float>(static_cast<double>(r) / m.at<double>(0x67e3b0));
            if (f13)
                count *= 5;
            int tries = 0, pick = 0;
            const uint8_t* d = nullptr;
            for (;;) {
                pick = game.rng.draw(11, 0x29, m.at<int32_t>(kNumDesigns + static_cast<uint32_t>(empire) * 4));
                if (++tries >= 500)
                    break;
                d = design_at(game, empire, pick);
                if (rd<int16_t>(d, 0x16) != kind || rd<int32_t>(d, 0x80) != 0)
                    continue;
                if (d[0x36] == 0) {
                    if (!d[0x34] && !d[0x35] && !d[0x38] && !f13 && !f15 && !f14 && !f16)
                        break;
                } else if (f13) {
                    break;
                }
                if ((d[0x34] && f15) || (d[0x35] && f14) || (d[0x38] && f16))
                    break;
            }
            if (tries < 500 && rd<int16_t>(d, 0x16) > 0 && d[0x37] == 0) {
                index84 = pick;
                hull_name = true;
                have = true;
            }
        } else if (extra_timer < 0) {
            // a story design for empire 9's list (sold by traders)
            extra_timer = game.rng.draw(11, 0x78, 0xc8) * 50;
            empire = 9;
            int tries = 0;
            int32_t chassis = 0;
            int id = story_pick_random_pool_design(game, chassis);
            bool human_has_hull = false;
            while (id != 0) {
                bool ok = true;
                bool hull = false;
                const int32_t hull_item = m.at<int32_t>(0x6d3e7c + static_cast<uint32_t>(chassis) * 0x24);
                for (int h = 1; h <= m.at<int32_t>(0x6d2cf8); h++) {
                    if (m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(h)) != 1)
                        continue;
                    int item = -1;
                    switch (chassis) {
                    case 4: item = 2; break;
                    case 6: item = 5; break;
                    case 7: item = 6; break;
                    case 8: item = 7; break;
                    case 9: item = 8; break;
                    case 10: item = 9; break;
                    case 11: item = 10; break;
                    case 20: item = 0x91; break;
                    case 21: case 23: item = 0x92; break;
                    case 22: item = 0x93; break;
                    default: break;
                    }
                    if (item >= 0 && m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(item) * 0x114 + static_cast<uint32_t>(h)) != 5)
                        ok = false;
                    if (m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(hull_item) * 0x114 + static_cast<uint32_t>(h)) == 5)
                        hull = true;
                }
                human_has_hull = hull;
                if (tries < 5 && hull)
                    ok = false;
                if (++tries >= 500)
                    break;
                if (!ok) {
                    id = story_pick_random_pool_design(game, chassis);
                    human_has_hull = false;
                    continue;
                }
                index84 = story_get_or_add_race_design(game, 9, id, 3);
                const int32_t size = rd<int32_t>(design_at(game, 9, index84), 0x48);
                if (size > 4)
                    race_name = true;
                count = size >= 5 ? 1 : 5;
                const int r = human_has_hull ? game.rng.draw(11, 0x50, 0x78) : game.rng.draw(11, 0x6e, 0x8c);
                factor = static_cast<float>(static_cast<double>(r) / m.at<double>(0x67e3b0));
                hull_name = human_has_hull;
                have = true;
                break;
            }
        }
        if (have) {
            uint8_t* d = design_at(game, empire, index84);
            wr<int32_t>(d, 0x6c, count);
            d[0x70] = 0;
            wr<int32_t>(d, 0x74, year);
            wr<int32_t>(d, 0x78, month);
            wr<int32_t>(d, 0x7c, day);
            int slot = 0;
            while (slot < slot_count && m.at<int16_t>(kSlots + static_cast<uint32_t>(slot) * 0x84 + 0x16) > 0)
                slot++;
            if (slot < slot_count || slot_count < 40) {
                if (slot >= slot_count)
                    slot = slot_count++;
                uint8_t* s = m.ptr(kSlots + static_cast<uint32_t>(slot) * 0x84, 0x84);
                std::memcpy(s, d, 0x84);
                if (hull_name) {
                    std::strcpy(reinterpret_cast<char*>(s),
                                reinterpret_cast<const char*>(m.ptr(0x982d38 + static_cast<uint32_t>(rd<int32_t>(s, 0x48)) * 0x114)));
                } else if (race_name) {
                    const int secondary = game.rng.draw(11, 0, 1);
                    unit_design_make_race_name(game, rd<int16_t>(s, 0x40), rd<int32_t>(s, 0x44), s, secondary);
                    const std::size_t len = std::strlen(reinterpret_cast<char*>(s));
                    wr<uint16_t>(s, len, m.at<uint16_t>(0x71a39c)); // g_Market_NewItem_ID: " "
                    std::strcat(reinterpret_cast<char*>(s), reinterpret_cast<const char*>(d));
                }
                const float price = static_cast<float>(rd<int32_t>(s, 0x24));
                wr<int32_t>(s, 0x24, static_cast<int32_t>(static_cast<double>(price) * static_cast<double>(factor)));
                // Market_ApplyStoryDiscount (0x5da6f4)
                if (m.at<int32_t>(0xba13f8) != 0)
                    wr<int32_t>(s, 0x24, static_cast<int32_t>(static_cast<double>(rd<int32_t>(s, 0x24)) * m.at<double>(0x67e548)));
            }
        }
    }
    // offers older than 180 days may go
    if (new_day) {
        const int now = date_to_ticks(year, month, day, 0);
        for (int i = 0; i < slot_count; i++) {
            const uint32_t s = kSlots + static_cast<uint32_t>(i) * 0x84;
            const int age = now - date_to_ticks(m.at<int32_t>(s + 0x74), m.at<int32_t>(s + 0x78), m.at<int32_t>(s + 0x7c), 0);
            if (age <= date_to_ticks(0, 7, 1, 0))
                continue;
            if (game.rng.draw(11, 0, 500) >= speed)
                continue;
            m.at<int16_t>(s + 0x16) = -1;
            if (m.at<int32_t>(0xbc8010) == i) { // g_TradeUI_SelectedSlot
                m.at<int32_t>(0x719cd8) = 50000; // g_TradeUI_SelectedRow
                if (m.at<int32_t>(0xba48a0) != 50000) {
                    m.at<uint8_t>(0xba47eb) = 0;
                    m.at<uint32_t>(0xba47f0) = 0x3fc90e56;
                    m.at<int32_t>(0xba48a0) = 50000;
                    m.at<uint8_t>(0xba47ea) = m.at<int32_t>(0xba4830 + static_cast<uint32_t>(m.at<int32_t>(0x6d2c68)) * 4) < 1;
                    m.at<int32_t>(0xba48ac) = m.at<int32_t>(0xbc8014);
                }
            }
        }
    }
}

// ProcessTradeCompletion (0x64cf50)(empire, the record by value): a bought design
// arrives. The design (record +0x14; a tank's race becomes the buyer) is the last of
// the empire's own designs (slots 0x29..) that is the same (UnitDesign_IsSame), or a
// new slot (+0x18 0, +0x1a 1); its stats are recalculated, and the units go to the
// planet (+0) or, for ships, the nearest fleet of the empire within 6 (OnUnitBuilt,
// count +0xc, whole). Then story event 0x13 (empire, design, count, planet).
void process_trade_completion(Game& game, int e, uint8_t* rec)
{
    auto& m = game.mem;
    uint8_t* d = rec + 0x14;
    int16_t kind;
    std::memcpy(&kind, d + 0x16, 2);
    if (kind == 2) {
        const int16_t race = static_cast<int16_t>(e);
        std::memcpy(d + 0x40, &race, 2);
    }
    int slot = 0;
    const uint32_t ue = static_cast<uint32_t>(e);
    for (int i = 0x29; i <= m.at<int32_t>(0x9828f0 + ue * 4); i++) { // g_EmpireNumUnitDesigns
        int16_t k;
        std::memcpy(&k, game.design(e, i) + 0x16, 2);
        if (k >= 0 && unit_design_is_same(game.design(e, i), d))
            slot = i;
    }
    if (slot == 0) {
        slot = unit_design_allocate_slot(game, e, 0);
        uint8_t* nd = game.design(e, slot);
        std::memcpy(nd, d, 0x84);
        nd[0x18] = 0;
        nd[0x1a] = 1;
    }
    unit_design_recalc_stats(game, e, slot, false, false);
    int32_t planet, count;
    std::memcpy(&planet, rec, 4);
    std::memcpy(&count, rec + 0xc, 4);
    const int fleet = find_nearest_fleet_to_planet(game, planet, 6.0f, true, true, false, false, 0);
    const uint8_t* nd = game.design(e, slot);
    int16_t nk;
    std::memcpy(&nk, nd + 0x16, 2);
    on_unit_built(game, planet, fleet, slot, count, 0, nk == 1, nk, nd[0x36] != 0, nd[0x37] != 0, true);
    story_trigger_special(game, 0x13, e, slot, count, planet);
}

// Each purchase, while the empire has fewer than 50 deliveries under way: the record
// goes to g_TradeMessageData_Buffer (0xbc7f48), and if the empire has at least -price
// (the check compares the money with the price negated, so any empire not deep in
// debt can buy, an original bug), the slot still offers it (kind >= 0) with at least
// the quantity, and the planet is the empire's, the price is paid, the record becomes a
// delivery (g_TradeRecords) and the slot offers that many less (emptied at 0). For the
// player the trade screen's selection follows.
void trade_buy_commands(Game& game, StepCommands& cmds)
{
    auto& m = game.mem;
    for (Command* c; (c = cmds.take(0x51)) != nullptr;) {
        const int e = c->empire;
        uint8_t* buf = m.ptr(0xbc7f48, 0x98);
        std::memset(buf, 0, 0x98);
        if (!c->args.empty())
            std::memcpy(buf, c->args[0].data(), std::min<std::size_t>(0x98, c->args[0].size()));
        int32_t& count = m.at<int32_t>(0xba4830 + static_cast<uint32_t>(e) * 4); // g_TradeRecordCounts
        if (count >= 50)
            continue;
        const int slot = m.at<int32_t>(0xbc7f50), quantity = m.at<int32_t>(0xbc7f54);
        const double cost = -static_cast<double>(m.at<int32_t>(0xbc7f58));
        const uint32_t S = 0x99ca88 + static_cast<uint32_t>(slot) * 0x84; // g_MarketSlots
        if (get_empire_money(game, e, 0) < cost || m.at<int16_t>(S + 0x16) < 0 || quantity > m.at<int32_t>(S + 0x6c) ||
            m.at<uint8_t>(0x96f540 + static_cast<uint32_t>(m.at<int32_t>(0xbc7f48)) * 0x188) != e)
            continue;
        add_empire_money(game, e, 0, cost); // AddEmpireMoney_Logged
        std::memcpy(m.ptr(0xba4b38 + static_cast<uint32_t>(count + e * 50) * 0x98, 0x98), buf, 0x98); // g_TradeRecords
        count++;
        int32_t& left = m.at<int32_t>(S + 0x6c);
        left -= quantity;
        if (left < 1)
            m.at<int16_t>(S + 0x16) = -1;
        if (e != m.at<int32_t>(0x6d2c68)) // g_Player_EmpireID
            continue;
        if (m.at<int16_t>(S + 0x16) < 0) {
            m.at<int32_t>(0x719cd8) = 50000; // g_TradeUI_SelectedRow
            m.at<int32_t>(0xbc8018) = 0;     // g_TradeUI_SelectedQuantity
            if (m.at<int32_t>(0xba48a0) != 50000) { // g_TradeUI_ShownRow
                m.at<int32_t>(0xba48a0) = 50000;
                m.at<uint8_t>(0xba47eb) = 0;                  // g_TradeUI_RefreshFlag
                m.at<uint8_t>(0xba47ea) = count < 1;          // g_TradeUI_IsRecordEmpty
                m.at<int32_t>(0xba48ac) = m.at<int32_t>(0xbc8014); // g_TradeUI_ShownKindTab = g_TradeUI_KindTab
            }
        } else {
            m.at<int32_t>(0xbc8018) = left;
            m.at<int32_t>(0xbc8024) = m.at<uint8_t>(S + 0x36) ? m.at<int32_t>(S + 0x24) / 5 : m.at<int32_t>(S + 0x24); // g_TradeUI_UnitPrice
        }
        m.at<uint8_t>(0xbc801c) = 0; // g_TradeUI_ProcessingFlag
    }
}

} // namespace ig2
