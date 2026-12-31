// Finds ALL solutions; the order of the letters only affects speed, never the result.
//
// Letter counts are fixed one at a time (depth first), as in template-multi.cpp, but:
//   1. a branch is dropped as soon as the numerals that are still to be chosen can no longer
//      supply the letters that were promised - or are bound to supply too many of them
//   2. the last `lookedUp` letters are not searched, they are looked up in a hash table
//   3. all letters are processed at once, one byte per letter, in a 32 byte AVX2 register
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include <immintrin.h>

#ifndef __AVX2__
#error "This needs a CPU with AVX2; compile with -march=native"
#endif

/*$data*/
// ^ letterCount, numeralCount, lookedUp, threadCount,
//   outputIndex[letter], signatures[numeral][letter], starts[start][letter]

constexpr int searched = letterCount - lookedUp;
constexpr int splitDepth = std::min(4, searched - 1); // prefixes of this length are handed out to threads
constexpr int lanes = 32;

static_assert(splitDepth >= 1 && searched <= 16 && letterCount <= lanes);

// Spare lanes hold totals: lane letterCount + e tracks the sum of the first searched - e letters.
// This catches branches where every letter looks fine on its own but numerals are not long enough for all.
constexpr int totals = std::min(lanes - letterCount, searched - 1);

constexpr int maxInNumeral (int letter) {
    int max = 0;
    for (const auto& signature : signatures) { max = std::max<int>(max, signature[letter]); }
    return max;
}

constexpr bool countsFitInByte () {
    for (const auto& start : starts) {
        for (int j = 0; j < letterCount; j++) {
            if (start[j] + 1 + letterCount * maxInNumeral(j) >= 250) { return false; }
        }
    }
    return numeralCount <= 250;
}

static_assert(countsFitInByte());

using Vec = __m256i;
struct alignas(32) Bytes { uint8_t at[lanes]; };

inline Vec load (const Bytes& bytes) { return _mm256_load_si256(reinterpret_cast<const Vec*>(bytes.at)); }
inline Bytes store (Vec vec) { Bytes bytes; _mm256_store_si256(reinterpret_cast<Vec*>(bytes.at), vec); return bytes; }

const auto startTime = std::chrono::steady_clock::now();

double elapsed () {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
}

// ---------------------------------------------------------------- output

std::mutex outputMutex;
size_t solutionCount = 0;

void outputComplete (const uint8_t* solution) {
    if (std::all_of(solution, solution + letterCount, [] (auto count) { return count == 0; })) { return; }

    std::array<int, letterCount> ordered;
    for (int j = 0; j < letterCount; j++) { ordered[outputIndex[j]] = solution[j]; }

    std::scoped_lock lock { outputMutex };
    solutionCount++;
    for (const auto count : ordered) { std::cout << count << " "; }
    std::cout << std::endl << elapsed() << " seconds" << std::endl << std::endl;
}

// ---------------------------------------------------------------- tables for the bounds

int countMax[letterCount]; // no solution can have more than this many of a letter

struct Range { Bytes max, min; }; // most / fewest letters that a numeral from some range can supply

Bytes used[searched][numeralCount];     // letters used up by writing "<count> <letter>"
Bytes promised[searched][numeralCount]; // ... and the count promised by it
Bytes fixed[searched + 1];              // which lanes are settled at a given depth

Range numeralRange[numeralCount][numeralCount];       // [from][to]
Range firstRange[searched + 1][letterCount][256];     // [depth][letter][how many are used so far]

