// Standalone test for SRPCProcessor::copy (upstream RFF-2.0 srpc_module + user's patch).
// Build: g++ -std=c++20 -O1 -g -fsanitize=address,undefined test_copy.cpp -o test_copy
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include "DataView.hpp"

namespace merutilm::SRPC::itt { using ref = uint64_t; }
#define SRPC_COPY_STATS
#include "Unit.hpp"
#include "Segment.hpp"
#include "Data.hpp"
#include "Utils.hpp"
#include "Processor.hpp"
#include "Cursor.hpp"
#include "DataView.hpp"

using namespace merutilm::SRPC;
using Index = uint64_t;
using Elem = int64_t;

struct ExactApprox {
    bool approximately(const Elem a, const Elem b) const { return a == b; }
};

using Proc = Processor<Index, Elem, ExactApprox>;

static int failures = 0;

#define CHECK(cond, ...)                                                                                              \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("  FAIL: " __VA_ARGS__);                                                                       \
            std::printf("\n");                                                                                         \
            ++failures;                                                                                                \
            return false;                                                                                              \
        }                                                                                                              \
    } while (0)

static bool verify(const Data<Index, Elem> &d, const std::vector<Elem> &expected, const char *tag) {
    CHECK(d.uncompressedSize == expected.size(), "[%s] uncompressedSize %llu != expected %zu", tag,
          (unsigned long long) d.uncompressedSize, expected.size());

    // unit invariants
    for (size_t i = 0; i < d.compressor.size(); ++i) {
        const auto &u = d.compressor[i];
        CHECK(u.start <= u.end, "[%s] unit %zu start>end", tag, i);
        CHECK(u.end < d.uncompressedSize, "[%s] unit %zu end %llu >= size", tag, i, (unsigned long long) u.end);
        CHECK(u.range() <= u.start - 1, "[%s] unit %zu references beyond itself", tag, i);
        CHECK(u.recoverIndex <= d.compressedArray.size(), "[%s] unit %zu recoverIndex out of range", tag, i);
        if (i > 0) {
            const auto &p = d.compressor[i - 1];
            CHECK(p.end < u.start, "[%s] units %zu,%zu overlap/unsorted", tag, i - 1, i);
            CHECK(p.recoverIndex <= u.recoverIndex, "[%s] recoverIndex not monotone at %zu", tag, i);
        }
    }

    // random access through SRPCUtils::compress
    for (Index i = 0; i < d.uncompressedSize; ++i) {
        const size_t ci = Utils::compress<Index>(d.compressor, i, nullptr, nullptr);
        CHECK(ci < d.compressedArray.size(), "[%s] compress(%llu)=%zu out of range (%zu)", tag,
              (unsigned long long) i, ci, d.compressedArray.size());
        CHECK(d.compressedArray[ci] == expected[i], "[%s] compress(%llu): got %lld expected %lld", tag,
              (unsigned long long) i, (long long) d.compressedArray[ci], (long long) expected[i]);
    }

    // sequential cursor (SRPCDataView::next/get) and random get(i)
    DataView<Index, Elem> view(d);
    view.reset();
    for (Index i = 0; i < d.uncompressedSize; ++i) {
        CHECK(view.currentOriginalIndex() == i, "[%s] cursor index %llu != %llu", tag,
              (unsigned long long) view.currentOriginalIndex(), (unsigned long long) i);
        CHECK(view.get() == expected[i], "[%s] cursor get at %llu: %lld expected %lld", tag,
              (unsigned long long) i, (long long) view.get(), (long long) expected[i]);
        CHECK(view.get(i) == expected[i], "[%s] get(%llu) mismatch", tag, (unsigned long long) i);
        if (i + 1 < d.uncompressedSize)
            view.next();
    }
    // setIndex / jump
    for (Index i = 0; i < d.uncompressedSize; i += 1 + d.uncompressedSize / 97) {
        DataView<Index, Elem> v2(d);
        v2.setIndex(i);
        CHECK(v2.get() == expected[i], "[%s] setIndex(%llu) mismatch", tag, (unsigned long long) i);
        DataView<Index, Elem> v3(d);
        v3.reset();
        v3.jump(i);
        CHECK(v3.get() == expected[i], "[%s] jump(%llu) mismatch", tag, (unsigned long long) i);
    }
    return true;
}

// ---- helpers mirroring generator usage -------------------------------------------------------------------------------
struct Harness {
    Proc proc;
    std::vector<Elem> expected;
    uint32_t minSize;
    Index firstUnitStart = 0; // tracks compressor.front().start without accessing private state
    explicit Harness(uint32_t minSize) : proc(minSize, 16, ExactApprox{}), minSize(minSize) {
        proc.put(0);
        expected.push_back(0);
    }
    void put(Elem v) {
        proc.put(v);
        expected.push_back(v);
    }
    void copy(Index len) {
        proc.copy(len);
        for (Index k = 1; k <= len; ++k)
            expected.push_back(expected[k]);
    }
};

