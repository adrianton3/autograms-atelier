// Finds ALL reflexicons in languages where the ending depends on the letter: "kaksi a:ta" but "kaksi n:ää".
//
// This works like static/template-fast.cpp (see the explanation there) but it is a separate program, so that
// languages with a single ending do not pay for this. What is different:
//   1. letters are of a few kinds, one for each ending. What an entry supplies depends on its count and on the kind
//      of its letter, so there is a table for each kind. The kind of a letter is known at compile time.
//   2. the lookup table also has to know how many of its letters have which ending
//   3. there are no intros
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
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
// ^ letterCount, numeralCount, kindCount, lookedUp, provenUntil, threadCount, kindOf[letter],
//   numeralLetters[numeral][letter], endingLetters[kind][letter], printOrder[],
//   letterNames[letter], numeralNames[numeral], endingNames[kind]

// Only counts from 2 on have an ending; `letter` is the one that is supplied
constexpr int supplyOf (int kind, int numeral, int letter) {
    return numeralLetters[numeral][letter] + (numeral > 1 ? endingLetters[kind][letter] : 0);
}

constexpr int searched = letterCount - lookedUp;
constexpr int splitDepth = std::min(4, searched - 1); // prefixes of this length are handed out to threads
constexpr int lanes = 32;

static_assert(splitDepth >= 1 && searched <= 16 && letterCount < lanes - 1);

// Spare lanes hold totals: lane letterCount + e tracks the sum of the first searched - e letters.
// This catches branches where every letter looks fine on its own but numerals are not long enough for all.
constexpr int totals = std::min(lanes - letterCount - 1, searched - 1);

// The last lane holds the balance, plus an offset for every letter to keep it positive
constexpr int balanceLane = lanes - 1;

constexpr int rawBalanceOf (int kind, int numeral) {
    int balance = numeral - (numeral > 0);
    for (int j = 0; j < letterCount; j++) { balance -= supplyOf(kind, numeral, j); }
    return balance;
}

constexpr int balanceOffset = [] {
    int lowest = 0;
    for (int kind = 0; kind < kindCount; kind++) {
        for (int i = 0; i < numeralCount; i++) { lowest = std::min(lowest, rawBalanceOf(kind, i)); }
    }
    return -lowest;
}();

constexpr auto balances = [] {
    std::array<std::array<int, numeralCount>, kindCount> balances {};
    for (int kind = 0; kind < kindCount; kind++) {
        for (int i = 0; i < numeralCount; i++) { balances[kind][i] = rawBalanceOf(kind, i) + balanceOffset; }
    }
    return balances;
}();

// What all balances have to add up to
constexpr int balanceTotal = letterCount * balanceOffset;

static_assert([] {
    int highest = 0;
    for (const auto& row : balances) { highest = std::max(highest, *std::max_element(row.begin(), row.end())); }
    return balanceTotal + highest < 256; // going over the total is noticed before it wraps around
}());

constexpr int maxInNumeral (int letter) {
    int max = 0;
    for (int kind = 0; kind < kindCount; kind++) {
        for (int i = 0; i < numeralCount; i++) { max = std::max(max, supplyOf(kind, i, letter)); }
    }
    return max;
}

static_assert([] {
    for (int j = 0; j < letterCount; j++) {
        if (1 + letterCount * maxInNumeral(j) >= 250) { return false; }
    }
    return numeralCount <= 128;
}());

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

    std::scoped_lock lock { outputMutex };
    solutionCount++;
    const char* separator = "";
    for (const int j : printOrder) {
        const int count = solution[j];
        if (count == 0) { continue; }
        std::cout << separator << numeralNames[count] << " " << letterNames[j] << (count > 1 ? endingNames[kindOf[j]] : "");
        separator = ", ";
    }
    std::cout << std::endl;
}

// ---------------------------------------------------------------- limits

// The counts that every letter can have: everything between min and max, and also 0 if `zero` is 255
struct Limits { Bytes min, max, zero; };

Limits startLimits;
bool smallCounts = false; // true if the number of letters that are supplied always fits in 64 bits

constexpr int supplyMax = [] {
    int max = 0;
    for (int j = 0; j < letterCount; j++) { max = std::max(max, maxInNumeral(j)); }
    return max;
}();

