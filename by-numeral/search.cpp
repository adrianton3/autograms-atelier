// Finds all reflexicons or autograms for a list of numerals that it has never seen before.
//
// Usage: search.out <file> [sentence] [more letters]
//
//   search.out numerals.txt                                                         reflexicons
//   search.out numerals.txt "This sentence contains|and"                            autograms; | is where the list goes
//   search.out numerals.txt "This pangram lists|and" abcdefghijklmnopqrstuvwxyz     also with "one b", "one c", ...
//
// The file has one numeral per line, starting with 1, and @ where the letter goes:
//
//   one @
//   two @'s
//   three @'s
//
// If there is no @ in the whole file then the letter goes after the numeral: "one a".
//
// In some languages the ending depends on the letter, as in "två a:n" but "två f". Then the endings go in the same file, with
// the letters that have them. They are for all numerals from 2 on; letters that aren't listed don't have an ending:
//
//   ett @
//   två @
//   @:n = abcdeghijkopqtuvwyzåäö
//
// The other searches choose a count for every letter. How long that takes depends a lot on which letters go first, and
// finding a good order takes longer than the search. This one chooses which numerals are used and doesn't care which
// letter gets which: with all numerals chosen, every letter can be counted, and those counts have to be exactly the
// chosen numerals.
//
// Think of the numerals as sorted, the highest one first, so that each has a place. For every place it is known how low
// and how high its numeral can be. From that follows how often each letter can appear, and from that again how low and how
// high the numerals can be: the third highest numeral is the count of the letter with the third highest count. This goes
// back and forth until nothing changes anymore. Then the numeral of one place is chosen, and it starts again.
//
// Before that it chooses how many entries like "one x" there are, and how many letters of each ending are used in the
// others. Those endings always stay the same, no matter which numerals are chosen, so they are treated like the rest of
// the sentence.
//
// Everything has a balance: its count minus the letters it takes to write it. "three e's" is at 3 - 7 = -4 while
// "forty e's" is at 40 - 7 = 33. Every letter that is written gets counted, so all balances together have to be 0, or
// the number of letters in the rest of the sentence.

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <climits>
#include <clocale>
#include <cstdint>
#include <cwchar>
#include <cwctype>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <immintrin.h>

#ifndef __AVX2__
#error "This needs a CPU with AVX2; compile with -march=native"
#endif

// Letters and counts are bytes, so that a single instruction handles all letters. Additions stop at 255, which is more
// than any count can be.
using Vec = __m256i;

constexpr int lettersMax = 31;
constexpr int numeralsMax = 250;
constexpr int endingsMax = 16;

const auto startTime = std::chrono::steady_clock::now();

double elapsed () {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
}

// ---------------------------------------------------------------- numerals

std::vector<std::string> numerals; // numerals[3] is "three @'s"; numerals[0] is not used
std::string intro, lastSeparator; // "This sentence contains" and "and"; empty when looking for reflexicons
std::vector<std::string> letters; // all the letters that appear in the numerals or the rest of the sentence
std::vector<std::string> moreLetters; // can only be used for entries like "one x"

alignas(32) uint8_t supply[numeralsMax + 1][32]; // [numeral][letter]: how often a numeral contains a letter
int balances[numeralsMax + 1];
alignas(32) uint8_t supplyOfRest[32]; // how often each letter is in the rest of the sentence
int restLength = 0;

struct Ending {
    std::string text;
    std::string letters {}; // the ones that have it
    uint32_t mask = 0;      // the same, one bit for each; only for those that are used, see prepareLetters
    Vec supply = _mm256_setzero_si256();
    int length = 0;

    int letterCount () const { return std::popcount(mask); }
};

std::vector<Ending> endings { { "" } }; // the first one is for letters without an ending

int letterCount () { return letters.size(); }
int moreCount () { return moreLetters.size(); }
int numeralMax () { return numerals.size() - 1; }
Vec supplyOf (int numeral) { return _mm256_load_si256(reinterpret_cast<const Vec*>(supply[numeral])); }