void prepareTables (const std::array<int, letterCount>& start) {
    for (int j = 0; j < letterCount; j++) { countMax[j] = numeralCount - 1; }

    for (bool changed = true; changed;) {
        changed = false;
        for (int j = 0; j < letterCount; j++) {
            int bound = start[j] + 1;
            for (int k = 0; k < letterCount; k++) {
                int max = 0;
                for (int i = 0; i <= countMax[k]; i++) { max = std::max<int>(max, signatures[i][j]); }
                bound += max;
            }
            if (bound < countMax[j]) { countMax[j] = bound; changed = true; }
        }
    }

    std::vector<Bytes> supply(numeralCount);
    for (int i = 0; i < numeralCount; i++) {
        supply[i] = {};
        for (int j = 0; j < letterCount; j++) { supply[i].at[j] = signatures[i][j]; }
        for (int e = 0; e < totals; e++) {
            for (int j = 0; j < searched - e; j++) { supply[i].at[letterCount + e] += signatures[i][j]; }
        }
    }

    for (int depth = 0; depth < searched; depth++) {
        for (int i = 0; i < numeralCount; i++) {
            const int itself = i > 0;
            used[depth][i] = supply[i];
            used[depth][i].at[depth] += itself;
            promised[depth][i] = {};
            promised[depth][i].at[depth] = i;
            for (int e = 0; e < totals && depth < searched - e; e++) {
                used[depth][i].at[letterCount + e] += itself;
                promised[depth][i].at[letterCount + e] = i;
            }
        }
    }

    // The totals may wrap around in a byte. That is harmless for the upper bound (it saturates at 255,
    // which rejects nothing) but not for the lower one, so that one is always 0 for them.
    Range impossible;
    for (int j = 0; j < lanes; j++) {
        impossible.max.at[j] = 0;
        impossible.min.at[j] = j < letterCount ? 255 : 0;
    }

    for (int from = 0; from < numeralCount; from++) {
        Range range = impossible;
        for (int to = 0; to < numeralCount; to++) {
            if (to >= from) {
                for (int j = 0; j < lanes; j++) {
                    range.max.at[j] = std::max(range.max.at[j], supply[to].at[j]);
                    range.min.at[j] = std::min(range.min.at[j], supply[to].at[j]);
                }
            }
            numeralRange[from][to] = range;
        }
    }

    for (int depth = 0; depth <= searched; depth++) {
        fixed[depth] = {};
        for (int j = 0; j < depth; j++) { fixed[depth].at[j] = 255; }
        for (int e = 0; e < totals; e++) {
            if (depth >= searched - e) { fixed[depth].at[letterCount + e] = 255; }
        }

        for (int k = 0; k < letterCount; k++) {
            for (int soFar = 0; soFar < 256; soFar++) {
                const int from = soFar > 0 ? soFar + 1 : 0;
                const int to = std::min(countMax[k], soFar + 1 + (letterCount - depth) * maxInNumeral(k));
                firstRange[depth][k][soFar] = from > to ? impossible : numeralRange[from][to];
            }
        }
    }
}

// ---------------------------------------------------------------- lookup table for the last letters

// Every multiset of `lookedUp` numerals, keyed by the letters it supplies to the searched letters
struct Entry { uint32_t check; std::array<uint8_t, lookedUp> numerals; };

constexpr int filterBits = 24;
std::vector<uint64_t> filter; // one bit per hash prefix; small enough to stay in cache
std::vector<uint32_t> bucketStart;
std::vector<Entry> entries;
int bucketBits;

inline uint64_t hash (uint64_t a, uint64_t b) {
    uint64_t h = (a ^ (a >> 29)) * 0x9E3779B97F4A7C15ull + (b ^ (b >> 31)) * 0xC2B2AE3D27D4EB4Full;
    h ^= h >> 32;
    return h * 0xD6E8FEB86659FD93ull;
}

void prepareLookup () {
    // a sorted multiset can only be used if its i-th smallest numeral fits the i-th smallest maximum
    std::array<int, lookedUp> max;
    std::copy(countMax + searched, countMax + letterCount, max.begin());
    std::sort(max.begin(), max.end());

    std::vector<std::pair<uint64_t, std::array<uint8_t, lookedUp>>> all;
    std::array<uint8_t, lookedUp> numerals;

    const auto choose = [&] (auto&& self, int index, int from, const std::array<uint8_t, 16>& sum) -> void {
        if (index == lookedUp) {
            uint64_t halves[2];
            std::memcpy(halves, sum.data(), 16);
            all.push_back({ hash(halves[0], halves[1]), numerals });
            return;
        }
        for (int i = from; i <= max[index]; i++) {
            auto next = sum;
            for (int j = 0; j < searched; j++) { next[j] += signatures[i][j]; }
            numerals[index] = i;
            self(self, index + 1, i, next);
        }
    };
    choose(choose, 0, 0, {});

    bucketBits = 18;
    while (bucketBits < 24 && (size_t { 1 } << bucketBits) < all.size()) { bucketBits++; }

    filter.assign(size_t { 1 } << (filterBits - 6), 0);
    bucketStart.assign((size_t { 1 } << bucketBits) + 1, 0);
    for (const auto& [key, _] : all) {
        const auto bit = key >> (64 - filterBits);
        filter[bit >> 6] |= uint64_t { 1 } << (bit & 63);
        bucketStart[(key >> (64 - bucketBits)) + 1]++;
    }
    for (size_t i = 1; i < bucketStart.size(); i++) { bucketStart[i] += bucketStart[i - 1]; }

    entries.resize(all.size());
    auto position = bucketStart;
    for (const auto& [key, value] : all) {
        entries[position[key >> (64 - bucketBits)]++] = { static_cast<uint32_t>(key), value };
    }
}

