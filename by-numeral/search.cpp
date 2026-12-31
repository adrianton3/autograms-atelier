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
// finding a good order takes longer than the search. This one chooses which numerals are used, from the highest one
// down, and doesn't care which letter gets which: with all numerals chosen, every letter can be counted, and those
// counts have to be exactly the chosen numerals.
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

constexpr int lettersMax = 30;
constexpr int numeralsMax = 250;
constexpr int endingsMax = 16;
constexpr int unusedLane = 31; // never a letter
constexpr size_t suppliesMax = 1 << 24; // 1 GB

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

// ---------------------------------------------------------------- what can still be supplied

// How often each letter is supplied by some number of numerals; `least` is 255 everywhere if there are no such numerals
struct Supply { Vec least, most; };

const Supply nothingPossible { _mm256_set1_epi8(-1), _mm256_setzero_si256() };

bool isPossible (const Supply& supply) { return _mm256_extract_epi8(supply.least, unusedLane) == 0; }

std::vector<Supply> supplies; // see getSupplies
int balanceMin, balanceMax;   // sums of balances that are in the table

// For numerals from 2 to `highest` with balances that add up to `balance`: [n] is what n of them supply
Supply* getSupplies (int highest, int balance) {
    const size_t row = static_cast<size_t>(highest) * (balanceMax - balanceMin + 1) + (balance - balanceMin);
    return &supplies[row * (letterCount() + 1)];
}

