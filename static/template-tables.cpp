// Finds ALL solutions, like template-fast.cpp, but dead ends are looked up instead of computed.
//
// Letter counts are fixed one at a time, depth first. After a few of them are chosen we know how many of
// each of those letters the remaining numerals still have to supply. For every depth there is a table with
// all the combinations that the remaining numerals are able to supply. Anything else is a dead end.
//
//   1. narrow down the counts that each letter can have (`Ranges`); this only drops counts that are proven
//      to be impossible, by trying to complete them with a small search that uses simple bounds
//   2. list what the letters depth, depth + 1, ... can supply to the ones before them and keep only one bit
//      for each combination, at a position given by a hash
//   3. search; the hash is a sum of (count * multiplier) so trying a count takes an addition and a bit test
//
// Different combinations can end up on the same bit. This only lets some dead ends through for one more
// step; every solution is counted again, letter by letter, before it is printed.
//
// Usage: tables.out                  finds all solutions
//        tables.out tune [seconds]   looks for a better order of the letters and prints it
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string_view>
#include <thread>
#include <vector>

#include <immintrin.h>

#ifndef __AVX2__
#error "This needs a CPU with AVX2; compile with -march=native"
#endif

/*$data*/
// ^ letterCount, numeralCount, threadCount, letterNames[letter], outputIndex[letter],
//   signatures[numeral][letter], starts[start][letter]; letters are in the order in which they are searched

constexpr int lanes = 32;

static_assert(letterCount >= 2 && letterCount <= 31);

constexpr int maxInNumeral (int letter) {
    int max = 0;
    for (const auto& signature : signatures) { max = std::max<int>(max, signature[letter]); }
    return max;
}

constexpr bool countsFit () {
    for (int j = 0; j < letterCount; j++) {
        for (const auto& start : starts) {
            if (start[j] + 1 + letterCount * maxInNumeral(j) >= 250) { return false; }
        }
    }
    return numeralCount <= 128;
}

static_assert(countsFit());

using Vec = __m256i;
using Counts = std::array<uint8_t, letterCount>;
using Order = std::array<uint8_t, letterCount>;

struct alignas(32) Bytes { uint8_t at[lanes]; };

inline Vec load (const Bytes& bytes) { return _mm256_load_si256(reinterpret_cast<const Vec*>(bytes.at)); }
inline Bytes store (Vec vec) { Bytes bytes; _mm256_store_si256(reinterpret_cast<Vec*>(bytes.at), vec); return bytes; }

const auto startTime = std::chrono::steady_clock::now();

double elapsed () {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
}

// Calls callback(index) for all indices, on all threads
template<typename T>
void parallel (size_t count, int threads, const T& callback) {
    std::atomic<size_t> next { 0 };
    const auto work = [&] { for (size_t i; (i = next++) < count;) { callback(i); } };

    std::vector<std::thread> others;
    for (int i = 1; i < threads && i < static_cast<int>(count); i++) { others.emplace_back(work); }
    work();
    for (auto& other : others) { other.join(); }
}

// ---------------------------------------------------------------- 1. ranges

// The counts that a letter can have: everything between min and max, and also 0 if `zero` is set
struct Range { int min, max; bool zero; };
using Ranges = std::array<Range, letterCount>;

// Most and fewest letters supplied by any of the numerals between `from` and `to`
struct Supply { Bytes max, min; };
Supply supplies[numeralCount][numeralCount];
Bytes supplyOf[numeralCount];

void prepareSupplies () {
    for (int from = 0; from < numeralCount; from++) {
        for (int j = 0; j < letterCount; j++) { supplyOf[from].at[j] = signatures[from][j]; }

        Supply supply = { supplyOf[from], supplyOf[from] };
        for (int to = from; to < numeralCount; to++) {
            for (int j = 0; j < letterCount; j++) {
                supply.max.at[j] = std::max(supply.max.at[j], signatures[to][j]);
                supply.min.at[j] = std::min(supply.min.at[j], signatures[to][j]);
            }
            supplies[from][to] = supply;
        }
    }
}

