// Steps the port's random table alongside a recording's draws and checks that each
// draw found the stream in the state the original's did.
//
//   tools/ig2rec.py rng-vectors REC -o draws.txt
//   build/rng_check draws.txt
//
// Input lines (see cmd_rng_vectors): `S seed` = InitRandomTable(seed); `L` = a save
// was loaded (the streams come from the save: the next draw on each stream is taken
// as given); `D kind stream lo hi state_before tick phase` = one draw.
//
// Writes that are not draws show up as differences; known ones: a load (the table
// seeded with 0, then the streams read from the save, Scenario_LoadFile 0x52e2d2),
// UpdateColonyVisuals (0x44f7d0: stream 12 set to 0 for the scenery's draws, then put
// back) and GetDiplomaticRelationship (0x47d9c0: a stream 9 draw, then the stream put
// back).
#include "core/random.h"

#include <cstdio>
#include <cstring>

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s DRAWS.txt\n", argv[0]);
        return 2;
    }
    std::FILE* f = std::fopen(argv[1], "r");
    if (!f) {
        std::perror(argv[1]);
        return 2;
    }
    ig2::CrtRand crt;
    ig2::RandomTable table;
    bool known[ig2::RandomTable::kStreams] = {};
    bool loading = false; // a load seeds the table (InitRandomTable(0)), then reads the streams from the save
    long draws = 0, checked = 0, mismatches = 0, seeds = 0, loads = 0;
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
        if (line[0] == 'S') {
            unsigned long seed = 0;
            std::sscanf(line + 1, "%lu", &seed);
            table.init(static_cast<uint32_t>(seed), crt);
            std::memset(known, loading ? 0 : 1, sizeof known);
            seeds++;
        } else if (line[0] == 'L') {
            std::memset(known, 0, sizeof known);
            loading = true;
            loads++;
        } else if (line[0] == 'D') {
            int kind = 0, stream = 0, phase = 0;
            long lo = 0, hi = 0, tick = 0;
            unsigned long before = 0;
            if (std::sscanf(line + 1, "%d %d %ld %ld %lx %ld %d", &kind, &stream, &lo, &hi, &before, &tick, &phase) != 7 ||
                stream < 0 || stream >= ig2::RandomTable::kStreams)
                continue;
            draws++;
            loading = false;
            if (known[stream]) {
                checked++;
                if (table.state(stream) != before) {
                    if (mismatches < 10)
                        std::printf("tick %ld: stream %d is %08x, the original's was %08lx (draw kind %d, phase %d)\n",
                                    tick, stream, table.state(stream), before, kind, phase);
                    mismatches++;
                }
            }
            table.set_state(stream, static_cast<uint32_t>(before)); // go on from the original's
            known[stream] = true;
            if (kind == 1 || kind == 2)
                table.draw(stream, static_cast<int32_t>(lo), static_cast<int32_t>(hi));
            else
                table.step_stream(stream);
        }
    }
    std::fclose(f);
    std::printf("%ld draws, %ld checked against the port's own state, %ld differed; %ld seeds, %ld loads\n",
                draws, checked, mismatches, seeds, loads);
    return mismatches ? 1 : 0;
}