// Narrows down the limits of the letters that are not chosen yet, those from `depth` on. For one letter at a
// time it goes through everything that the remaining numerals can supply of that letter while also getting the
// balance right. Returns false if there are no solutions.
template<typename Word>
bool proveWith (int depth, const Bytes& solution, const Bytes& sum, Limits& limits, int passesMax) {
    const int balanceLeft = solution.at[balanceLane] - sum.at[balanceLane];
    Word ways[256], nextWays[256]; // bit q of ways[b]: numerals with a balance of b can supply q letters

    for (int pass = 0; pass < passesMax; pass++) {
        bool changed = false;

        for (int k = depth; k < letterCount; k++) {
            if (sum.at[k] == 0) { continue; }
            limits.zero.at[k] = 0;
            limits.min.at[k] = std::max<int>(limits.min.at[k], sum.at[k] + 1);
        }

        for (unsigned j = 0; j < letterCount; j++) {
            std::fill_n(ways, balanceLeft + 1, Word { 0 });
            ways[0] = 1;

            for (int k = depth; k < letterCount; k++) {
                if (k == static_cast<int>(j)) { continue; }

                // many numerals have the same effect, so put them together first
                uint64_t found[supplyMax + 1][4] {}; // found[supply]: set of balances
                const auto add = [&] (int i) {
                    const int balance = balances[kindOf[k]][i];
                    found[supplyOf(kindOf[k], i, j)][balance >> 6] |= uint64_t { 1 } << (balance & 63);
                };
                if (limits.zero.at[k]) { add(0); }
                for (int i = limits.min.at[k]; i <= limits.max.at[k]; i++) { add(i); }

                std::fill_n(nextWays, balanceLeft + 1, Word { 0 });
                for (int supply = 0; supply <= supplyMax; supply++) {
                    for (int part = 0; part < 4; part++) {
                        for (auto bits = found[supply][part]; bits; bits &= bits - 1) {
                            const int balance = part * 64 + __builtin_ctzll(bits);
                            for (int b = 0; b + balance <= balanceLeft; b++) { nextWays[b + balance] |= ways[b] << supply; }
                        }
                    }
                }
                std::copy_n(nextWays, balanceLeft + 1, ways);
            }

            if (j < static_cast<unsigned>(depth)) {
                if (!(ways[balanceLeft] >> (solution.at[j] - sum.at[j]) & 1)) { return false; }
                continue;
            }

            const auto isPossible = [&] (int i) {
                const int balance = balances[kindOf[j]][i];
                const int need = i - (i > 0) - supplyOf(kindOf[j], i, j) - sum.at[j];
                return need >= 0 && balance <= balanceLeft && (ways[balanceLeft - balance] >> need & 1);
            };

            const bool zero = limits.zero.at[j] && isPossible(0);
            int min = limits.min.at[j], max = limits.max.at[j];
            while (min <= max && !isPossible(min)) { min++; }
            while (min <= max && !isPossible(max)) { max--; }
            if (min > max) {
                if (!zero) { return false; }
                min = 1;
                max = 0;
            }

            changed |= min != limits.min.at[j] || max != limits.max.at[j] || zero != (limits.zero.at[j] > 0);
            limits.min.at[j] = min;
            limits.max.at[j] = max;
            limits.zero.at[j] = zero ? 255 : 0;
        }

        if (!changed) { break; }
    }

    return true;
}

bool prove (int depth, const Bytes& solution, const Bytes& sum, Limits& limits, int passesMax) {
    return smallCounts
        ? proveWith<uint64_t>(depth, solution, sum, limits, passesMax)
        : proveWith<unsigned __int128>(depth, solution, sum, limits, passesMax);
}

// ---------------------------------------------------------------- tables for the bounds

struct Range { Bytes max, min; }; // most / fewest letters that a numeral from some range can supply

Bytes used[searched][numeralCount];     // letters used up by writing "<count> <letter>:<ending>"
Bytes promised[searched][numeralCount]; // ... and the count promised by it
Bytes fixed[searched + 1];              // which lanes are settled at a given depth
Bytes exact[searched + 1];              // same, without the ones that may wrap around
Bytes supplyMost[searched + 1];         // how many of each letter could be supplied by numerals of any size