struct State {
    Bytes promised {}; // the chosen counts, without the letter that follows after the numeral
    Bytes used {};     // how many times each letter was used so far
    uint32_t chosen = 0;

    void choose (int letter, int count) {
        promised.at[letter] = count - (count > 0);
        chosen |= 1u << letter;
        _mm256_store_si256(reinterpret_cast<Vec*>(used.at), _mm256_add_epi8(load(used), load(supplyOf[count])));
    }
};

// Narrows down the ranges of the letters that are not chosen yet.
// Returns false if there is no way to choose them so that everything adds up.
bool narrow (const State& state, Ranges& ranges, int passes) {
    for (int k = 0; k < letterCount; k++) {
        if (state.chosen >> k & 1) { continue; }
        if (state.used.at[k] > 0) {
            ranges[k].zero = false;
            ranges[k].min = std::max(ranges[k].min, state.used.at[k] + 1);
        }
        if (ranges[k].min > ranges[k].max && !ranges[k].zero) { return false; }
    }

    for (int pass = 0; pass < passes; pass++) {
        Vec maxVec = load(state.used), minVec = maxVec;
        for (int k = 0; k < letterCount; k++) {
            if (state.chosen >> k & 1) { continue; }
            const auto& [min, max, zero] = ranges[k];
            const auto& supply = min > max ? supplies[0][0] : supplies[min][max];
            maxVec = _mm256_adds_epu8(maxVec, load(supply.max));
            if (!zero) { minVec = _mm256_adds_epu8(minVec, load(supply.min)); }
        }

        const auto max = store(maxVec), min = store(minVec);
        bool changed = false;

        for (int k = 0; k < letterCount; k++) {
            if (state.chosen >> k & 1) {
                if (state.promised.at[k] < min.at[k] || state.promised.at[k] > max.at[k]) { return false; }
                continue;
            }

            auto& range = ranges[k];
            if (min.at[k] > 0) {
                changed |= range.zero || range.min < min.at[k] + 1;
                range.zero = false;
                range.min = std::max(range.min, min.at[k] + 1);
            }
            if (range.max > max.at[k] + 1) {
                changed = true;
                range.max = max.at[k] + 1;
            }
            if (range.min > range.max && !range.zero) { return false; }
        }

        if (!changed) { break; }
    }

    return true;
}

// Looks for any way to complete `state`. Gives up when out of budget, in which case there might be one.
bool mightComplete (const State& state, Ranges ranges, int& budget) {
    if (--budget < 0) { return true; }
    if (!narrow(state, ranges, 4)) { return false; }

    int letter = -1, best = 1000;
    for (int k = 0; k < letterCount; k++) {
        if (state.chosen >> k & 1) { continue; }
        const int size = std::max(ranges[k].max - ranges[k].min + 1, 0) + ranges[k].zero;
        if (size < best) { best = size; letter = k; }
    }
    if (letter < 0) { return true; }

    const auto attempt = [&] (int count) {
        auto next = state;
        next.choose(letter, count);
        return mightComplete(next, ranges, budget);
    };

    if (ranges[letter].zero && attempt(0)) { return true; }
    for (int count = ranges[letter].min; count <= ranges[letter].max; count++) {
        if (attempt(count)) { return true; }
    }
    return false;
}

State getInitial (const std::array<int, letterCount>& start) {
    State state;
    for (int j = 0; j < letterCount; j++) { state.used.at[j] = start[j]; }
    return state;
}