// Calls callback(letter) for every letter in a text, in lower case; accents that are separate characters don't count
template<typename T>
void forEachLetter (const std::string& text, const T& callback) {
    std::mbstate_t state {};
    const char* from = text.data();
    const char* const end = from + text.size();

    while (from < end) {
        wchar_t wide;
        const auto size = std::mbrtowc(&wide, from, end - from, &state);
        if (size == 0 || size > static_cast<size_t>(end - from)) { throw std::runtime_error("this is not UTF-8: " + text); }
        from += size;

        if (std::iswalpha(wide)) {
            char letter[MB_LEN_MAX];
            std::mbstate_t letterState {};
            callback(std::string(letter, std::wcrtomb(letter, std::towlower(wide), &letterState)));
        }
    }
}

void readSentence (const std::string& sentence) {
    const auto bar = sentence.find('|');
    intro = sentence.substr(0, bar);
    if (bar != std::string::npos) { lastSeparator = sentence.substr(bar + 1); }
}

void readNumerals (const std::string& path) {
    std::ifstream file { path };
    if (!file) { throw std::runtime_error("can't read " + path); }

    const auto trim = [] (std::string text) {
        while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) { text.pop_back(); }
        return text;
    };

    numerals = { "" };
    for (std::string line; std::getline(file, line);) {
        line = trim(line);
        const auto equals = line.find('=');
        if (line.starts_with('@') && equals != std::string::npos) {
            endings.push_back({ trim(line.substr(1, equals - 1)), line.substr(equals + 1) });
        } else if (!line.empty()) {
            numerals.push_back(line);
        }
    }
    if (endings.size() > endingsMax) { throw std::runtime_error("more than " + std::to_string(endingsMax - 1) + " endings"); }
    if (numeralMax() < 2) { throw std::runtime_error("at least 2 numerals are needed"); }
    if (numeralMax() > numeralsMax) { throw std::runtime_error("more than " + std::to_string(numeralsMax) + " numerals"); }

    const auto hasLetter = [] (const std::string& numeral) { return numeral.find('@') != std::string::npos; };
    const bool isPlain = std::none_of(numerals.begin() + 1, numerals.end(), hasLetter);
    for (int i = 1; i <= numeralMax(); i++) {
        if (isPlain) { numerals[i] += " @"; }
        if (!hasLetter(numerals[i])) { throw std::runtime_error("there is no @ in: " + numerals[i]); }
    }
}

void prepareLetters (const std::string& more) {
    std::map<std::string, int> indices;
    const auto add = [&] (const auto& letter) { indices[letter] = 0; };
    for (const auto& numeral : numerals) { forEachLetter(numeral, add); }
    forEachLetter(intro + lastSeparator, add);

    // an ending is only used if one of its letters is, and then its own letters are used as well
    const auto isUsed = [&] (const Ending& ending) {
        bool isAnyUsed = false;
        forEachLetter(ending.letters, [&] (const auto& letter) { isAnyUsed |= indices.contains(letter); });
        return isAnyUsed;
    };
    for (size_t before = 0; before != indices.size();) {
        before = indices.size();
        for (const auto& ending : endings) { if (isUsed(ending)) { forEachLetter(ending.text, add); } }
    }

    if (indices.size() > lettersMax) { throw std::runtime_error("more than " + std::to_string(lettersMax) + " different letters"); }

    for (auto& [letter, index] : indices) {
        index = letters.size();
        letters.push_back(letter);
    }

    for (int i = 1; i <= numeralMax(); i++) {
        int length = 0;
        forEachLetter(numerals[i], [&] (const auto& letter) {
            supply[i][indices[letter]]++;
            length++;
        });
        if (length > 255) { throw std::runtime_error("this is too long: " + numerals[i]); }
        balances[i] = i - 1 - length; // 1 for the letter that is counted
    }

    forEachLetter(intro + lastSeparator, [&] (const auto& letter) {
        supplyOfRest[indices[letter]]++;
        restLength++;
    });
    if (restLength > 255) { throw std::runtime_error("the sentence is too long"); }

    uint32_t withEnding = 0;
    for (auto& ending : endings) {
        forEachLetter(ending.letters, [&] (const auto& letter) {
            if (!indices.contains(letter)) { return; }
            const uint32_t bit = uint32_t { 1 } << indices[letter];
            if (withEnding & bit) { throw std::runtime_error("this letter is listed twice: " + letter); }
            withEnding |= bit;
            ending.mask |= bit;
        });

        alignas(32) uint8_t counts[32] {};
        if (ending.mask) { forEachLetter(ending.text, [&] (const auto& letter) { counts[indices[letter]]++; ending.length++; }); }
        ending.supply = _mm256_load_si256(reinterpret_cast<const Vec*>(counts));
    }
    endings[0].mask = ((uint32_t { 1 } << letterCount()) - 1) & ~withEnding;

    std::set<std::string> others;
    forEachLetter(more, [&] (const auto& letter) { if (!indices.contains(letter)) { others.insert(letter); } });
    moreLetters.assign(others.begin(), others.end());
}