// The hash only says "maybe": everything is checked again here, letter by letter
void checkEntry (const Entry& entry, Bytes solution, Bytes sum) {
    for (const auto numeral : entry.numerals) {
        for (int j = 0; j < letterCount; j++) { sum.at[j] += signatures[numeral][j]; }
    }

    for (int j = 0; j < searched; j++) {
        if (solution.at[j] != sum.at[j]) { return; }
    }

    // match the numerals to the remaining letters; a letter that is used needs one more, for itself
    std::array<bool, lookedUp> taken {};
    std::array<int, lookedUp> unusedLetters;
    int unusedCount = 0;

    for (int j = searched; j < letterCount; j++) {
        if (sum.at[j] == 0) {
            unusedLetters[unusedCount++] = j;
            continue;
        }

        int k = 0;
        while (k < lookedUp && (taken[k] || entry.numerals[k] != sum.at[j] + 1)) { k++; }
        if (k == lookedUp) { return; }
        taken[k] = true;
        solution.at[j] = sum.at[j] + 1;
    }

    // letters that are not used by anything else can only be missing or be there as dummy text ("one x")
    int ones = 0;
    for (int k = 0; k < lookedUp; k++) {
        if (taken[k]) { continue; }
        if (entry.numerals[k] > 1) { return; }
        ones += entry.numerals[k];
    }

    for (unsigned subset = 0; subset < (1u << unusedCount); subset++) {
        if (__builtin_popcount(subset) != ones) { continue; }
        for (int k = 0; k < unusedCount; k++) { solution.at[unusedLetters[k]] = (subset >> k) & 1; }
        outputComplete(solution.at);
    }
}

inline void lookup (Vec solution, Vec sum, Vec need) {
    constexpr auto low = [] (int bytes) { return bytes >= 8 ? ~uint64_t { 0 } : (uint64_t { 1 } << (8 * bytes)) - 1; };
    const uint64_t a = _mm256_extract_epi64(need, 0) & low(searched);
    const uint64_t b = _mm256_extract_epi64(need, 1) & low(std::max(searched - 8, 0));

    const auto key = hash(a, b);
    const auto bit = key >> (64 - filterBits);
    if (((filter[bit >> 6] >> (bit & 63)) & 1) == 0) { return; }

    const auto bucket = key >> (64 - bucketBits);
    for (auto i = bucketStart[bucket]; i < bucketStart[bucket + 1]; i++) {
        if (entries[i].check == static_cast<uint32_t>(key)) {
            checkEntry(entries[i], store(solution), store(sum));
        }
    }
}

// ---------------------------------------------------------------- search

struct Prefix { Vec solution, sum; int min, max; };

std::vector<Prefix> prefixes;

inline bool outside (Vec need, Vec max, Vec min, Vec mask) {
    const auto wrong = _mm256_or_si256(_mm256_subs_epu8(need, max), _mm256_subs_epu8(min, need));
    return !_mm256_testz_si256(wrong, mask);
}