// Returns false if there are no solutions at all
bool getRanges (const std::array<int, letterCount>& start, Ranges& ranges, int budget, int threads) {
    const auto initial = getInitial(start);

    for (auto& range : ranges) { range = { 1, numeralCount - 1, true }; }
    if (!narrow(initial, ranges, 100)) { return false; }

    const auto possible = [&] (int letter, Range range) {
        auto attempt = ranges;
        attempt[letter] = range;
        int left = budget;
        return mightComplete(initial, attempt, left);
    };

    for (int round = 0; round < 2; round++) {
        auto improved = ranges;
        parallel(letterCount, threads, [&] (int k) {
            auto& range = improved[k];
            if (range.zero && !possible(k, { 1, 0, true })) { range.zero = false; }

            // binary search for the smallest `max` such that everything above it is impossible
            for (int from = range.min - 1, to = range.max; from < to;) {
                const int middle = (from + to) / 2;
                if (possible(k, { middle + 1, range.max, false })) { from = middle + 1; } else { to = range.max = middle; }
            }
            for (int from = range.min, to = range.max + 1; from < to;) {
                const int middle = (from + to) / 2;
                if (possible(k, { range.min, middle, false })) { to = middle; } else { from = range.min = middle + 1; }
            }
        });

        ranges = improved;
        if (!narrow(initial, ranges, 100)) { return false; }
    }

    return true;
}

// ---------------------------------------------------------------- 2. tables

// A combination: how many of each letter, all in one number. They can be added up like any other numbers
// because every letter has enough bits for the most that all numerals can supply together.
using Packed = unsigned __int128;

constexpr auto shifts = [] {
    std::array<int, letterCount + 1> shifts {};
    for (int j = 0; j < letterCount; j++) {
        shifts[j + 1] = shifts[j] + std::bit_width(static_cast<unsigned>(letterCount * maxInNumeral(j)));
    }
    return shifts;
}();

static_assert(shifts[letterCount] < 128, "combinations do not fit in 128 bits");

constexpr Packed pack (int letter, unsigned count) { return Packed { count } << shifts[letter]; }
constexpr unsigned countMask (int letter) { return (1u << (shifts[letter + 1] - shifts[letter])) - 1; }
constexpr unsigned unpack (Packed combination, int letter) {
    return static_cast<unsigned>(combination >> shifts[letter]) & countMask(letter);
}

// The hash of a sum is the sum of the hashes. The search only uses the lower half of it.
struct Hash {
    std::array<uint64_t, letterCount> multipliers;

    Hash () {
        std::mt19937_64 random { 1983 };
        for (auto& multiplier : multipliers) { multiplier = random() | 1; }
    }

    uint64_t operator() (Packed combination) const {
        uint64_t hash = 0;
        for (int j = 0; j < letterCount; j++) { hash += multipliers[j] * unpack(combination, j); }
        return hash;
    }
};

const Hash getHash;

// Set of combinations; a combination is never all ones so that is what empty slots are filled with
class PackedSet {
    static constexpr Packed empty = ~Packed { 0 };
    std::vector<Packed> slots;
    size_t count = 0;

    // the highest bits tell which thread a combination belongs to, so these are the ones after them
    size_t getSlot (uint64_t hash) const { return (hash >> 16) & (slots.size() - 1); }

    void grow () {
        std::vector<Packed> old(slots.size() * 2, empty);
        old.swap(slots);
        count = 0;
        for (const auto value : old) { if (value != empty) { add(value, getHash(value)); } }
    }

public:
    PackedSet (size_t expected) : slots(std::bit_ceil(std::max<size_t>(expected * 2, 1024)), empty) {}

    void add (Packed value, uint64_t hash) {
        auto slot = getSlot(hash);
        while (slots[slot] != empty) {
            if (slots[slot] == value) { return; }
            slot = (slot + 1) & (slots.size() - 1);
        }
        slots[slot] = value;
        if (++count * 2 > slots.size()) { grow(); }
    }

    std::vector<Packed> getAll () const {
        std::vector<Packed> all;
        all.reserve(count);
        for (const auto value : slots) { if (value != empty) { all.push_back(value); } }
        return all;
    }
};