// ---------------------------------------------------------------- vectors

int at (const Vec& values, int index) { return reinterpret_cast<const uint8_t*>(&values)[index]; }
void setAt (Vec& values, int index, int value) { reinterpret_cast<uint8_t*>(&values)[index] = value; }

// One bit for each byte
uint32_t getEqual (Vec a, Vec b) { return _mm256_movemask_epi8(_mm256_cmpeq_epi8(a, b)); }

// Compares every byte with the one at its index ^ `distance`. The higher one of both goes to the lower index
template<int distance>
Vec sortStep (Vec values) {
    struct Step { alignas(32) uint8_t others[32], isSecond[32]; };
    static constexpr Step step = [] {
        Step step {};
        for (int i = 0; i < 32; i++) {
            step.others[i] = (i ^ distance) % 16;
            step.isSecond[i] = (i ^ distance) < i ? 255 : 0;
        }
        return step;
    }();

    auto others = _mm256_shuffle_epi8(values, _mm256_load_si256(reinterpret_cast<const Vec*>(step.others)));
    if (distance >= 16) { others = _mm256_permute2x128_si256(others, others, 1); }
    const auto isSecond = _mm256_load_si256(reinterpret_cast<const Vec*>(step.isSecond));
    return _mm256_blendv_epi8(_mm256_max_epu8(values, others), _mm256_min_epu8(values, others), isSecond);
}

template<int... distances>
Vec sortSteps (Vec values) { return ((values = sortStep<distances>(values)), ...); }

// Highest first. This is a bitonic sorting network: it sorts pairs, then groups of 4, 8, 16 and 32
Vec sort (Vec values) { return sortSteps<1, 3, 1, 7, 2, 1, 15, 4, 2, 1, 31, 8, 4, 2, 1>(values); }

// ---------------------------------------------------------------- what can still be supplied

// How often something contains each letter, and its balance
struct Limits {
    Vec least, most;
    int balanceLeast, balanceMost;

    void add (const Limits& other) {
        least = _mm256_adds_epu8(least, other.least);
        most = _mm256_adds_epu8(most, other.most);
        balanceLeast += other.balanceLeast;
        balanceMost += other.balanceMost;
    }
};

struct Range : Limits { int size; }; // see search

Range ranges[numeralsMax + 1][numeralsMax + 1]; // [lowest][highest]: for any numeral between those two

