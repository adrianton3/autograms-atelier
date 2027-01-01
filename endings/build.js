'use strict'

// Finds all reflexicons in languages where the ending depends on the letter. The other ones are in ../languages,
// use ../node-fast.js for them.
//
// Usage: node endings/build.js [dutch | estonian | finnish | swedish] && ./endings/search.out

const { execFileSync } = require('child_process')
const fs = require('fs')
const path = require('path')
const os = require('os')

// Same as in ../node-fast.js; these only affect the speed, all solutions are found regardless
const tunings = {
    dutch: { order: 'lisgetnchvjzadfwr', lookedUp: 8, provenUntil: 4 },
    estonian: { order: 'sdtlukmiaüonevh', lookedUp: 6, provenUntil: 4 },
    finnish: { order: 'äkitasemnlyoujdhv', lookedUp: 7, provenUntil: 5 },
    swedish: { order: 'tanervåfyouxjsilmg', lookedUp: 6, provenUntil: 4 },
}

// Which letters are used by the numerals and endings, and how many of each
function prepare ({ alphabet, endings, numerals }) {
    const count = (string, letter) => [...string].filter((char) => char === letter).length

    // the ending of a letter that is not used does not matter
    let letters = new Set(numerals.join(''))
    for (let size = 0; size < letters.size;) {
        size = letters.size
        Object.entries(endings).forEach(([ending, kind]) => {
            if ([...kind].some((letter) => letters.has(letter))) { letters = new Set([...letters, ...ending]) }
        })
    }

    return {
        letters: [...alphabet].filter((letter) => letters.has(letter)),
        kinds: Object.entries(endings).filter(([, kind]) => [...kind].some((letter) => letters.has(letter))),
        count,
    }
}

function generateData (language, { letters, kinds, count }, { order, lookedUp, provenUntil }, threadCount) {
    const array = (type, name, values) => `constexpr std::array<${type}, ${values.length}> ${name} { ${values.join(', ')} };`
    const table = (name, strings) => [
        `constexpr std::array<std::array<uint8_t, letterCount>, ${strings.length}> ${name} {{`,
        ...strings.map((string) => `    { ${order.map((letter) => count(string, letter)).join(', ')} },`),
        `}};`,
    ]
    const quote = (string) => `"${string}"`

    return [
        `constexpr int letterCount = ${order.length};`,
        `constexpr int numeralCount = ${language.numerals.length};`,
        `constexpr int kindCount = ${kinds.length};`,
        `constexpr int lookedUp = ${lookedUp};`,
        `constexpr int provenUntil = ${provenUntil};`,
        `constexpr int threadCount = ${threadCount};`,
        array('int', 'kindOf', order.map((letter) => kinds.findIndex(([, kind]) => kind.includes(letter)))),
        ...table('numeralLetters', language.numerals),
        ...table('endingLetters', kinds.map(([ending]) => ending)),
        array('int', 'printOrder', letters.map((letter) => order.indexOf(letter))),
        array('const char*', 'letterNames', order.map(quote)),
        array('const char*', 'numeralNames', language.numerals.map(quote)),
        array('const char*', 'endingNames', kinds.map(([ending]) => quote(ending))),
    ].join('\n')
}

function getTuning (name, letters) {
    const { order, lookedUp, provenUntil = 0 } = tunings[name] ?? { order: letters.join(''), lookedUp: 6 }
    if ([...order].sort().join() !== [...letters].sort().join()) { throw new Error(`the order for ${name} has the wrong letters`) }
    return { order: [...order], lookedUp, provenUntil }
}

function generateSource (language, tuning, threadCount) {
    const template = fs.readFileSync(path.join(__dirname, 'template.cpp'), 'utf-8')
    return template.replace('/*$data*/', () => generateData(language, prepare(language), tuning, threadCount))
}

function compile (sourcePath, binaryPath) {
    execFileSync(
        'g++',
        [sourcePath, '-o', binaryPath, '-std=c++23', '-O3', '-march=native', '-pthread', '-Wall', '-Wextra'],
        { stdio: 'inherit' },
    )
}

function main () {
    const name = process.argv[2] ?? 'finnish'
    const language = require(`./${name}`)
    const tuning = getTuning(name, prepare(language).letters)

    const sourcePath = path.join(__dirname, 'search.cpp')
    fs.writeFileSync(sourcePath, generateSource(language, tuning, os.cpus().length))
    compile(sourcePath, path.join(__dirname, 'search.out'))
}

if (require.main === module) {
    main()
}

Object.assign(module.exports, { prepare, getTuning, generateSource, compile })
