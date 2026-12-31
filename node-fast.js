'use strict'

// Usage: node node-fast.js [language]
// Generates runner-fast.cpp and compiles it to fast.out

const { execFileSync } = require('child_process')
const fs = require('fs')
const path = require('path')
const os = require('os')

const { prepare } = require('./src/runner/common')

// The order in which letters are searched and how many of the last ones are looked up instead.
// Found with tools/tune.js; these only affect the speed, all solutions are found regardless.
const tunings = {
    english: { order: 'xohvysrwgenftuli', lookedUp: 5 },
    french: { order: 'cfhpvoadeuisrqngzxt', lookedUp: 6 },
    italian: { order: 'srdvoqeicatnu', lookedUp: 4 },
    latin: { order: 'xpvqasodngecumrti', lookedUp: 6 },
    romanian: { order: 'ătușircepzaosnd', lookedUp: 6 },
}

function getTuning (language, letters) {
    const tuning = tunings[language]

    if (tuning != null && [...tuning.order].sort().join() === [...letters].sort().join()) {
        return { order: [...tuning.order], lookedUp: tuning.lookedUp }
    }

    // not tuned: most frequent letters first
    return { order: [...letters].reverse(), lookedUp: Math.max(1, Math.min(5, letters.length - 5)) }
}

function generateData ({ letters, signatures, countStartMin, countStartRest }, { order, lookedUp }, threadCount) {
    const indices = order.map((letter) => letters.indexOf(letter))
    const starts = countStartRest.map((rest) => indices.map((index) => countStartMin[index] + rest[index]))

    const stringifyRow = (row) => `    { ${row.join(', ')} },`
    const stringifyArray = (type, name, rows) => [
        `constexpr std::array<std::array<${type}, letterCount>, ${rows.length}> ${name} {{`,
        ...rows.map(stringifyRow),
        `}};`,
    ]

    return [
        `// letters: ${order.join(' ')}`,
        `constexpr int letterCount = ${letters.length};`,
        `constexpr int numeralCount = ${signatures.length};`,
        `constexpr int lookedUp = ${lookedUp};`,
        `constexpr int threadCount = ${threadCount};`,
        `constexpr std::array<int, letterCount> outputIndex { ${indices.join(', ')} };`,
        ...stringifyArray('uint8_t', 'signatures', signatures.map((signature) => indices.map((index) => signature[index]))),
        ...stringifyArray('int', 'starts', starts),
    ].join('\n')
}

function generateSource (data) {
    const template = fs.readFileSync(path.join(__dirname, 'static/template-fast.cpp'), 'utf-8')
    return template.replace('/*$data*/', () => data)
}

function main () {
    const parameters = {
        language: process.argv.length > 2 ? process.argv[2] : 'romanian',
        startStrings: [],
        threadCount: os.cpus().length,
    }

    const { alphabet, numerals } = require(`./languages/${parameters.language}`)

    // fudge does not matter here: nothing is cut off
    const prepared = prepare(alphabet, numerals, parameters.startStrings, 10)
    const tuning = getTuning(parameters.language, prepared.letters)

    const sourcePath = path.join(__dirname, 'runner-fast.cpp')
    const binaryPath = path.join(__dirname, 'fast.out')

    fs.writeFileSync(sourcePath, generateSource(generateData(prepared, tuning, parameters.threadCount)))

    execFileSync(
        'g++',
        [sourcePath, '-o', binaryPath, '-std=c++23', '-O3', '-march=native', '-pthread', '-Wall', '-Wextra'],
        { stdio: 'inherit' },
    )
}

if (require.main === module) {
    main()
}

Object.assign(module.exports, { getTuning, generateData, generateSource })