void prepareRanges () {
    for (int low = 2; low <= numeralMax(); low++) {
        Range range { { supplyOf(low), supplyOf(low), balances[low], balances[low] }, 0 };

        for (int high = low; high <= numeralMax(); high++) {
            range.least = _mm256_min_epu8(range.least, supplyOf(high));
            range.most = _mm256_max_epu8(range.most, supplyOf(high));
            range.balanceLeast = std::min(range.balanceLeast, balances[high]);
            range.balanceMost = std::max(range.balanceMost, balances[high]);

            int difference = 0;
            for (int j = 0; j < letterCount(); j++) { difference += at(range.most, j) - at(range.least, j); }
            range.size = 1000 * (high - low + 4) / (difference + 1);

            ranges[low][high] = range;
        }
    }
}

// ---------------------------------------------------------------- output

std::mutex outputMutex;
size_t solutionCount = 0;

// Writes everything out; the first few of `moreLetters` are added as "one x"
void output (const std::vector<int>& counts, int moreUsed) {
    std::map<std::string, std::string> all; // alphabetically
    const auto add = [&] (const std::string& letter, int count, const std::string& ending) {
        for (const char c : numerals[count]) { if (c == '@') { all[letter] += letter + ending; } else { all[letter] += c; } }
    };
    for (int j = 0; j < letterCount(); j++) {
        const auto ending = std::find_if(endings.begin(), endings.end(), [&] (const auto& other) { return other.mask >> j & 1; });
        if (counts[j] > 0) { add(letters[j], counts[j], counts[j] > 1 ? ending->text : ""); }
    }
    for (int k = 0; k < moreUsed; k++) { add(moreLetters[k], 1, ""); }

    std::string text = intro;
    size_t index = 0;
    for (const auto& [letter, entry] : all) {
        index++;
        const bool isLast = index == all.size() && !lastSeparator.empty();
        if (index > 1 && !isLast) { text += ","; }
        if (isLast) { text += " " + lastSeparator; }
        if (!text.empty()) { text += " "; }
        text += entry;
    }
    if (!intro.empty()) { text += "."; }

    std::scoped_lock lock { outputMutex };
    solutionCount++;
    std::cout << text << std::endl << elapsed() << " seconds" << std::endl << std::endl;
}

// ---------------------------------------------------------------- search

// The numerals of all entries that are not like "one x" have a place, the highest one is first
struct State {
    Vec low, high;   // the lowest and the highest numeral for each place; 0 where there is no place anymore
    uint32_t open;   // the places that can still have different numerals, one bit for each
    Vec supplied;    // how often each letter appears in the rest of the sentence, the endings and the other numerals
    int balance;     // what the balances of the numerals in the open places have to add up to
    int placeCount;
    int fillerCount; // the number of entries like "one x"
    uint8_t usedCounts[endingsMax]; // how many of the letters with each ending are used, without fillers
};

const Range& getRange (const State& state, int place) { return ranges[at(state.low, place)][at(state.high, place)]; }

// What all of it supplies together if only these places are still open
Limits getLimits (const State& state, uint32_t open) {
    Limits limits { state.supplied, state.supplied, 0, 0 };
    for (auto rest = open; rest; rest &= rest - 1) { limits.add(getRange(state, std::countr_zero(rest))); }
    return limits;
}

// The count of each letter is one higher than how often it is supplied, for the entry itself
Vec getCounts (Vec supplied) {
    const auto isUnused = _mm256_cmpeq_epi8(supplied, _mm256_setzero_si256());
    return _mm256_andnot_si256(isUnused, _mm256_adds_epu8(supplied, _mm256_set1_epi8(1)));
}

// The numerals have to be the same as the counts, and both are sorted. Returns false if a place has no numerals left
bool compareWithCounts (State& state, Vec least, Vec most) {
    state.low = _mm256_max_epu8(state.low, sort(getCounts(least)));
    state.high = _mm256_min_epu8(state.high, sort(getCounts(most)));
    return !~getEqual(_mm256_max_epu8(state.low, state.high), state.high);
}

