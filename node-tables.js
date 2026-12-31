'use strict'

// Usage: node node-tables.js [language] [start string]...
//
// Generates runner-tables.cpp and compiles it to tables.out
//
//   node node-tables.js romanian                             reflexicons
//   node node-tables.js english "This pangram contains|and"  autograms; | is where the list goes
//
// `./tables.out tune 60` looks for a better order of the letters for 60 seconds; if it finds one then add it
// to `tunings`. For slow languages it helps to do this a few times. Every thread makes its own tables, which
// can take a few GB of memory for languages with many letters.

const { execFileSync } = require('child_process')
const fs = require('fs')
const path = require('path')
const os = require('os')

const { prepare } = require('./src/runner/common')

// The order in which letters are searched. It only affects the speed, all solutions are found regardless.
const tunings = {
    danish: 'erogtdasynhfkilmjv',
    english: 'hgrxusivfownlyet',
    french: 'eraphtgvcuszfidnxoq',
    italian: 'voetrqunascdi',
    latin: 'pxeqsduinarvcmgto',
    romanian: 'zăcriuetpsașond',
    russian: 'етодьаярвсишпцмкныч',
    spanish: 'storaevlcinyhduzq',
    turkish: 'liıasyrkdebtmonzuşçüö',
}

function getOrder (language, letters) {
    const order = [...(tunings[language] ?? '')]
    const isComplete = [...order].sort().join() === [...letters].sort().join()

    // not tuned: most frequent letters first
    return isComplete ? order : [...letters].reverse()
}

function generateData ({ letters, signatures, countStartMin, countStartRest }, order, threadCount) {
    const indices = order.map((letter) => letters.indexOf(letter))
    const starts = countStartRest.map((rest) => indices.map((index) => countStartMin[index] + rest[index]))

    const stringifyRow = (row) => `    { ${row.join(', ')} },`
    const stringifyArray = (type, name, rows) => [
        `constexpr std::array<std::array<${type}, letterCount>, ${rows.length}> ${name} {{`,
        ...rows.map(stringifyRow),
        `}};`,
    ]

    return [
        `constexpr int letterCount = ${letters.length};`,
        `constexpr int numeralCount = ${signatures.length};`,
        `constexpr int threadCount = ${threadCount};`,
        `constexpr std::array<const char*, letterCount> letterNames { ${order.map((letter) => `"${letter}"`).join(', ')} };`,
        `constexpr std::array<int, letterCount> outputIndex { ${indices.join(', ')} };`,
        ...stringifyArray('uint8_t', 'signatures', signatures.map((signature) => indices.map((index) => signature[index]))),
        ...stringifyArray('int', 'starts', starts),
    ].join('\n')
}

function generateSource (data) {
    const template = fs.readFileSync(path.join(__dirname, 'static/template-tables.cpp'), 'utf-8')
    return template.replace('/*$data*/', () => data)
}

function compile (sourcePath, binaryPath) {
    execFileSync(
        'g++',
        [sourcePath, '-o', binaryPath, '-std=c++23', '-O3', '-march=native', '-pthread', '-Wall', '-Wextra'],
        { stdio: 'inherit' },
    )
}

function main () {
    const [language = 'romanian', ...startStrings] = process.argv.slice(2)
    const threadCount = os.cpus().length

    const { alphabet, numerals } = require(`./languages/${language}`)

    // fudge does not matter here: nothing is cut off
    const prepared = prepare(alphabet, numerals, startStrings, 10)
    const order = getOrder(language, prepared.letters)

    const sourcePath = path.join(__dirname, 'runner-tables.cpp')
    fs.writeFileSync(sourcePath, generateSource(generateData(prepared, order, threadCount)))
    compile(sourcePath, path.join(__dirname, 'tables.out'))
}

if (require.main === module) {
    main()
}

Object.assign(module.exports, { getOrder, generateData, generateSource, compile })