// Combinations are split in parts, by their hash, so that every thread can work on its own part
using Parts = std::vector<std::vector<Packed>>;

inline size_t getPart (uint64_t hash, size_t count) { return (hash >> 48) * count >> 16; }

size_t getSize (const Parts& parts) {
    size_t size = 0;
    for (const auto& part : parts) { size += part.size(); }
    return size;
}

// Everything that some of the letters can supply to all the others
struct Table {
    Parts combinations;
    std::vector<uint32_t> bits;
    int shift;
    double additions = 0; // how much work it took

    void makeBits () {
        int log = 10;
        while (log < 31 && (size_t { 1 } << log) < getSize(combinations) * 12) { log++; }
        shift = 32 - log;
        bits.assign(size_t { 1 } << (log - 5), 0);

        parallel(combinations.size(), combinations.size(), [&] (size_t part) {
            for (const auto combination : combinations[part]) {
                const auto position = static_cast<uint32_t>(getHash(combination)) >> shift;
                std::atomic_ref { bits[position >> 5] }.fetch_or(1u << (position & 31), std::memory_order_relaxed);
            }
        });
    }
};

// Tables that take more work than this are not made because they could use up all the memory; the search then
// has to do with bounds for the first letters, which is a lot slower
constexpr double additionsMax = 3e8;

// A table only depends on which letters are left, not on their order. This makes it possible to reuse tables
// while looking for a good order.
class Tables {
    const Ranges& ranges;
    std::map<uint32_t, std::shared_ptr<const Table>> cache;
    std::mutex mutex;
    size_t cachedSize = 0;

public:
    Tables (const Ranges& ranges) : ranges { ranges } {
        auto last = std::make_shared<Table>();
        last->combinations = { { 0 } };
        last->makeBits();
        cache[0] = last;
    }

    std::shared_ptr<const Table> find (uint32_t letters) {
        std::scoped_lock lock { mutex };
        const auto found = cache.find(letters);
        return found == cache.end() ? nullptr : found->second;
    }

    // `rest` is the table for all of `letters` except `letter`. Returns null if this takes too much work.
    std::shared_ptr<const Table> make (uint32_t letters, int letter, const Table& rest, int threads, bool keep) {
        std::vector<Packed> choices;
        Packed mask = 0;
        const auto addChoice = [&] (int i) {
            Packed choice = 0;
            for (int j = 0; j < letterCount; j++) { choice |= pack(j, signatures[i][j]); }
            choice &= mask;
            if (std::find(choices.begin(), choices.end(), choice) == choices.end()) { choices.push_back(choice); }
        };

        for (int j = 0; j < letterCount; j++) {
            if (!(letters >> j & 1)) { mask |= pack(j, countMask(j)); }
        }
        if (ranges[letter].zero) { addChoice(0); }
        for (int i = ranges[letter].min; i <= ranges[letter].max; i++) { addChoice(i); }

        // what is supplied to `letter` does not matter anymore, which leaves many duplicates
        const size_t restSize = getSize(rest.combinations);
        const size_t parts = restSize > 5000 ? threads : 1;
        Parts supplied(parts);
        parallel(parts, parts, [&] (size_t part) {
            PackedSet set { restSize / parts };
            for (const auto& combinations : rest.combinations) {
                for (const auto combination : combinations) {
                    const auto hash = getHash(combination & mask);
                    if (getPart(hash, parts) == part) { set.add(combination & mask, hash); }
                }
            }
            supplied[part] = set.getAll();
        });

        auto table = std::make_shared<Table>();
        const size_t suppliedSize = getSize(supplied);
        table->additions = static_cast<double>(suppliedSize) * choices.size();
        if (table->additions > additionsMax) { return nullptr; }

        std::vector<uint64_t> choiceHashes;
        for (const auto choice : choices) { choiceHashes.push_back(getHash(choice)); }

        table->combinations.resize(parts);
        parallel(parts, parts, [&] (size_t part) {
            PackedSet set { suppliedSize * 2 / parts };
            for (const auto& combinations : supplied) {
                for (const auto combination : combinations) {
                    const auto combinationHash = getHash(combination);
                    for (size_t i = 0; i < choices.size(); i++) {
                        const auto hash = combinationHash + choiceHashes[i];
                        if (getPart(hash, parts) == part) { set.add(combination + choices[i], hash); }
                    }
                }
            }
            table->combinations[part] = set.getAll();
        });
        table->makeBits();

        if (keep) {
            std::scoped_lock lock { mutex };
            cachedSize += getSize(table->combinations);
            if (cachedSize > 60000000) { // about 1 GB
                std::erase_if(cache, [] (const auto& entry) { return entry.first != 0; });
                cachedSize = getSize(table->combinations);
            }
            cache[letters] = table;
        }
        return table;
    }
};

