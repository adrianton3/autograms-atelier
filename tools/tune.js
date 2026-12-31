'use strict'

// Usage: node tools/tune.js <language> [lookedUp = 6] [seconds = 14]
//
// Looks for letter orders that make the search in node-fast.js quick. Prints the best orders found,
// smallest estimated search first; time the top 2-3 for real by adding them to `tunings` in node-fast.js.
//
// The estimate does not include building the lookup table. If that is slow (or eats up all the memory)
// then the last `lookedUp` letters have high counts: pick another order or a smaller `lookedUp`.
//
// It also does not know about the balances and the proven limits in template-fast.cpp, which make the real
// search smaller, for some languages by a lot.

const { execFile, execFileSync } = require('child_process')
const { promisify } = require('util')
const fs = require('fs')
const path = require('path')
const os = require('os')

const { prepare } = require('../src/runner/common')

const execFileAsync = promisify(execFile)

function generateInput ({ letters, signatures, spanForIndex }) {
    return [
        `${letters.length} ${signatures.length}`,
        letters.join(' '),
        spanForIndex.join(' '),
        ...signatures.map((signature) => signature.join(' ')),
    ].join('\n')
}

async function main () {
    const [language, lookedUp = '6', seconds = '14'] = process.argv.slice(2)

    if (language == null) {
        console.error('Usage: node tools/tune.js <language> [lookedUp = 6] [seconds = 14]')
        process.exitCode = 1
        return
    }

    const { alphabet, numerals } = require(`../languages/${language}`)

    const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'autograms-tune-'))

    try {
        const inputPath = path.join(directory, 'input.dat')
        const binaryPath = path.join(directory, 'tune')

        fs.writeFileSync(inputPath, generateInput(prepare(alphabet, numerals, [], 10)))
        execFileSync(
            'g++',
            [path.join(__dirname, 'tune.cpp'), '-o', binaryPath, '-std=c++20', '-O3', '-march=native'],
            { stdio: 'inherit' },
        )

        // every run starts from a different order
        const seeds = Array.from({ length: Math.min(8, os.cpus().length) }, (_, index) => index + 1)
        const outputs = await Promise.all(seeds.map((seed) =>
            execFileAsync(binaryPath, [inputPath, lookedUp, seconds, String(seed)])
        ))

        outputs
            .map(({ stdout }) => stdout.trim().split(' '))
            .map(([size, order]) => ({ size: Number(size), order }))
            .sort((a, b) => a.size - b.size)
            .forEach(({ size, order }) => {
                console.log(`${size.toExponential(1)} nodes   { order: '${order}', lookedUp: ${lookedUp} }`)
            })
    } finally {
        fs.rmSync(directory, { recursive: true })
    }
}

if (require.main === module) {
    main()
}

Object.assign(module.exports, { generateInput })
