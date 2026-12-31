'use strict'

// Usage: node tools/numerals.js [language ...]
//
// Tells whether a language has enough numerals to be sure that no reflexicon is missed,
// and up to where to add more if it does not.
//
// In a reflexicon the counts add up to the number of letters written. Every entry has a balance: its count
// minus the letters it takes to write it. "three e's" is at 3 - 7 = -4 while "forty e's" is at 40 - 7 = 33.
// All balances together have to be 0, so a high count is only possible if enough other entries make up for it,
// and those also have to supply the letter that is counted.
//
// This is about reflexicons only: the letters of an intro shift the balance.

const fs = require('fs')
const path = require('path')

const { prepare } = require('../src/runner/common')

// What is assumed about numerals that are not in the list. Their length grows like a logarithm: they are at
// most 50% longer than the longest one in the list, plus once more that length whenever the value doubles.
// The same goes for how many times they contain a letter, with 2 more to spare: "forty-one" is the first one
// in English with two o's. This holds for the numerals up to 199 in all languages available here, no matter
// where the list is cut off, as long as it goes up to `listedMin`: German gets a lot longer from 21 on.
const growth = (value, listed) => 1.5 + Math.log2(value / listed)
const guessMax = (max, value, listed) => Math.floor(max * growth(value, listed))
const spareLetters = 2
const listedMin = 21
const newLettersMax = 3 // letters that are missing in the list; up to 21 Danish lacks u, h and d

const sum = (values) => values.reduce((a, b) => a + b, 0)

// most[b]: how many times a letter can be supplied by `entryCount` entries with a total balance of b - offset
function getMostSupplied (options, entryCount, offset) {
    const size = 2 * offset + 1
    let most = new Array(size).fill(-Infinity)
    most[offset] = 0

    for (let entry = 0; entry < entryCount; entry++) {
        const next = new Array(size).fill(-Infinity)
        most.forEach((supplied, index) => {
            if (supplied === -Infinity) { return }
            options.forEach(({ balance, supply }) => {
                const target = index + balance
                if (target >= 0 && target < size) { next[target] = Math.max(next[target], supplied + supply) }
            })
        })
        most = next
    }

    return most
}

// signatures[value][letter]: how many times a numeral contains a letter; signatures[0] is empty
function analyze (signatures) {
    const listed = signatures.length
    const letterCount = signatures[0].length

    const lengths = signatures.map((signature) => sum([...signature]))
    const lengthMax = Math.max(...lengths)
    const balances = lengths.map((length, value) => value > 0 ? value - length - 1 : 0)
    const balanceMin = Math.min(...balances)

    // the lowest possible balance of a numeral that is not in the list
    const guessBalance = (value) => value - guessMax(lengthMax, value, listed) - 1

    const entryCountMax = letterCount + newLettersMax
    const lowest = Math.min(balanceMin, guessBalance(listed))
    const offset = (entryCountMax + 1) * Math.max(1, -lowest)

    // from here on no entries can make up for such a high count, whatever letters they supply
    const unlisted = []
    for (let value = listed; guessBalance(value) <= offset; value++) { unlisted.push(value) }

    let highest = 0 // highest count that cannot be ruled out using only the numerals in the list
    let undecided = 0 // same for the ones that are not in the list; 0 if all of them are ruled out

    for (let letter = 0; letter < letterCount; letter++) {
        const supplies = signatures.map((signature) => signature[letter])
        const supplyMax = Math.max(...supplies)
        const guessSupply = (value) => guessMax(supplyMax + spareLetters, value, listed)

        const known = signatures.map((_, value) => ({ balance: balances[value], supply: supplies[value] }))
        const guessed = unlisted.map((value) => ({ balance: guessBalance(value), supply: guessSupply(value) }))

        const mostKnown = getMostSupplied(known, letterCount - 1, offset)
        known.forEach(({ balance, supply }, value) => {
            if (value > 0 && mostKnown[offset - balance] + supply >= value - 1) { highest = Math.max(highest, value) }
        })

        // guessed balances are only lower bounds, so anything up to the needed balance will do
        const mostGuessed = getMostSupplied([...known, ...guessed], entryCountMax - 1, offset)
        guessed.forEach(({ balance, supply }, index) => {
            const most = Math.max(...mostGuessed.slice(0, offset - balance + 1))
            if (most + supply >= unlisted[index] - 1) { undecided = Math.max(undecided, unlisted[index]) }
        })
    }

    return { last: listed - 1, highest, undecided }
}

function main () {
    const available = fs.readdirSync(path.join(__dirname, '../languages')).map((name) => path.basename(name, '.js'))
    const languages = process.argv.length > 2 ? process.argv.slice(2) : available

    const unknown = languages.filter((language) => !available.includes(language))
    if (unknown.length > 0) {
        console.error(`Unknown language: ${unknown.join(', ')}. Available: ${available.join(', ')}`)
        process.exitCode = 1
        return
    }

    languages.forEach((language) => {
        const { alphabet, numerals } = require(`../languages/${language}`)

        if (numerals.length <= listedMin) {
            console.log(`${language}: goes up to ${numerals.length - 1}. Add numerals up to at least ${listedMin} first`)
            return
        }

        const { last, highest, undecided } = analyze(prepare(alphabet, numerals, [], 10).signatures)

        console.log(undecided > 0
            ? `${language}: goes up to ${last}, which may not be enough. Add numerals up to ${undecided} and check again`
            : `${language}: goes up to ${last}, which is enough. No count can be higher than ${highest}`
        )
    })
}

if (require.main === module) {
    main()
}

Object.assign(module.exports, { analyze, guessMax, spareLetters, newLettersMax })