// ---------------------------------------------------------------- 3. search

// What is the same for all starts, in the order in which letters are searched
struct Plan {
    Order order;
    std::array<uint32_t, letterCount> multipliers;
    alignas(32) uint32_t deltas[letterCount][numeralCount + 8] {}; // what to add to the hash for every count
    Bytes supplied[numeralCount] {};
    std::array<std::shared_ptr<const Table>, letterCount + 1> tables;
    int tablesFrom = letterCount; // there are no tables before this depth, only bounds

    // Stops making tables, and returns false, when they take more than `additionsLeft`
    bool prepare (const Order& newOrder, Tables& cache, int threads, bool keep, double additionsLeft) {
        order = newOrder;
        for (int j = 0; j < letterCount; j++) {
            multipliers[j] = getHash.multipliers[order[j]];
            for (int i = 0; i < numeralCount; i++) { supplied[i].at[j] = signatures[i][order[j]]; }
        }

        for (int depth = 0; depth < letterCount; depth++) {
            for (int i = 0; i < numeralCount; i++) {
                deltas[depth][i] = multipliers[depth] * (i - (i > 0));
                for (int j = 0; j <= depth; j++) { deltas[depth][i] -= multipliers[j] * supplied[i].at[j]; }
            }
        }

        uint32_t letters = 0;
        tables[letterCount] = cache.find(letters);
        for (int depth = letterCount - 1; depth > 0; depth--) {
            letters |= 1u << order[depth];
            auto table = cache.find(letters);
            if (table == nullptr) { table = cache.make(letters, order[depth], *tables[depth + 1], threads, keep); }
            if (table == nullptr) { return false; }

            tables[depth] = table;
            tablesFrom = depth;
            additionsLeft -= table->additions;
            if (additionsLeft < 0) { return false; }
        }
        return true;
    }
};

// Tables are made for all starts but each of them has its own, narrower, ranges
struct Start {
    std::array<int, letterCount> used;
    Ranges ranges;
    bool possible; // false if it was already proven that there are no solutions
};

struct Search {
    struct Task { Vec used; uint32_t hash; Counts chosen; };

    const Plan& plan;
    const Start& start;
    std::vector<Counts>& solutions;

    int splitDepth = -1; // stop at this depth and only collect what is left to do
    std::vector<Task> tasks {};
    Counts chosen {};
    uint64_t tried = 0, passed = 0;

    // Counts everything again, without any tricks
    void check () {
        auto total = start.used;
        Counts solution;
        for (int j = 0; j < letterCount; j++) {
            solution[plan.order[j]] = chosen[j];
            for (int k = 0; k < letterCount; k++) { total[k] += signatures[chosen[j]][k]; }
            total[plan.order[j]] += chosen[j] > 0;
        }

        if (!std::equal(total.begin(), total.end(), solution.begin())) { return; }
        if (std::all_of(solution.begin(), solution.end(), [] (int count) { return count == 0; })) { return; }
        solutions.push_back(solution);
    }