// Adds up what each of the letters depth, depth + 1, ... can supply; unrolled at compile time
template<int depth, typename T>
[[gnu::always_inline]] inline void addRanges (Vec& max, Vec& min, const T& rangeOf) {
    max = min = _mm256_setzero_si256();
    [&]<int... k> (std::integer_sequence<int, k...>) {
        ((
            max = _mm256_adds_epu8(max, load(rangeOf(depth + k).max)),
            min = _mm256_adds_epu8(min, load(rangeOf(depth + k).min))
        ), ...);
    }(std::make_integer_sequence<int, letterCount - depth> {});
}

// Tries all counts between min and max for the letter at index `depth`.
// `depth` is a template parameter so that every level gets its own, fully unrolled, function.
template<int depth, bool collectPrefixes>
void search (Vec solution, Vec sum, int countFrom, int countTo) {
    for (int i = countFrom; i <= countTo; i++) {
        const auto nextSolution = _mm256_add_epi8(solution, load(promised[depth][i]));
        const auto nextSum = _mm256_add_epi8(sum, load(used[depth][i]));
        // if a letter is already used too many times this wraps around to a huge number and gets rejected
        const auto need = _mm256_sub_epi8(nextSolution, nextSum);

        if constexpr (depth + 1 == searched) {
            lookup(nextSolution, nextSum, need);
        } else {
            constexpr int next = depth + 1;
            const auto mask = load(fixed[next]);
            const auto soFar = store(nextSum);
            Vec max, min;

            addRanges<next>(max, min, [&] (int k) -> const Range& { return firstRange[next][k][soFar.at[k]]; });
            if (outside(need, max, min, mask)) { continue; }

            // what was just found narrows down the counts of the remaining letters, so do it once more
            const auto one = _mm256_set1_epi8(1);
            const auto atLeast = _mm256_adds_epu8(nextSum, min);
            const auto isZero = _mm256_cmpeq_epi8(atLeast, _mm256_setzero_si256());
            const auto last = _mm256_set1_epi8(static_cast<char>(numeralCount - 1));
            const auto from = store(_mm256_min_epu8(_mm256_adds_epu8(atLeast, _mm256_andnot_si256(isZero, one)), last));
            const auto to = store(_mm256_min_epu8(_mm256_adds_epu8(_mm256_adds_epu8(nextSum, max), one), last));

            addRanges<next>(max, min, [&] (int k) -> const Range& {
                return numeralRange[from.at[k]][std::min<int>(to.at[k], countMax[k])];
            });
            if (outside(need, max, min, mask)) { continue; }

            const int lowest = soFar.at[next] + store(min).at[next];
            const int nextFrom = lowest > 0 ? lowest + 1 : 0;
            const int nextTo = std::min(countMax[next], soFar.at[next] + store(max).at[next] + 1);

            if constexpr (collectPrefixes && next == splitDepth) {
                prefixes.push_back({ nextSolution, nextSum, nextFrom, nextTo });
            } else {
                search<next, collectPrefixes>(nextSolution, nextSum, nextFrom, nextTo);
            }
        }
    }
}

void run (const std::array<int, letterCount>& start) {
    prepareTables(start);
    prepareLookup();

    Bytes sum {};
    for (int j = 0; j < letterCount; j++) { sum.at[j] = start[j]; }
    for (int e = 0; e < totals; e++) {
        for (int j = 0; j < searched - e; j++) { sum.at[letterCount + e] += start[j]; }
    }

    prefixes.clear();
    search<0, true>(_mm256_setzero_si256(), load(sum), start[0] > 0 ? start[0] + 1 : 0, countMax[0]);

    std::atomic<size_t> prefixIndex { 0 };

    const auto pick = [&] {
        while (true) {
            const auto index = prefixIndex.fetch_add(1);
            if (index >= prefixes.size()) { return; }
            const auto& prefix = prefixes[index];
            search<splitDepth, false>(prefix.solution, prefix.sum, prefix.min, prefix.max);
        }
    };

    std::vector<std::thread> threads;
    for (int i = 1; i < threadCount; i++) { threads.emplace_back(pick); }
    pick();
    for (auto& thread : threads) { thread.join(); }
}

int main () {
    for (size_t i = 0; i < starts.size(); i++) {
        if (starts.size() > 1) { std::cout << "start " << i << std::endl; }
        run(starts[i]);
    }

    std::cout << "search complete: " << solutionCount << " solutions in " << elapsed() << " seconds" << std::endl;
}
