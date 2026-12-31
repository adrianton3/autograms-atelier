'use strict'

// Usage: node tools/trees.js [language ...]
//
// Draws the search trees of the given languages (all of them by default) into trees.html
// Trees that were put there by ../endings/tree.js are kept.
//
// Every search runs twice: once to count the nodes and once more to record the branches that are large
// enough to be drawn. A search that takes longer than `secondsMax` is stopped and its language is left out.

const { execFile } = require('child_process')
const { promisify } = require('util')
const fs = require('fs')
const path = require('path')
const os = require('os')

const { prepare } = require('../src/runner/common')
const { getTuning, generateData, generateSource } = require('../node-fast')
const { generateInput } = require('./tune')

const execFileAsync = promisify(execFile)

const compilingMax = 4 // at the same time, each of them needs about 400 MB
const secondsMax = 30
const samplingSeconds = 6
const samplingRuns = 3
const branchesMax = 15000 // per level; anything smaller than 1/15000 of the tree is drawn as leaves
const fudge = 10 // same as in node-cpp.js

const root = path.join(__dirname, '..')
const threadCount = os.cpus().length

// Turns the source of the search into one that also measures the size of every subtree.
// This also works for ../endings/template.cpp
function addRecording (source, runCall = 'run(starts[0]);') {
    const replace = (from, to) => {
        if (source.split(from).length !== 2) {
            throw new Error(`the search has changed, tools/trees.js needs to be updated. Could not find:\n${from}`)
        }
        source = source.replace(from, () => to)
    }

    replace('std::mutex outputMutex;', `
std::mutex outputMutex;

struct Size {
    uint64_t nodes, solutions, pure; // pure: solutions without fillers

    Size& operator+= (const Size& other) {
        nodes += other.nodes;
        solutions += other.solutions;
        pure += other.pure;
        return *this;
    }
};
struct Branch { Size size; int depth; std::array<uint8_t, searched> path; };

uint64_t nodesMin = ~uint64_t { 0 }; // branches with fewer nodes are only recorded if they have solutions
uint64_t levels[searched + 1];
std::vector<Branch> branches;

thread_local uint64_t ownSolutions, ownPure;
thread_local uint64_t ownLevels[searched + 1];
thread_local std::vector<Branch> ownBranches;
thread_local std::array<uint8_t, searched> path;

void record (int depth, Size size) {
    if (size.nodes >= nodesMin || size.solutions > 0) { ownBranches.push_back({ size, depth, path }); }
}

void mergeRecorded () {
    std::scoped_lock lock { outputMutex };
    branches.insert(branches.end(), ownBranches.begin(), ownBranches.end());
    ownBranches.clear();
    for (int i = 0; i <= searched; i++) { levels[i] += std::exchange(ownLevels[i], 0); }
}`)

    // count the solutions instead of printing them
    const printFrom = source.indexOf('    std::scoped_lock lock { outputMutex };\n    solutionCount++;')
    // a letter that is there only once is a filler ("one x"): it does not appear anywhere but in its own entry
    replace(source.slice(printFrom, source.indexOf('\n}\n', printFrom)), `    ownSolutions++;
    if (std::none_of(solution, solution + letterCount, [] (auto count) { return count == 1; })) { ownPure++; }`)

    // search () returns the number of nodes it went through
    replace('void search (Vec solution', 'uint64_t search (Vec solution')
    replace('    const int countFrom = limits.zero.at[depth] ? 0 : countMin;', `    const int countFrom = limits.zero.at[depth] ? 0 : countMin;
    uint64_t nodes = 0;`)
    replace('            auto nextLimits = limits;', `            auto nextLimits = limits;
            path[depth] = i;
            const auto solutionsBefore = ownSolutions, pureBefore = ownPure;`)
    replace('            lookup(nextSolution, nextSum, keys[i]);', `            path[depth] = i;
            const auto solutionsBefore = ownSolutions, pureBefore = ownPure;
            lookup(nextSolution, nextSum, keys[i]);
            ownLevels[searched]++;
            nodes++;
            if (ownSolutions > solutionsBefore) { record(searched, { 1, ownSolutions - solutionsBefore, ownPure - pureBefore }); }`)
    replace('                prefixes.push_back({ nextSolution, nextSum, nextLimits });', `                prefixes.push_back({ nextSolution, nextSum, nextLimits, path });
                ownLevels[next]++;`)
    replace(`                search<next, collectPrefixes>(nextSolution, nextSum, nextLimits);
            }
        }
    }
`, `                const auto size = 1 + search<next, collectPrefixes>(nextSolution, nextSum, nextLimits);
                ownLevels[next]++;
                nodes += size;
                if constexpr (!collectPrefixes) { record(next, { size, ownSolutions - solutionsBefore, ownPure - pureBefore }); }
            }
        }
    }
    return nodes;
`)

    // branches above the point where the work is split between threads are put together afterwards
    replace('struct Prefix { Vec solution, sum; Limits limits; };',
        'struct Prefix { Vec solution, sum; Limits limits; std::array<uint8_t, searched> path; };')
    replace('    std::atomic<size_t> prefixIndex { 0 };', `    std::atomic<size_t> prefixIndex { 0 };
    std::vector<Size> sizes(prefixes.size());`)
    replace('if (index >= prefixes.size()) { return; }', 'if (index >= prefixes.size()) { mergeRecorded(); return; }')
    replace('            auto& prefix = prefixes[index];', `            auto& prefix = prefixes[index];
            sizes[index] = { 1, 0, 0 }; // stays like this if there turns out to be nothing after it`)
    replace('            search<splitDepth, false>(prefix.solution, prefix.sum, prefix.limits);', `            path = prefix.path;
            const auto solutionsBefore = ownSolutions, pureBefore = ownPure;
            const auto nodes = 1 + search<splitDepth, false>(prefix.solution, prefix.sum, prefix.limits);
            sizes[index] = { nodes, ownSolutions - solutionsBefore, ownPure - pureBefore };`)
    replace('    for (auto& thread : threads) { thread.join(); }', `    for (auto& thread : threads) { thread.join(); }

    for (int depth = 1; depth <= splitDepth; depth++) {
        for (size_t from = 0, to = 0; from < prefixes.size(); from = to) {
            path = prefixes[from].path;
            Size size {};
            while (to < prefixes.size() && std::equal(path.begin(), path.begin() + depth, prefixes[to].path.begin())) {
                size += sizes[to];
                to++;
            }
            record(depth, size);
        }
    }
    mergeRecorded();`)

    // first line: nodes per level; then one line per branch, parents before their children
    return `${source.slice(0, source.indexOf('int main () {'))}int main (int argc, char** argv) {
    if (argc > 1) { nodesMin = std::stoull(argv[1]); }
    ${runCall}

    for (int i = 1; i <= searched; i++) { std::cout << levels[i] << " "; }
    std::cout << "\\n";

    if (argc <= 1) { return 0; }

    std::sort(branches.begin(), branches.end(), [] (const auto& a, const auto& b) {
        const auto order = std::lexicographical_compare_three_way(
            a.path.begin(), a.path.begin() + a.depth, b.path.begin(), b.path.begin() + b.depth);
        return order < 0;
    });
    for (const auto& [size, depth, path] : branches) {
        std::cout << depth << " " << int { path[depth - 1] } << " " << size.nodes << " " << size.solutions << " " << size.pure << "\\n";
    }
}
`
}

