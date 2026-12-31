// Looks for a letter order that keeps the search in template-fast.cpp small. Run it through tune.js
//
// It changes the order a bit, estimates how large the search would get and keeps the change if that helped
// (this is called hill climbing). To estimate the size it walks down the search tree at random: multiplying
// the number of valid choices met on the way tells how wide the tree is, if it looked the same everywhere.
// A single walk can be far off, but the average of many of them is a good guess.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <numeric>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include <immintrin.h>

// One byte per letter, as in template-fast.cpp; operators like + and > work on all of them at once
constexpr int lanes = 32;
using Bytes = uint8_t __attribute__((vector_size(lanes)));

using Order = std::vector<int>; // indices in `letters`

int letterCount, numeralCount;
std::vector<std::string> letters;
std::vector<std::vector<int>> signatures; // [numeral][letter]

// The search tree that belongs to an order of the letters
struct Tree {
    std::vector<int> maxInNumeral;   // [letter]
    std::vector<Bytes> supply;       // [numeral]: the letters it is written with
    std::vector<Bytes> most, fewest; // [rangeIndex(from, to)]: letters that a numeral from this range can supply
    std::vector<Bytes> counted;      // [depth]: 1 in all lanes that this letter counts for
    std::vector<Bytes> fixed;        // [depth]: 255 in all lanes that are settled once `depth` letters are chosen

    static int rangeIndex (int from, int to) { return from * numeralCount + to; }

    Tree (const Order& order) :
        maxInNumeral(letterCount),
        supply(numeralCount),
        most(numeralCount * numeralCount),
        fewest(numeralCount * numeralCount),
        counted(letterCount),
        fixed(letterCount + 1)
    {
        for (int i = 0; i < numeralCount; i++) {
            for (int j = 0; j < letterCount; j++) {
                supply[i][j] = signatures[i][order[j]];
                maxInNumeral[j] = std::max<int>(maxInNumeral[j], supply[i][j]);
            }
        }

        for (int j = 0; j < letterCount; j++) {
            counted[j][j] = 1;
            for (int depth = j + 1; depth <= letterCount; depth++) { fixed[depth][j] = 255; }
        }

        // Spare lanes hold totals: each of them tracks the sum of the first `length` letters
        for (int length = letterCount - 2, lane = letterCount; length >= 2 && lane < lanes; length--, lane++) {
            for (auto& numeral : supply) {
                for (int j = 0; j < length; j++) { numeral[lane] += numeral[j]; }
            }
            for (int j = 0; j < length; j++) { counted[j][lane] = 1; }
            for (int depth = length; depth <= letterCount; depth++) { fixed[depth][lane] = 255; }
        }

        for (int from = 0; from < numeralCount; from++) {
            Bytes max = supply[from], min = supply[from];
            for (int to = from; to < numeralCount; to++) {
                max = max > supply[to] ? max : supply[to];
                min = min < supply[to] ? min : supply[to];
                most[rangeIndex(from, to)] = max;
                fewest[rangeIndex(from, to)] = min;
            }
        }
    }

    // The counts to try for a letter that was already used `used` times when `depth` letters are chosen
    int lowest (int used) const { return used > 0 ? used + 1 : 0; } // one more, for itself
    int highest (int used, int letter, int depth) const {
        return std::min(numeralCount - 1, used + 1 + (letterCount - depth) * maxInNumeral[letter]);
    }

    // Tells if the numerals of the remaining letters can supply what the first `depth` letters still need
    bool isPossible (int depth, const Bytes& chosen, const Bytes& used) const {
        for (int j = 0; j < depth; j++) {
            if (used[j] > chosen[j]) { return false; }
        }

        std::array<int, lanes> from, to;
        for (int j = depth; j < letterCount; j++) {
            from[j] = lowest(used[j]);
            to[j] = highest(used[j], j, depth);
            if (from[j] >= numeralCount) { return false; }
        }

        const Bytes need = chosen - used;

        for (int round = 0; round < 3; round++) {
            Bytes max {}, min {};
            for (int j = depth; j < letterCount; j++) {
                max += most[rangeIndex(from[j], to[j])];
                min += fewest[rangeIndex(from[j], to[j])];
            }

            const auto wrong = reinterpret_cast<__m256i>(((need > max) | (need < min)) & fixed[depth]);
            if (!_mm256_testz_si256(wrong, wrong)) { return false; }

            // what was just found narrows down the counts of the remaining letters, so try again with that
            bool changed = false;
            for (int j = depth; j < letterCount; j++) {
                const int nextFrom = std::max(from[j], lowest(used[j] + min[j]));
                const int nextTo = std::min(to[j], used[j] + max[j] + 1);
                if (nextFrom > nextTo) { return false; }

                changed |= nextFrom != from[j] || nextTo != to[j];
                from[j] = nextFrom;
                to[j] = nextTo;
            }
            if (!changed) { break; }
        }

        return true;
    }