    bool boundsAllow (int depth) const {
        auto state = getInitial(start.used);
        auto ranges = start.ranges;
        for (int j = 0; j <= depth; j++) { state.choose(plan.order[j], chosen[j]); }
        return narrow(state, ranges, 3);
    }

    // `depth` is a template parameter so that every level gets its own function
    template<int depth>
    void run (uint32_t hash, Vec used) {
        if constexpr (depth == letterCount) {
            check();
        } else {
            if (depth == splitDepth) {
                tasks.push_back({ used, hash, chosen });
                return;
            }

            const int soFar = store(used).at[depth];
            const auto& [min, max, zero] = start.ranges[plan.order[depth]];
            const auto base = hash - plan.multipliers[depth] * soFar;
            const auto& deltas = plan.deltas[depth];

            const auto descend = [&] (int count) {
                chosen[depth] = count;
                passed++;
                run<depth + 1>(base + deltas[count], _mm256_add_epi8(used, load(plan.supplied[count])));
            };

            const int from = soFar > 0 ? std::max(min, soFar + 1) : min;
            tried += std::max(max - from + 1, 0) + 1;

            if (depth + 1 < plan.tablesFrom) {
                for (int count = 0; count <= max; count = std::max(count + 1, from)) {
                    if (count == 0 && (soFar > 0 || !zero)) { continue; }
                    chosen[depth] = count;
                    if (boundsAllow(depth)) { descend(count); }
                }
                return;
            }

            const auto& table = *plan.tables[depth + 1];
            const auto* bits = table.bits.data();

            if (soFar == 0 && zero) {
                const auto position = (base + deltas[0]) >> table.shift;
                if (bits[position >> 5] >> (position & 31) & 1) { descend(0); }
            }

            // 8 counts at a time
            for (int count = from; count <= max; count += 8) {
                const auto next = _mm256_add_epi32(
                    _mm256_set1_epi32(base),
                    _mm256_loadu_si256(reinterpret_cast<const Vec*>(deltas + count))
                );
                const auto position = _mm256_srl_epi32(next, _mm_cvtsi32_si128(table.shift));
                const auto words = _mm256_i32gather_epi32(reinterpret_cast<const int*>(bits), _mm256_srli_epi32(position, 5), 4);
                // moves the bit that we need to the sign; shifts only look at the lowest 5 bits after masking
                const auto distance = _mm256_andnot_si256(position, _mm256_set1_epi32(31));
                unsigned found = _mm256_movemask_ps(_mm256_castsi256_ps(_mm256_sllv_epi32(words, distance)));
                if (max - count < 7) { found &= (2u << (max - count)) - 1; }

                for (; found; found &= found - 1) { descend(count + __builtin_ctz(found)); }
            }
        }
    }

    // Continues with what was collected before
    template<int depth = 0>
    void resume (const Task& task, int taskDepth) {
        if constexpr (depth < letterCount) {
            if (depth < taskDepth) { resume<depth + 1>(task, taskDepth); return; }
            chosen = task.chosen;
            run<depth>(task.hash, task.used);
        }
    }
};

Vec getUsed (const Plan& plan, const Start& start) {
    Bytes used {};
    for (int j = 0; j < letterCount; j++) { used.at[j] = start.used[plan.order[j]]; }
    return load(used);
}

// ---------------------------------------------------------------- output

void print (const Counts& solution) {
    std::array<int, letterCount> ordered;
    for (int j = 0; j < letterCount; j++) { ordered[outputIndex[j]] = solution[j]; }
    for (const auto count : ordered) { std::cout << count << " "; }
    std::cout << std::endl << elapsed() << " seconds" << std::endl << std::endl;
}

