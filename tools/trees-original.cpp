// Estimates how wide the search tree of the original algorithm (node-cpp.js) is at every level.
// It walks down the tree at random; multiplying the number of valid choices met on the way gives an
// estimate for the width, and averaging lots of walks makes it a good one. Run it through trees.js
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

int main (int, char** argv) {
    std::ifstream input { argv[1] };
    std::mt19937_64 random { std::stoull(argv[2]) };
    const double seconds = std::stod(argv[3]);

    int letterCount, numeralCount;
    input >> letterCount >> numeralCount;

    std::string letter;
    for (int j = 0; j < letterCount; j++) { input >> letter; }

    std::vector<int> spanForIndex(letterCount);
    for (auto& span : spanForIndex) { input >> span; }

    std::vector<std::vector<int>> signatures(numeralCount, std::vector<int>(letterCount));
    for (auto& signature : signatures) {
        for (auto& count : signature) { input >> count; }
    }

    // only for languages where the ending depends on the letter; the others do not have this part
    std::vector<std::vector<int>> endings(letterCount, std::vector<int>(letterCount));
    for (auto& ending : endings) {
        for (auto& count : ending) { input >> count; }
    }

    std::vector<double> width(letterCount);
    std::vector<int> solution(letterCount), sum(letterCount), choices;
    long walks = 0;

    const auto start = std::chrono::steady_clock::now();
    const auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); };

    for (; walks % 1024 != 0 || elapsed() < seconds; walks++) {
        std::fill(sum.begin(), sum.end(), 0);
        double estimate = 1;

        for (int index = 0; index < letterCount; index++) {
            choices.clear();
            const int max = std::min(sum[index] + spanForIndex[index], numeralCount - 1);

            for (int i = sum[index]; i <= max; i++) {
                solution[index] = i;
                bool valid = true;
                for (int j = 0; j <= index && valid; j++) {
                    const int itself = j == index && i > 0;
                    const int ending = i > 1 ? endings[index][j] : 0;
                    valid = sum[j] + signatures[i][j] + ending + itself <= solution[j];
                }
                if (valid) { choices.push_back(i); }
            }

            if (choices.empty()) { break; }

            estimate *= choices.size();
            width[index] += estimate;

            const int choice = choices[random() % choices.size()];
            solution[index] = choice;
            for (int j = 0; j < letterCount; j++) { sum[j] += signatures[choice][j] + (choice > 1 ? endings[index][j] : 0); }
            if (choice > 0) { sum[index]++; }
        }
    }

    for (const auto total : width) { std::cout << total / walks << " "; }
    std::cout << std::endl;
}