Range numeralRange[kindCount][numeralCount][numeralCount]; // [kind][from][to]
uint8_t highestFor[kindCount][256];                        // highest numeral with at most this balance

void prepareTables () {
    std::array<std::array<Bytes, numeralCount>, kindCount> supply {};
    for (int kind = 0; kind < kindCount; kind++) {
        for (int i = 0; i < numeralCount; i++) {
            auto& [at] = supply[kind][i];
            for (int j = 0; j < letterCount; j++) { at[j] = supplyOf(kind, i, j); }
            for (int e = 0; e < totals; e++) {
                for (int j = 0; j < searched - e; j++) { at[letterCount + e] += at[j]; }
            }
            at[balanceLane] = balances[kind][i];
        }
    }

    for (int depth = 0; depth < searched; depth++) {
        for (int i = 0; i < numeralCount; i++) {
            const int itself = i > 0;
            used[depth][i] = supply[kindOf[depth]][i];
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
        impossible.min.at[j] = j < letterCount || j == balanceLane ? 255 : 0;
    }

    for (int kind = 0; kind < kindCount; kind++) {
        for (int from = 0; from < numeralCount; from++) {
            Range range = impossible;
            for (int to = 0; to < numeralCount; to++) {
                if (to >= from) {
                    for (int j = 0; j < lanes; j++) {
                        range.max.at[j] = std::max(range.max.at[j], supply[kind][to].at[j]);
                        range.min.at[j] = std::min(range.min.at[j], supply[kind][to].at[j]);
                    }
                }
                numeralRange[kind][from][to] = range;
            }
        }

        for (int balance = 0; balance < 256; balance++) {
            highestFor[kind][balance] = 0;
            for (int i = 0; i < numeralCount; i++) {
                if (balances[kind][i] <= balance) { highestFor[kind][balance] = i; }
            }
        }
    }

    for (int depth = 0; depth <= searched; depth++) {
        exact[depth] = {};
        for (int j = 0; j < depth; j++) { exact[depth].at[j] = 255; }
        exact[depth].at[balanceLane] = 255;

        fixed[depth] = exact[depth];
        for (int e = 0; e < totals; e++) {
            if (depth >= searched - e) { fixed[depth].at[letterCount + e] = 255; }
        }

        supplyMost[depth] = {};
        for (int j = 0; j < letterCount; j++) { supplyMost[depth].at[j] = (letterCount - depth) * maxInNumeral(j); }
    }
}

// ---------------------------------------------------------------- lookup table for the last letters

// Every multiset of `lookedUp` numerals together with how many of them have which ending, keyed by the balance
// and the letters that all of this supplies to the searched letters. Which letter gets which numeral is left open.
using Numerals = std::array<uint8_t, lookedUp>;
using Endings = std::array<uint8_t, kindCount>;
struct Entry { uint32_t check; Numerals numerals; Endings endings; };

// How many of the letters that are looked up are of each kind
constexpr Endings endingsMax = [] {
    Endings max {};
    for (int j = searched; j < letterCount; j++) { max[kindOf[j]]++; }
    return max;
}();

constexpr auto endingLengths = [] {
    std::array<int, kindCount> lengths {};
    for (int kind = 0; kind < kindCount; kind++) {
        for (const auto count : endingLetters[kind]) { lengths[kind] += count; }
    }
    return lengths;
}();

std::vector<uint64_t> filter; // one bit per hash prefix; small enough to stay in cache
std::vector<uint32_t> bucketStart;
std::vector<Entry> entries;
int filterBits, bucketBits;

inline uint64_t hash (uint64_t a, uint64_t b, uint64_t balance) {
    uint64_t h = (a ^ (a >> 29)) * 0x9E3779B97F4A7C15ull + (b ^ (b >> 31)) * 0xC2B2AE3D27D4EB4Full;
    h += balance * 0x165667B19E3779F9ull;
    h ^= h >> 32;
    return h * 0xD6E8FEB86659FD93ull;
}

// Calls callback(key, numerals, endings) for all entries
template<typename T>
void forEachEntry (const T& callback) {
    // a sorted multiset can only be used if its i-th smallest numeral fits the i-th smallest maximum
    std::array<int, lookedUp> max;
    std::copy(startLimits.max.at + searched, startLimits.max.at + letterCount, max.begin());
    std::sort(max.begin(), max.end());

    using Supplied = std::array<uint8_t, 16>;
    Numerals numerals;
    Endings endings;

    // hands out the endings for the `left` numerals that need one
    const auto chooseEndings = [&] (auto&& self, int kind, int left, int balance, const Supplied& sum) -> void {
        if (kind == kindCount) {
            if (left > 0 || balance < 0 || balance > balanceTotal) { return; }
            uint64_t halves[2];
            std::memcpy(halves, sum.data(), 16);
            callback(hash(halves[0], halves[1], balance), numerals, endings);
            return;
        }
        auto next = sum;
        for (int count = 0; count <= std::min<int>(left, endingsMax[kind]); count++) {
            endings[kind] = count;
            self(self, kind + 1, left - count, balance - count * endingLengths[kind], next);
            for (int j = 0; j < searched; j++) { next[j] += endingLetters[kind][j]; }
        }
    };

    // balances do not include the endings yet, so they can still become lower
    constexpr int balanceMax = balanceTotal + lookedUp * *std::max_element(endingLengths.begin(), endingLengths.end());

    const auto chooseNumerals = [&] (auto&& self, int index, int from, int balance, const Supplied& sum) -> void {
        if (index == lookedUp) {
            const int left = std::count_if(numerals.begin(), numerals.end(), [] (int numeral) { return numeral > 1; });
            chooseEndings(chooseEndings, 0, left, balance, sum);
            return;
        }
        for (int i = from; i <= max[index]; i++) {
            const int nextBalance = balance + balances[0][i] + (i > 1 ? endingLengths[0] : 0);
            if (nextBalance > balanceMax) { continue; }
            auto next = sum;
            for (int j = 0; j < searched; j++) { next[j] += numeralLetters[i][j]; }
            numerals[index] = i;
            self(self, index + 1, i, nextBalance, next);
        }
    };
    chooseNumerals(chooseNumerals, 0, 0, 0, {});
}

void prepareLookup () {
    size_t count = 0;
    forEachEntry([&] (uint64_t, const auto&, const auto&) { count++; });

    const int countBits = std::bit_width(count);
    filterBits = std::clamp(countBits + 3, 24, 28);
    bucketBits = std::clamp(countBits, 18, 24);

    filter.assign(size_t { 1 } << (filterBits - 6), 0);
    bucketStart.assign((size_t { 1 } << bucketBits) + 1, 0);
    forEachEntry([&] (uint64_t key, const auto&, const auto&) {
        const auto bit = key >> (64 - filterBits);
        filter[bit >> 6] |= uint64_t { 1 } << (bit & 63);
        bucketStart[(key >> (64 - bucketBits)) + 1]++;
    });
    for (size_t i = 1; i < bucketStart.size(); i++) { bucketStart[i] += bucketStart[i - 1]; }

    entries.resize(count);
    auto position = bucketStart;
    forEachEntry([&] (uint64_t key, const auto& numerals, const auto& endings) {
        entries[position[key >> (64 - bucketBits)]++] = { static_cast<uint32_t>(key), numerals, endings };
    });
}

// The hash only says "maybe": everything is checked again here, letter by letter
void checkEntry (const Entry& entry, Bytes solution, Bytes sum) {
    for (int j = 0; j < letterCount; j++) {
        for (const auto numeral : entry.numerals) { sum.at[j] += numeralLetters[numeral][j]; }
        for (int kind = 0; kind < kindCount; kind++) { sum.at[j] += entry.endings[kind] * endingLetters[kind][j]; }
    }

    for (int j = 0; j < searched; j++) {
        if (solution.at[j] != sum.at[j]) { return; }
    }

    // match the numerals to the remaining letters; a letter that is used needs one more, for itself
    std::array<bool, lookedUp> taken {};
    std::array<int, lookedUp> unusedLetters;
    int unusedCount = 0;
    Endings endings {};

    for (int j = searched; j < letterCount; j++) {
        if (sum.at[j] == 0) {
            unusedLetters[unusedCount++] = j;
            continue;
        }

        int k = 0;
        while (k < lookedUp && (taken[k] || entry.numerals[k] != sum.at[j] + 1)) { k++; }
        if (k == lookedUp) { return; }
        taken[k] = true;
        endings[kindOf[j]]++;
        solution.at[j] = sum.at[j] + 1;
    }

    if (endings != entry.endings) { return; }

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

inline uint64_t getKey (Vec need) {
    constexpr auto low = [] (int bytes) { return bytes >= 8 ? ~uint64_t { 0 } : (uint64_t { 1 } << (8 * bytes)) - 1; };
    const uint64_t a = _mm256_extract_epi64(need, 0) & low(searched);
    const uint64_t b = _mm256_extract_epi64(need, 1) & low(std::max(searched - 8, 0));
    return hash(a, b, static_cast<uint64_t>(_mm256_extract_epi64(need, 3)) >> 56);
}

static_assert(balanceLane == 31);

inline void lookup (Vec solution, Vec sum, uint64_t key) {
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

struct Prefix { Vec solution, sum; Limits limits; };

std::vector<Prefix> prefixes;

inline bool outside (Vec need, Vec max, Vec min, Vec mask) {
    const auto wrong = _mm256_or_si256(_mm256_subs_epu8(need, max), _mm256_subs_epu8(min, need));
    return !_mm256_testz_si256(wrong, mask);
}

// Adds up what each of the letters depth, depth + 1, ... can supply; unrolled at compile time
template<int depth>
[[gnu::always_inline]] inline void addRanges (Vec& max, Vec& min, const Bytes& from, const Bytes& to) {
    max = min = _mm256_setzero_si256();
    [&]<int... k> (std::integer_sequence<int, k...>) {
        ((
            max = _mm256_adds_epu8(max, load(numeralRange[kindOf[depth + k]][from.at[depth + k]][to.at[depth + k]].max)),
            min = _mm256_adds_epu8(min, load(numeralRange[kindOf[depth + k]][from.at[depth + k]][to.at[depth + k]].min))
        ), ...);
    }(std::make_integer_sequence<int, letterCount - depth> {});
}

// Checks if the letters from `depth` on can still supply what is needed and narrows down their limits
template<int depth>
[[gnu::always_inline]] inline bool narrow (Vec solution, Vec sum, Limits& limits) {
    // a letter that is used too many times can never be made up for
    if (!_mm256_testz_si256(_mm256_subs_epu8(sum, solution), load(exact[depth]))) { return false; }

    const auto one = _mm256_set1_epi8(1);
    const auto last = _mm256_set1_epi8(static_cast<char>(numeralCount - 1));
    const auto need = _mm256_sub_epi8(solution, sum);
    const auto mask = load(fixed[depth]);

    auto lowest = load(limits.min), highest = load(limits.max), zero = load(limits.zero);

    // a letter that is used needs one more, for itself
    const auto tighten = [&] (Vec max, Vec min) {
        const auto atLeast = _mm256_adds_epu8(sum, min);
        zero = _mm256_and_si256(zero, _mm256_cmpeq_epi8(atLeast, _mm256_setzero_si256()));
        lowest = _mm256_max_epu8(lowest, _mm256_adds_epu8(atLeast, one));
        highest = _mm256_min_epu8(highest, _mm256_adds_epu8(_mm256_adds_epu8(sum, max), one));
    };

    tighten(load(supplyMost[depth]), _mm256_setzero_si256());

    // what is found in the first round narrows down the counts of the other letters, so do it once more
    for (int round = 0; round < 2; round++) {
        const auto from = store(_mm256_min_epu8(_mm256_andnot_si256(zero, lowest), last));
        auto to = store(highest);
        Vec max, min;

        addRanges<depth>(max, min, from, to);
        if (outside(need, max, min, mask)) { return false; }
        tighten(max, min);

        if (round == 0) {
            // the others need at least the lowest balance they can have, which leaves this much for each letter
            const int spare = _mm256_extract_epi8(need, balanceLane) - _mm256_extract_epi8(min, balanceLane);
            for (int k = depth; k < letterCount; k++) {
                const int own = numeralRange[kindOf[k]][from.at[k]][to.at[k]].min.at[balanceLane];
                to.at[k] = highestFor[kindOf[k]][std::min(255, spare + own)];
            }
            highest = _mm256_min_epu8(highest, load(to));
        }
    }

    limits = { store(lowest), store(highest), store(zero) };
    return true;
}

// Tries all counts for the letter at index `depth`.
// `depth` is a template parameter so that every level gets its own, fully unrolled, function.
template<int depth, bool collectPrefixes>
void search (Vec solution, Vec sum, const Limits& limits) {
    const int countMin = limits.min.at[depth], countMax = limits.max.at[depth];
    const int countFrom = limits.zero.at[depth] ? 0 : countMin;

    if constexpr (depth + 1 == searched) {
        // memory is slow, so ask for everything first and only then look at it
        uint64_t keys[numeralCount];
        for (int i = countFrom; i <= countMax; i = std::max(i + 1, countMin)) {
            const auto nextSolution = _mm256_add_epi8(solution, load(promised[depth][i]));
            const auto nextSum = _mm256_add_epi8(sum, load(used[depth][i]));
            keys[i] = getKey(_mm256_sub_epi8(nextSolution, nextSum));
            __builtin_prefetch(&filter[keys[i] >> (64 - filterBits) >> 6]);
        }
        for (int i = countFrom; i <= countMax; i = std::max(i + 1, countMin)) {
            const auto nextSolution = _mm256_add_epi8(solution, load(promised[depth][i]));
            const auto nextSum = _mm256_add_epi8(sum, load(used[depth][i]));
            lookup(nextSolution, nextSum, keys[i]);
        }
    } else {
        constexpr int next = depth + 1;

        for (int i = countFrom; i <= countMax; i = std::max(i + 1, countMin)) {
            const auto nextSolution = _mm256_add_epi8(solution, load(promised[depth][i]));
            const auto nextSum = _mm256_add_epi8(sum, load(used[depth][i]));
            auto nextLimits = limits;

            if (!narrow<next>(nextSolution, nextSum, nextLimits)) { continue; }

            if constexpr (collectPrefixes && next == splitDepth) {
                prefixes.push_back({ nextSolution, nextSum, nextLimits });
            } else {
                if constexpr (next > splitDepth && next <= provenUntil) {
                    if (!prove(next, store(nextSolution), store(nextSum), nextLimits, 3)) { continue; }
                }
                search<next, collectPrefixes>(nextSolution, nextSum, nextLimits);
            }
        }
    }
}

void run () {
    Bytes solution {}, sum {};
    solution.at[balanceLane] = balanceTotal;

    startLimits = {};
    for (int j = 0; j < letterCount; j++) {
        startLimits.min.at[j] = 1;
        startLimits.max.at[j] = numeralCount - 1;
        startLimits.zero.at[j] = 255;
    }
    smallCounts = false;
    if (!prove(0, solution, sum, startLimits, 100)) { return; }
    smallCounts = std::all_of(startLimits.max.at, startLimits.max.at + letterCount, [] (auto max) { return max <= 64; });

    prepareTables();
    prepareLookup();

    prefixes.clear();
    search<0, true>(load(solution), load(sum), startLimits);

    std::atomic<size_t> prefixIndex { 0 };

    const auto pick = [&] {
        while (true) {
            const auto index = prefixIndex.fetch_add(1);
            if (index >= prefixes.size()) { return; }
            auto& prefix = prefixes[index];
            if (splitDepth <= provenUntil) {
                if (!prove(splitDepth, store(prefix.solution), store(prefix.sum), prefix.limits, 3)) { continue; }
            }
            search<splitDepth, false>(prefix.solution, prefix.sum, prefix.limits);
        }
    };

    std::vector<std::thread> threads;
    for (int i = 1; i < threadCount; i++) { threads.emplace_back(pick); }
    pick();
    for (auto& thread : threads) { thread.join(); }
}

int main () {
    run();

    const int highest = *std::max_element(startLimits.max.at, startLimits.max.at + letterCount);
    std::cout << "proven: no count can be higher than " << highest << std::endl;
    if (highest == numeralCount - 1) { std::cout << "that is the last numeral, so there might be more!" << std::endl; }
    std::cout << "search complete: " << solutionCount << " solutions in " << elapsed() << " seconds" << std::endl;
}