// Splits the search between threads and prints solutions as they are found
size_t searchTogether (const Plan& plan, const Start& start) {
    constexpr int taskDepth = std::min(4, letterCount - 1);

    std::vector<Counts> none;
    Search first { plan, start, none, taskDepth };
    first.run<0>(0, getUsed(plan, start));

    std::mutex mutex;
    size_t count = 0;
    parallel(first.tasks.size(), threadCount, [&] (size_t index) {
        std::vector<Counts> solutions;
        Search search { plan, start, solutions };
        search.resume(first.tasks[index], taskDepth);

        if (solutions.empty()) { return; }
        std::scoped_lock lock { mutex };
        count += solutions.size();
        for (const auto& solution : solutions) { print(solution); }
    });
    return count;
}

// ---------------------------------------------------------------- tuning

// Measured with 8 threads on a Ryzen 5800H
constexpr double secondsPerAddition = 10e-9;
constexpr double secondsPerTry = 0.22e-9;
constexpr double secondsPerPass = 3.2e-9;

// Estimates how long everything takes; returns something larger than `costMax` if it is over that
double getCost (const Order& order, Tables& tables, const std::vector<Start>& allStarts, double costMax) {
    constexpr int taskDepth = std::min(4, letterCount - 1);
    constexpr double tooMuch = std::numeric_limits<double>::infinity();

    const auto plan = std::make_unique<Plan>();
    if (!plan->prepare(order, tables, 1, true, costMax / secondsPerAddition)) { return tooMuch; }

    double cost = 0;
    for (int depth = 1; depth < letterCount; depth++) { cost += plan->tables[depth]->additions * secondsPerAddition; }

    std::mt19937 random { 1983 };
    std::vector<Counts> solutions;
    const auto getSearchCost = [] (const Search& search) { return search.tried * secondsPerTry + search.passed * secondsPerPass; };

    int tested = 0;
    for (const auto& start : allStarts) {
        if (!start.possible) { continue; }
        if (++tested > 5) { break; }

        Search first { *plan, start, solutions, taskDepth };
        first.run<0>(0, getUsed(*plan, start));
        cost += getSearchCost(first);

        // only a part of the tasks, in a random order
        std::shuffle(first.tasks.begin(), first.tasks.end(), random);
        const size_t samples = std::min<size_t>(first.tasks.size(), 300 + first.tasks.size() / 50);
        Search search { *plan, start, solutions };
        for (size_t k = 0; k < samples; k++) {
            search.resume(first.tasks[k], taskDepth);
            const auto estimate = cost + getSearchCost(search) / samples * first.tasks.size();
            if (estimate > costMax) { return tooMuch; }
        }
        if (samples > 0) { cost += getSearchCost(search) / samples * first.tasks.size(); }
    }
    return cost;
}

void tune (const Order& initial, const Ranges& ranges, const std::vector<Start>& allStarts, double seconds) {
    Tables tables { ranges };
    std::mutex mutex;
    std::vector<std::pair<double, Order>> best;
    size_t attempts = 0;
    const double initialCost = getCost(initial, tables, allStarts, 1e9);
    const double until = elapsed() + seconds;

    if (initialCost == std::numeric_limits<double>::infinity()) {
        std::cout << "some tables would be too large, so orders can't be compared" << std::endl;
        return;
    }

    parallel(threadCount, threadCount, [&] (size_t index) {
        std::mt19937 random(index);
        auto order = initial;
        double cost = initialCost;

        while (elapsed() < until) {
            auto candidate = order;
            // letters that are close to each other are swapped more often, as that needs fewer new tables
            for (int moves = 1 + (random() % 3 == 0); moves > 0; moves--) {
                const int distance = 1 + std::min(random() % letterCount, random() % letterCount) / 2;
                const int from = random() % (letterCount - distance), to = from + distance;
                switch (random() % 3) {
                    case 0: std::swap(candidate[from], candidate[to]); break;
                    case 1: std::rotate(&candidate[from], &candidate[from] + 1, &candidate[to] + 1); break;
                    default: std::rotate(&candidate[from], &candidate[to], &candidate[to] + 1);
                }
            }

            const auto candidateCost = getCost(candidate, tables, allStarts, cost);
            std::scoped_lock lock { mutex };
            attempts++;
            if (candidateCost < cost) {
                cost = candidateCost;
                order = candidate;
                best.push_back({ cost, order });
                std::sort(best.begin(), best.end());
                if (best.size() > 5) { best.pop_back(); }
            } else if (best.size() > 0 && best[0].first < cost * 0.7) { // too far behind, start from the best one
                cost = best[0].first;
                order = best[0].second;
            }
        }
    });

    std::cout << "tried " << attempts << " orders; estimated seconds with 8 threads:" << std::endl;
    for (const auto& [cost, order] : best) {
        std::cout << cost << "   ";
        for (const auto letter : order) { std::cout << letterNames[letter]; }
        std::cout << std::endl;
    }
}