// Finds out how low and how high the numerals can be. Returns false if this can't turn out right anymore
bool narrow (State& state) {
    while (true) {
        const auto settled = state.open & getEqual(state.low, state.high);
        for (auto rest = settled; rest; rest &= rest - 1) {
            const int numeral = at(state.low, std::countr_zero(rest));
            state.supplied = _mm256_adds_epu8(state.supplied, supplyOf(numeral));
            state.balance -= balances[numeral];
        }
        state.open ^= settled;

        const auto limits = getLimits(state, state.open);
        if (state.balance < limits.balanceLeast || state.balance > limits.balanceMost) { return false; }

        // the right number of letters is used
        const auto isUsed = ~getEqual(limits.least, _mm256_setzero_si256()), canBeUsed = ~getEqual(limits.most, _mm256_setzero_si256());
        for (size_t k = 0; k < endings.size(); k++) {
            if (std::popcount(isUsed & endings[k].mask) > state.usedCounts[k]) { return false; }
            if (std::popcount(canBeUsed & endings[k].mask) < state.usedCounts[k]) { return false; }
        }

        const auto before = state;
        if (!compareWithCounts(state, limits.least, limits.most)) { return false; }

        // the balance of each numeral has to make up for the others
        for (auto rest = state.open; rest; rest &= rest - 1) {
            const int place = std::countr_zero(rest);
            const auto& range = getRange(before, place);
            const int from = state.balance - (limits.balanceMost - range.balanceMost);
            const int to = state.balance - (limits.balanceLeast - range.balanceLeast);
            if (from <= range.balanceLeast && range.balanceMost <= to) { continue; }

            const auto fits = [&] (int numeral) { return from <= balances[numeral] && balances[numeral] <= to; };
            int low = at(state.low, place), high = at(state.high, place);
            while (low <= high && !fits(low)) { low++; }
            while (low <= high && !fits(high)) { high--; }
            if (low > high) { return false; }
            setAt(state.low, place, low);
            setAt(state.high, place, high);
        }

        if (!~(getEqual(state.low, before.low) & getEqual(state.high, before.high))) { return true; }
    }
}

// All numerals are chosen and they are the same as the counts. Every selection of fillers is a solution, since those
// letters don't appear anywhere else. `moreLetters` can be a lot of letters, so for them only the first selection is
// written, not the ones with other letters instead.
void finish (const State& state) {
    if (state.placeCount + state.fillerCount == 0) { return; }

    std::vector<int> counts, unused;
    for (int j = 0; j < letterCount(); j++) {
        counts.push_back(at(getCounts(state.supplied), j));
        if (counts[j] == 0) { unused.push_back(j); }
    }

    const int unusedCount = unused.size();
    for (int moreUsed = std::max(0, state.fillerCount - unusedCount); moreUsed <= std::min(state.fillerCount, moreCount()); moreUsed++) {
        std::vector<bool> isTaken(unusedCount);
        std::fill_n(isTaken.begin(), state.fillerCount - moreUsed, true);
        do {
            for (int k = 0; k < unusedCount; k++) { counts[unused[k]] = isTaken[k]; }
            output(counts, moreUsed);
        } while (std::prev_permutation(isTaken.begin(), isTaken.end()));
    }
}