void prepareSupplies () {
    const int entriesMax = letterCount();
    balanceMin = std::min(0, entriesMax * *std::min_element(balances + 2, balances + numeralMax() + 1));

    // From some numeral on no balance is negative. The ones up to there can add up to at most entriesMax * balances[i].
    // The ones after it only make a sum higher, and they are chosen first, so what is left to do can only be higher than
    // that if it was from the start: because of the rest of the sentence, the endings and entries like "one x".
    int lastNegative = 0;
    for (int i = 2; i <= numeralMax(); i++) { if (balances[i] < 0) { lastNegative = i; } }
    balanceMax = restLength - std::min(balances[1], 0) * (letterCount() + moreCount());
    for (const auto& ending : endings) { balanceMax += ending.letterCount() * ending.length; }
    for (int i = 2; i <= lastNegative; i++) { balanceMax = std::max(balanceMax, entriesMax * balances[i]); }

    const size_t size = static_cast<size_t>(numeralMax() + 1) * (balanceMax - balanceMin + 1) * (entriesMax + 1);
    if (size > suppliesMax) { throw std::runtime_error("the numerals are too long, this would take too much memory"); }
    supplies.assign(size, nothingPossible);
    getSupplies(1, 0)[0] = { _mm256_setzero_si256(), _mm256_setzero_si256() };

    for (int i = 2; i <= numeralMax(); i++) {
        std::copy(getSupplies(i - 1, balanceMin), getSupplies(i, balanceMin), getSupplies(i, balanceMin));

        const int from = std::max(balanceMin, balanceMin + balances[i]), to = std::min(balanceMax, balanceMax + balances[i]);
        for (int n = 1; n <= entriesMax; n++) {
            for (int balance = from; balance <= to; balance++) {
                const auto& without = getSupplies(i, balance - balances[i])[n - 1];
                if (!isPossible(without)) { continue; }

                auto& with = getSupplies(i, balance)[n];
                with.least = _mm256_min_epu8(with.least, _mm256_adds_epu8(without.least, supplyOf(i)));
                with.most = _mm256_max_epu8(with.most, _mm256_adds_epu8(without.most, supplyOf(i)));
            }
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

struct State {
    Vec supplied;       // how often each letter appears in the rest of the sentence, the endings and the chosen numerals
    int balance;        // what the balances of the numerals that are still to be chosen have to add up to
    int left;           // how many of them there are
    int fillerCount;    // the number of entries like "one x"
    int chosenCount;
    uint8_t chosen[32]; // the numerals of all other entries, the highest one first
    uint8_t usedCounts[endingsMax]; // how many of the letters with each ending are used, without fillers
};

// Which letters appear at least this many times? One bit for each
uint32_t getAtLeast (Vec supplied, int count) {
    return _mm256_movemask_epi8(_mm256_cmpeq_epi8(_mm256_max_epu8(supplied, _mm256_set1_epi8(count)), supplied));
}

// Can this still turn out right with numerals up to `highest`?
bool isPromising (const State& state, int highest) {
    if (state.balance < balanceMin || state.balance > balanceMax) { return false; }

    const auto& left = getSupplies(highest, state.balance)[state.left];
    if (!isPossible(left)) { return false; }

    // Each letter appears between `least` and `most` times in the end. Its count is one higher, for the entry itself.
    const auto least = _mm256_adds_epu8(state.supplied, left.least);
    const auto most = _mm256_adds_epu8(state.supplied, left.most);

    // the right number of letters is used
    const auto isUsed = getAtLeast(least, 1), canBeUsed = getAtLeast(most, 1);
    for (size_t k = 0; k < endings.size(); k++) {
        if (std::popcount(isUsed & endings[k].mask) > state.usedCounts[k]) { return false; }
        if (std::popcount(canBeUsed & endings[k].mask) < state.usedCounts[k]) { return false; }
    }

    // from now on there won't be any numerals above the highest one
    const auto above = getAtLeast(least, highest);
    if (std::popcount(above) > state.chosenCount) { return false; }

    const auto& chosen = state.chosen;
    for (int i = 0; i < state.chosenCount; i++) {
        // not more letters with a higher count than there are higher numerals
        const bool isFirst = i == 0 || chosen[i] != chosen[i - 1];
        if (isFirst && std::popcount(getAtLeast(least, chosen[i])) > i) { return false; }

        // and enough letters that can get as far as this one
        const bool isLast = i == state.chosenCount - 1 || chosen[i] != chosen[i + 1];
        if (isLast && std::popcount(getAtLeast(most, chosen[i] - 1)) <= i) { return false; }
    }

    // letters that end up above the highest one have to end up at one of those that are chosen already
    if (above) {
        alignas(32) uint8_t from[32], to[32];
        _mm256_store_si256(reinterpret_cast<Vec*>(from), least);
        _mm256_store_si256(reinterpret_cast<Vec*>(to), most);

        for (auto rest = above; rest; rest &= rest - 1) {
            const int j = std::countr_zero(rest);
            if (std::none_of(chosen, chosen + state.chosenCount, [&] (int numeral) { return from[j] < numeral && numeral <= to[j] + 1; })) { return false; }
        }
    }

    return true;
}

// All numerals are chosen: do the letters appear that many times? Every selection of fillers is a solution, since those
// letters don't appear anywhere else. `moreLetters` can be a lot of letters, so for them only the first selection is
// written, not the ones with other letters instead.
void finish (const State& state) {
    if (state.chosenCount + state.fillerCount == 0) { return; }

    alignas(32) uint8_t supplied[32];
    _mm256_store_si256(reinterpret_cast<Vec*>(supplied), state.supplied);

    std::vector<int> counts, sorted, unused;
    for (int j = 0; j < letterCount(); j++) {
        counts.push_back(supplied[j] > 0 ? supplied[j] + 1 : 0);
        if (supplied[j] > 0) { sorted.push_back(counts[j]); } else { unused.push_back(j); }
    }
    std::sort(sorted.rbegin(), sorted.rend());
    if (!std::equal(sorted.begin(), sorted.end(), state.chosen, state.chosen + state.chosenCount)) { return; }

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

// Chooses the remaining numerals; calls callback(state) instead of going on once there are `depth` of them
template<typename T>
void search (const State& state, int depth, const T& callback) {
    if (state.left == 0) { return finish(state); }
    if (state.chosenCount == depth) { return callback(state); }

    const int highest = state.chosenCount > 0 ? state.chosen[state.chosenCount - 1] : numeralMax();
    for (int numeral = highest; numeral >= 2; numeral--) {
        State next = state;
        next.supplied = _mm256_adds_epu8(state.supplied, supplyOf(numeral));
        next.balance -= balances[numeral];
        next.left--;
        next.chosen[next.chosenCount++] = numeral;
        if (isPromising(next, numeral)) { search(next, depth, callback); }
    }
}

// Chooses how many letters with each ending are used, from `index` on, and calls callback(state) for all that could work
template<typename T>
void chooseUsed (State state, size_t index, const T& callback) {
    if (index == endings.size()) {
        const int unusedCount = letterCount() - state.left;
        if (state.fillerCount <= unusedCount + moreCount() && isPromising(state, numeralMax())) { callback(state); }
        return;
    }

    for (int count = 0; count <= endings[index].letterCount(); count++) {
        state.usedCounts[index] = count;
        chooseUsed(state, index + 1, callback);
        state.supplied = _mm256_adds_epu8(state.supplied, endings[index].supply);
        state.balance += endings[index].length;
        state.left++;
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
        prepareSupplies();
        run();
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }
}