    // Estimates how many nodes the search visits before it gets to the letters that are looked up
    double estimateSize (int lookedUp, int walks, uint64_t seed) const {
        std::mt19937_64 random { seed };
        double size = 0;

        struct Choice { int count; Bytes chosen, used; };
        std::vector<Choice> choices;

        for (int walk = 0; walk < walks; walk++) {
            Bytes chosen {}, used {};
            double width = 1;

            for (int depth = 0; depth < letterCount - lookedUp; depth++) {
                choices.clear();
                for (int i = lowest(used[depth]); i <= highest(used[depth], depth, depth); i++) {
                    const Bytes nextChosen = chosen + counted[depth] * static_cast<uint8_t>(i);
                    const Bytes nextUsed = used + supply[i] + (i > 0 ? counted[depth] : Bytes {});
                    if (isPossible(depth + 1, nextChosen, nextUsed)) { choices.push_back({ i, nextChosen, nextUsed }); }
                }
                if (choices.empty()) { break; }

                width *= choices.size();
                size += width;

                const auto& choice = choices[random() % choices.size()];
                chosen = choice.chosen;
                used = choice.used;
            }
        }

        return size / walks;
    }
};

void readInput (const char* path) {
    std::ifstream input { path };
    input >> letterCount >> numeralCount;

    letters.resize(letterCount);
    for (auto& letter : letters) { input >> letter; }

    int span; // only used by the original search
    for (int j = 0; j < letterCount; j++) { input >> span; }

    signatures.assign(numeralCount, std::vector<int>(letterCount));
    for (auto& signature : signatures) {
        for (auto& count : signature) { input >> count; }
    }
}

Order findOrder (int lookedUp, double seconds, unsigned seed) {
    constexpr int walks = 1500;

    std::mt19937 random { seed };

    Order best(letterCount);
    std::iota(best.begin(), best.end(), 0);
    if (seed % 2 == 1) { std::reverse(best.begin(), best.end()); }
    if (seed > 2) { std::shuffle(best.begin(), best.end(), random); }

    double bestSize = Tree(best).estimateSize(lookedUp, walks, seed);

    const auto startTime = std::chrono::steady_clock::now();
    const auto elapsed = [&] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
    };

    for (int attempt = 0; elapsed() < seconds;) {
        const int from = random() % letterCount;
        const int to = random() % letterCount;
        if (from == to) { continue; }

        auto order = best;
        if (random() % 2 == 1) {
            std::swap(order[from], order[to]);
        } else {
            const int letter = order[from];
            order.erase(order.begin() + from);
            order.insert(order.begin() + to, letter);
        }

        const Tree tree { order };
        if (tree.estimateSize(lookedUp, walks, seed + attempt % 3) < bestSize) {
            // that could have been luck, so compare the two again with more walks
            const double size = tree.estimateSize(lookedUp, walks * 4, seed + 77);
            if (size < Tree(best).estimateSize(lookedUp, walks * 4, seed + 77)) {
                best = order;
                bestSize = size;
            }
        }
        attempt++;
    }

    return best;
}

int main (int argc, char** argv) {
    if (argc != 5) {
        std::cerr << "Usage: tune <input> <lookedUp> <seconds> <seed>" << std::endl;
        return 1;
    }

    readInput(argv[1]);
    const int lookedUp = std::stoi(argv[2]);
    const auto order = findOrder(lookedUp, std::stod(argv[3]), std::stoul(argv[4]));

    std::cout << Tree(order).estimateSize(lookedUp, 40000, 999) << " ";
    for (const int letter : order) { std::cout << letters[letter]; }
    std::cout << std::endl;
}