// Chooses the numerals of the open places; calls callback(state) instead of going on once `depth` of them are chosen
template<typename T>
void search (const State& state, int depth, const T& callback) {
    if (!state.open) { return finish(state); }
    if (depth == 0) { return callback(state); }

    // The next place is one with few numerals left, but they should also tell a lot: if they contain very different letters
    // then choosing one narrows down the others more.
    int best = std::countr_zero(state.open);
    for (auto rest = state.open; rest; rest &= rest - 1) {
        const int place = std::countr_zero(rest);
        if (getRange(state, place).size < getRange(state, best).size) { best = place; }
    }
    const auto others = getLimits(state, state.open ^ uint32_t { 1 } << best);

    alignas(32) static constexpr uint8_t places[32] {
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
    };
    const auto place = _mm256_load_si256(reinterpret_cast<const Vec*>(places));
    const auto isBefore = _mm256_cmpgt_epi8(_mm256_set1_epi8(best), place), isAfter = _mm256_cmpgt_epi8(place, _mm256_set1_epi8(best));

    for (int numeral = at(state.high, best); numeral >= at(state.low, best); numeral--) {
        // most numerals don't fit, and for that it is enough to look at the others once
        const int balance = state.balance - balances[numeral];
        if (balance < others.balanceLeast || balance > others.balanceMost) { continue; }

        // those before it can't be lower and those after it can't be higher
        State next = state;
        next.low = _mm256_max_epu8(state.low, _mm256_andnot_si256(isAfter, _mm256_set1_epi8(numeral)));
        next.high = _mm256_min_epu8(state.high, _mm256_or_si256(isBefore, _mm256_set1_epi8(numeral)));
        const auto least = _mm256_adds_epu8(others.least, supplyOf(numeral)), most = _mm256_adds_epu8(others.most, supplyOf(numeral));
        if (compareWithCounts(next, least, most) && narrow(next)) { search(next, depth - 1, callback); }
    }
}

// Chooses how many letters with each ending are used, from `index` on, and calls callback(state) for all that could work
template<typename T>
void chooseUsed (State state, size_t index, const T& callback) {
    if (index == endings.size()) {
        const int unusedCount = letterCount() - state.placeCount;
        if (state.fillerCount > unusedCount + moreCount()) { return; }

        for (int place = 0; place < state.placeCount; place++) {
            setAt(state.low, place, 2);
            setAt(state.high, place, numeralMax());
        }
        state.open = (uint32_t { 1 } << state.placeCount) - 1;
        if (narrow(state)) { callback(state); }
        return;
    }

    for (int count = 0; count <= endings[index].letterCount(); count++) {
        state.usedCounts[index] = count;
        chooseUsed(state, index + 1, callback);
        state.supplied = _mm256_adds_epu8(state.supplied, endings[index].supply);
        state.balance += endings[index].length;
        state.placeCount++;
    }
}

void run () {
    // the start and the first few numerals are chosen by a single thread, what is left to do after that is handed out to
    // all of them
    std::vector<State> tasks;
    for (int fillerCount = 0; fillerCount <= letterCount() + moreCount(); fillerCount++) {
        State start {};
        start.fillerCount = fillerCount;
        start.supplied = _mm256_load_si256(reinterpret_cast<const Vec*>(supplyOfRest));
        for (int i = 0; i < fillerCount; i++) { start.supplied = _mm256_adds_epu8(start.supplied, supplyOf(1)); }
        start.balance = restLength - fillerCount * balances[1];

        chooseUsed(start, 0, [&] (const State& state) {
            search(state, 3, [&] (const State& next) { tasks.push_back(next); });
        });
    }

    std::atomic<size_t> taskIndex { 0 };
    const auto pick = [&] {
        for (size_t i; (i = taskIndex.fetch_add(1)) < tasks.size();) { search(tasks[i], -1, [] (const State&) {}); }
    };

    std::vector<std::thread> threads;
    for (unsigned i = 1; i < std::thread::hardware_concurrency(); i++) { threads.emplace_back(pick); }
    pick();
    for (auto& thread : threads) { thread.join(); }

    std::cout << "search complete: " << solutionCount << " solutions with counts up to " << numeralMax() << " in " << elapsed() << " seconds" << std::endl;
}

int main (int argc, char** argv) {
    if (argc < 2 || argc > 4) {
        std::cerr << "Usage: " << argv[0] << " <file with one numeral per line> [\"intro|last separator\"] [more letters]" << std::endl;
        return 1;
    }

    try {
        if (!std::setlocale(LC_CTYPE, "C.UTF-8")) { throw std::runtime_error("the locale C.UTF-8 is missing"); }
        readNumerals(argv[1]);
        if (argc > 2) { readSentence(argv[2]); }
        prepareLetters(argc > 3 ? argv[3] : "");
        prepareRanges();
        run();
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }
}