// ---------------------------------------------------------------- main

constexpr int proofBudget = 2000;

std::vector<Start> prepareStarts () {
    std::vector<Start> allStarts(starts.size());
    const bool many = starts.size() >= threadCount;

    parallel(starts.size(), many ? threadCount : 1, [&] (size_t i) {
        auto& [used, ranges, possible] = allStarts[i];
        used = starts[i];
        possible = getRanges(used, ranges, proofBudget, many ? 1 : threadCount);
    });
    return allStarts;
}

// Ranges that are wide enough for all starts
Ranges getCommonRanges (const std::vector<Start>& allStarts) {
    Ranges common;
    common.fill({ numeralCount, 0, false });
    for (const auto& [used, ranges, possible] : allStarts) {
        if (!possible) { continue; }
        for (int j = 0; j < letterCount; j++) {
            common[j].min = std::min(common[j].min, ranges[j].min);
            common[j].max = std::max(common[j].max, ranges[j].max);
            common[j].zero |= ranges[j].zero;
        }
    }
    return common;
}

int main (int argc, char** argv) {
    prepareSupplies();

    const auto allStarts = prepareStarts();
    const auto ranges = getCommonRanges(allStarts);
    const auto rangesTime = elapsed();

    Order order;
    for (int j = 0; j < letterCount; j++) { order[j] = j; }

    if (argc > 1 && std::string_view { argv[1] } == "tune") {
        tune(order, ranges, allStarts, argc > 2 ? std::atof(argv[2]) : 30);
        return 0;
    }

    Tables tables { ranges };
    const auto plan = std::make_unique<Plan>();
    plan->prepare(order, tables, threadCount, false, std::numeric_limits<double>::infinity());
    const auto tablesTime = elapsed();

    if (plan->tablesFrom > 1) {
        std::cerr << "tables for the first " << plan->tablesFrom - 1 << " letters would be too large, this can take very long" << std::endl;
    }

    size_t count = 0;
    if (starts.size() < threadCount) {
        for (size_t i = 0; i < starts.size(); i++) {
            if (starts.size() > 1) { std::cout << "start " << i << std::endl; }
            if (allStarts[i].possible) { count += searchTogether(*plan, allStarts[i]); }
        }
    } else {
        // every thread gets its own starts
        std::vector<std::vector<Counts>> solutions(starts.size());
        parallel(starts.size(), threadCount, [&] (size_t i) {
            if (!allStarts[i].possible) { return; }
            Search search { *plan, allStarts[i], solutions[i] };
            search.run<0>(0, getUsed(*plan, allStarts[i]));
        });
        for (size_t i = 0; i < starts.size(); i++) {
            std::cout << "start " << i << std::endl;
            for (const auto& solution : solutions[i]) { print(solution); }
            count += solutions[i].size();
        }
    }

    std::cout << "ranges " << rangesTime << ", tables " << tablesTime - rangesTime
        << ", search " << elapsed() - tablesTime << " seconds" << std::endl;
    std::cout << "search complete: " << count << " solutions in " << elapsed() << " seconds" << std::endl;
}
