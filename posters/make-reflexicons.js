'use strict'

// Usage: npm run build && node posters/make-reflexicons.js
//
// Looks for the reflexicons without fillers in all languages and writes them to reflexicons.js, for the text under the trees.

const { execFileSync } = require('child_process')
const fs = require('fs')
const os = require('os')
const path = require('path')

const root = path.join(__dirname, '..')

// How many there should be
const [, trees] = fs.readFileSync(path.join(root, 'trees.html'), 'utf-8').match(/^const DATA = (\[.*\]);$/m)

function findReflexicons (language) {
    const ownEndings = path.join(root, 'endings', `${language}.js`)
    const hasEndings = fs.existsSync(ownEndings)
    const { alphabet, numerals, endings = {} } = require(hasEndings ? ownEndings : path.join(root, 'languages', `${language}.js`))
    const letters = [...alphabet]

    const write = (letter, count) => {
        const numeral = numerals[count]
        if (!hasEndings) { return numeral.includes('@') ? numeral.replace('@', letter) : `${numeral} ${letter}` }
        const [ending = ''] = Object.entries(endings).find(([, letters]) => letters.includes(letter)) ?? []
        return `${numeral} ${letter}${ending}`
    }

    // every entry that there can be, those with a count of 1 are fillers
    const entries = new Map()
    letters.forEach((letter, index) => {
        for (let count = 2; count < numerals.length; count++) { entries.set(write(letter, count).normalize('NFC'), { index, letter, count }) }
    })

    const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'autograms-posters-'))
    try {
        const listPath = path.join(directory, 'numerals.txt')
        fs.writeFileSync(listPath, execFileSync('node', [path.join(root, 'by-numeral/list.js'), language]))
        const output = execFileSync(path.join(root, 'by-numeral/search.out'), [listPath], { encoding: 'utf-8', maxBuffer: 2 ** 28 })

        return output.normalize('NFC').split('\n')
            .map((line) => line.split(', '))
            .filter((texts) => texts.every((text) => entries.has(text)))
            .map((texts) => texts.sort((a, b) => entries.get(a).index - entries.get(b).index))
            .map((texts) => {
                const all = texts.join(', ')
                // these may end up on a wall, so count the letters once more
                texts.map((text) => entries.get(text)).forEach(({ letter, count }) => {
                    const found = [...all].filter((char) => (letters.includes(char) ? char : char.normalize('NFD')[0]) === letter).length
                    if (found !== count) { throw new Error(`${language}: ${found} times ${letter} instead of ${count} in "${all}"`) }
                })
                return all
            })
            .sort((a, b) => b.length - a.length)
    } finally {
        fs.rmSync(directory, { recursive: true })
    }
}

const reflexicons = {}
for (const { name, pure } of JSON.parse(trees)) {
    reflexicons[name] = findReflexicons(name.toLowerCase())
    if (reflexicons[name].length !== pure) { throw new Error(`${name}: found ${reflexicons[name].length}, but there are ${pure} in trees.html`) }
    console.log(`${name}: ${pure}`)
}

fs.writeFileSync(path.join(__dirname, 'reflexicons.js'),
    `// Made by make-reflexicons.js, the longest ones first\nconst reflexicons = ${JSON.stringify(reflexicons, null, 4)}\n`)