const parseNumbers = (line) => line.trim().split(' ').map(Number)

async function compile (sourcePath, binaryPath) {
    await execFileAsync('g++', [sourcePath, '-o', binaryPath, '-std=c++23', '-O3', '-march=native', '-pthread'])
}

async function search (binaryPath, args) {
    const { stdout } = await execFileAsync(binaryPath, args, { timeout: secondsMax * 1000, maxBuffer: 2 ** 30 })
    return stdout.trim().split('\n')
}

async function build (language, directory) {
    const { alphabet, numerals } = require(`../languages/${language}`)
    const prepared = prepare(alphabet, numerals, [], fudge)
    const tuning = getTuning(language, prepared.letters)

    const searchPath = path.join(directory, language)
    const inputPath = path.join(directory, `${language}.dat`)

    fs.writeFileSync(`${searchPath}.cpp`, addRecording(generateSource(generateData(prepared, tuning, threadCount))))
    fs.writeFileSync(inputPath, generateInput(prepared))
    await compile(`${searchPath}.cpp`, searchPath)

    return { language, order: tuning.order.join(''), searchPath, inputPath }
}

async function sampleOriginal (samplerPath, { inputPath }) {
    const seeds = Array.from({ length: samplingRuns }, (_, index) => String(index + 1))
    const outputs = await Promise.all(seeds.map((seed) => execFileAsync(samplerPath, [inputPath, seed, String(samplingSeconds)])))
    const runs = outputs.map(({ stdout }) => parseNumbers(stdout))

    return runs[0].map((_, level) => Number((runs.reduce((sum, run) => sum + run[level], 0) / samplingRuns).toPrecision(3)))
}