static bool runCase(const char *name, uint32_t minSize, const std::vector<std::pair<char, Elem>> &ops) {
    Harness h(minSize);
    for (auto [op, v]: ops) {
        if (op == 'p')
            h.put(v);
        else if (op == 'r') { // put v values continuing the prefix from index 1 (natural repetition)
            for (Elem k = 1; k <= v; ++k)
                h.put(h.expected[k]);
        } else if (op == 'c')
            h.copy(static_cast<Index>(v));
    }
    auto d = std::move(h.proc).finish();
    const bool ok = verify(d, h.expected, name);
    std::printf("%-46s %s  (size=%zu, units=%zu, stored=%zu)\n", name, ok ? "ok" : "FAILED", h.expected.size(),
                d.compressor.size(), d.compressedArray.size());
    return ok;
}

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    // ---- deterministic edge cases -----------------------------------------------------------------------------------
    std::vector<std::pair<char, Elem>> base;
    for (Elem i = 1; i <= 20; ++i)
        base.push_back({'p', 100 + i}); // indices 1..20 unique

    auto with = [&](std::initializer_list<std::pair<char, Elem>> tail) {
        auto v = base;
        v.insert(v.end(), tail);
        return v;
    };

    runCase("unit copy, no segment in progress", 4, with({{'c', 10}, {'p', 7}, {'p', 8}}));
    runCase("small copy (len < min), no segment", 8, with({{'c', 5}, {'p', 7}}));
    runCase("copy len == minCompressSize", 6, with({{'c', 6}, {'p', 9}}));
    runCase("copy len == minCompressSize - 1", 6, with({{'c', 5}, {'p', 9}}));
    runCase("compression disabled (min=0)", 0, with({{'c', 12}, {'p', 9}, {'c', 3}}));
    runCase("segment in progress, min reached -> adjacent", 4, with({{'r', 6}, {'c', 10}, {'p', 9}}));
    runCase("segment in progress, min NOT reached", 8, with({{'r', 3}, {'c', 10}, {'p', 9}}));
    runCase("copy then natural match from index 1", 4, with({{'c', 10}, {'r', 12}, {'p', 9}}));
    runCase("consecutive copies", 4, with({{'c', 10}, {'c', 15}, {'c', 4}, {'p', 9}}));
    runCase("copy then finish (no trailing put)", 4, with({{'c', 10}}));
    runCase("copy into region whose prefix is compressed", 4,
            with({{'r', 10}, {'p', 55}, {'c', 30}, {'p', 56}}));
    runCase("natural match spanning copied unit (nested)", 4,
            with({{'c', 10}, {'p', 77}, {'r', 32}, {'p', 78}}));
    runCase("copy while nested segment (depth>=2)", 4,
            with({{'c', 10}, {'p', 77}, {'r', 25}, {'c', 12}, {'p', 79}}));
    runCase("copy while nested, then natural match", 4,
            with({{'c', 10}, {'p', 77}, {'r', 25}, {'c', 12}, {'r', 40}, {'p', 80}}));
    runCase("jump pattern: copy(p-1)+put endpoint, x8", 4,
            with({{'c', 6}, {'p', 201}, {'c', 6}, {'p', 202}, {'c', 6}, {'p', 203}, {'c', 6}, {'p', 204},
                  {'c', 6}, {'p', 205}, {'c', 6}, {'p', 206}, {'c', 6}, {'p', 207}, {'c', 6}, {'p', 208}}));

    // ---- randomized -------------------------------------------------------------------------------------------------
    const int iters = argc > 1 ? std::atoi(argv[1]) : 3000;
    std::mt19937_64 rng(12345);
    int randFail = 0;
    for (int it = 0; it < iters; ++it) {
        const uint32_t minSize = std::uniform_int_distribution<uint32_t>(0, 12)(rng);
        Harness h(minSize);
        size_t firstUnitStart = SIZE_MAX; // conservative: we query via finish-less copy of state is impossible,
        const int nops = std::uniform_int_distribution<int>(5, 60)(rng);
        bool skipped = false;
        std::string log;
        for (int o = 0; o < nops; ++o) {
            const int kind = std::uniform_int_distribution<int>(0, 9)(rng);
            const Index size = h.expected.size();
            if (kind <= 3) { // random value (small alphabet -> spontaneous matches)
                const Elem v = std::uniform_int_distribution<Elem>(1, 4)(rng);
                h.put(v);
                log += "p" + std::to_string(v) + " ";
            } else if (kind <= 6 && size > 1) { // natural repetition of prefix
                const Elem len = std::uniform_int_distribution<Elem>(1, std::min<Elem>(300, (Elem) size - 1))(rng);
                for (Elem k = 1; k <= len; ++k)
                    h.put(h.expected[k]);
                log += "r" + std::to_string(len) + " ";
            } else if (kind > 6 && size > 1) { // copy
                Index len = std::uniform_int_distribution<Index>(1, std::min<Index>(300, size - 1))(rng);
                const bool unitPath = minSize > 0 && len >= minSize;
                if (!unitPath) {
                    // respect precondition: no unit may start inside [1, len]. We can't read private compressor,
                    // so only allow small copies while the prefix [1, len] is guaranteed uncompressed:
                    // units start at index >= 2 and only after a match; restrict to len < first natural unit.
                    // Conservative rule: allow small copy only when len <= 1 or compression disabled.
                    (void) 0; // precondition asserted inside copy(); no restriction
                }
                h.copy(len);
                log += "c" + std::to_string(len) + " ";
            }
        }
        (void) firstUnitStart;
        auto d = std::move(h.proc).finish();
        char tag[64];
        std::snprintf(tag, sizeof tag, "random#%d(min=%u)", it, minSize);
        if (!verify(d, h.expected, tag)) {
            ++randFail;
            std::printf("    ops: %s\n", log.c_str());
            if (randFail > 5)
                break;
        }
        (void) skipped;
    }
    std::printf("randomized: %d iterations, %d failed\n", iters, randFail);

    std::printf("TOTAL FAILURES: %d\n", failures);
    return failures ? 1 : 0;
}