async function recordTree ({ language, order, searchPath }, old) {
    const levels = parseNumbers((await search(searchPath, []))[0])
    const total = levels.reduce((sum, count) => sum + count, 0)

    const [, ...lines] = await search(searchPath, [String(Math.max(2, Math.round(total / branchesMax)))])
    return describeTree(language, order, levels, lines.map(parseNumbers), old)
}

// What the page needs to know about a tree
function describeTree (language, order, levels, branches, old) {
    const sumOf = (column) => branches.reduce((sum, branch) => branch[0] === 1 ? sum + branch[column] : sum, 0)

    return {
        name: language[0].toUpperCase() + language.slice(1),
        order,
        total: levels.reduce((sum, count) => sum + count, 0),
        levels,
        old,
        sols: sumOf(3),
        pure: sumOf(4),
        nodes: branches.map((branch) => branch.map((value) => value.toString(36)).join(',').replace(/(,0)+$/, '')).join(';'),
    }
}

// Puts the trees in the page, next to the ones already there that pass `isKept`
function writePage (trees, isKept) {
    const pagePath = path.join(root, 'trees.html')
    const page = fs.existsSync(pagePath) ? fs.readFileSync(pagePath, 'utf-8') : ''
    const [, data = '[]'] = page.match(/^const DATA = (\[.*\]);$/m) ?? []

    const all = [...trees, ...JSON.parse(data).filter(isKept)].sort((a, b) => a.name < b.name ? -1 : 1)

    const template = fs.readFileSync(path.join(__dirname, 'trees-template.html'), 'utf-8')
    fs.writeFileSync(pagePath, template.replace('/*DATA*/', () => JSON.stringify(all)))
    console.log('done, open trees.html')
}

async function main () {
    const available = fs.readdirSync(path.join(root, 'languages')).map((name) => path.basename(name, '.js'))
    const languages = process.argv.length > 2 ? process.argv.slice(2) : available

    const unknown = languages.filter((language) => !available.includes(language))
    if (unknown.length > 0) {
        console.error(`Unknown language: ${unknown.join(', ')}. Available: ${available.join(', ')}`)
        process.exitCode = 1
        return
    }

    const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'autograms-trees-'))

    try {
        console.log('compiling...')
        const samplerPath = path.join(directory, 'original')
        await compile(path.join(__dirname, 'trees-original.cpp'), samplerPath)
        const builds = []
        for (let i = 0; i < languages.length; i += compilingMax) {
            const batch = languages.slice(i, i + compilingMax)
            builds.push(...await Promise.all(batch.map((language) => build(language, directory))))
        }

        console.log('sampling the original search...')
        const olds = await Promise.all(builds.map((built) => sampleOriginal(samplerPath, built)))

        // one at a time, each of them uses all threads
        const trees = []
        for (const [index, built] of builds.entries()) {
            try {
                const tree = await recordTree(built, olds[index])
                console.log(`${built.language}: ${tree.total} nodes, ${tree.sols} reflexicons, ${tree.pure} without fillers`)
                trees.push(tree)
            } catch (error) {
                if (!error.killed) { throw error }
                console.error(`${built.language}: left out, the search takes more than ${secondsMax} seconds (see secondsMax)`)
            }
        }

        if (trees.length === 0) {
            process.exitCode = 1
            return
        }

        writePage(trees, ({ name }) => !available.includes(name.toLowerCase()))
    } finally {
        fs.rmSync(directory, { recursive: true })
    }
}

if (require.main === module) {
    main()
}

Object.assign(module.exports, { branchesMax, fudge, addRecording, parseNumbers, compile, sampleOriginal, describeTree, writePage })
