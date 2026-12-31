'use strict'

// Usage: node genesis/make-tables.js <output directory>
//
// Prepares everything that goes in the cartridge besides code. All of it depends only on the language
// (the letters in the numerals and `order` / `limits` below), never on the sentence that is to be solved.
//
// The search picks a count for one letter at a time. After `depth` counts are chosen we know how many of
// each of those letters the remaining numerals still have to supply. For every depth we list all the
// combinations that the remaining numerals are able to supply and store them as bits in a hash table.
// A combination that is not in the table is a dead end.
//
// The hash is a sum of (count * multiplier), so choosing a numeral only takes one addition to update it.
//
// There is one more thing that has to work out: all counts add up to the number of letters that are written. The balance
// of a numeral is its count minus the letters in it, and all balances add up to the letters outside of the numerals. So
// the balance that the remaining numerals need to have is known as well, and it is treated like one more letter.

const fs = require('fs')
const path = require('path')

const { alphabet, numerals } = require('../languages/english')

// Found by hill climbing; the order only affects the speed
const order = [...'ysonetxgulhvrwif']

// Largest count that is considered for each letter; the smallest one is always 1.
// About 1% of all pangrams are outside of these limits (11 of the 1047 found for 1000 different sentences),
// half of them because of f. Larger limits make for fuller tables, which makes the search slower.
const limits = {
    e: 40, f: 14, g: 8, h: 13, i: 16, l: 6, n: 29, o: 24, r: 16, s: 36, t: 29, u: 7, v: 12, w: 16, x: 8, y: 8,
}

// The first depth with the balance in its combinations. There are a lot more combinations with it, and if a table gets
// too full then it doesn't recognize dead ends anymore, so it is only used for the depths that have fewer of them.
const balancedFrom = 9

const letterCount = order.length
const tableSize = 65536 // bytes; the 68000 can index this much with a 16 bit register
const ownTableFrom = 30000 // depths with fewer combinations than this share a table

const signatures = numerals.map((numeral) =>
    order.map((letter) => [...numeral].filter((char) => char === letter).length)
)

const balances = signatures.map((signature, count) => count - signature.reduce((sum, value) => sum + value, 0))

// any odd numbers will do, as long as they look random
function makeRandom (seed) {
    let state = seed >>> 0
    return () => {
        state = (state + 0x9E3779B9) >>> 0
        let z = state
        z = Math.imul(z ^ (z >>> 16), 0x85EBCA6B)
        z = Math.imul(z ^ (z >>> 13), 0xC2B2AE35)
        return (z ^ (z >>> 16)) >>> 0
    }
}

const random = makeRandom(1983)
const multipliers = order.map(() => (random() | 1) >>> 0)
// keeps the depths that share a table apart
const salts = Array.from({ length: letterCount + 1 }, random)
const balanceMultiplier = (random() | 1) >>> 0

const vectorLength = letterCount + 1 // one number per letter, then the balance

// A set of vectors with `vectorLength` numbers each
class VectorSet {
    constructor () {
        this.size = 0
        this.vectors = new Int16Array(vectorLength << 12)
        this.slots = new Int32Array(1 << 13).fill(-1)
    }

    add (vector) {
        let slot = this.find(vector, 0)
        if (this.slots[slot] >= 0) { return }

        if ((this.size + 1) * 2 > this.slots.length) {
            this.grow()
            slot = this.find(vector, 0)
        }

        this.vectors.set(vector, this.size * vectorLength)
        this.slots[slot] = this.size++
    }

    find (vector, offset) {
        let hash = 0
        for (let j = 0; j < vectorLength; j++) {
            hash = Math.imul(hash ^ vector[offset + j], 0x01000193) + (hash >>> 15)
        }

        const mask = this.slots.length - 1
        for (let slot = (hash ^ (hash >>> 13)) & mask; ; slot = (slot + 1) & mask) {
            const index = this.slots[slot]
            if (index < 0) { return slot }

            let j = 0
            while (j < vectorLength && this.vectors[index * vectorLength + j] === vector[offset + j]) { j++ }
            if (j === vectorLength) { return slot }
        }
    }

    grow () {
        const vectors = new Int16Array(this.vectors.length * 2)
        vectors.set(this.vectors)
        this.vectors = vectors

        this.slots = new Int32Array(this.slots.length * 2).fill(-1)
        for (let i = 0; i < this.size; i++) { this.slots[this.find(vectors, i * vectorLength)] = i }
    }
}

// reachable[depth] = what the letters depth, depth + 1, ... can supply to the letters before `depth`, and their balance
function getReachable () {
    const reachable = []
    reachable[letterCount] = new VectorSet()
    reachable[letterCount].add(new Int16Array(vectorLength))

    for (let depth = letterCount - 1; depth > 0; depth--) {
        const isUsed = (j) => j < depth || (j === letterCount && depth >= balancedFrom)

        const supplies = new VectorSet()
        for (let i = 1; i <= limits[order[depth]]; i++) {
            supplies.add(Int16Array.from([...signatures[i], balances[i]], (value, j) => isUsed(j) ? value : 0))
        }

        const rest = reachable[depth + 1]
        const set = new VectorSet()
        const vector = new Int16Array(vectorLength)

        for (let a = 0; a < rest.size; a++) {
            for (let b = 0; b < supplies.size; b++) {
                for (let j = 0; j < vectorLength; j++) {
                    if (isUsed(j)) { vector[j] = rest.vectors[a * vectorLength + j] + supplies.vectors[b * vectorLength + j] }
                }
                set.add(vector)
            }
        }

        reachable[depth] = set
    }

    return reachable
}

function getTables (reachable) {
    const tables = []
    const tableForDepth = []
    let shared = -1

    const allocate = () => tables.push(Buffer.alloc(tableSize * 2)) - 1

    for (let depth = 1; depth <= letterCount; depth++) {
        const { size, vectors } = reachable[depth]

        if (size >= ownTableFrom) {
            tableForDepth[depth] = allocate()
        } else {
            if (shared < 0) { shared = allocate() }
            tableForDepth[depth] = shared
        }

        const table = tables[tableForDepth[depth]]

        for (let i = 0; i < size; i++) {
            let hash = salts[depth] + Math.imul(balanceMultiplier, vectors[i * vectorLength + letterCount])
            for (let j = 0; j < depth; j++) {
                hash = (hash + Math.imul(multipliers[j], vectors[i * vectorLength + j])) >>> 0
            }

            const low = hash & 0xFFFF
            const high = hash >>> 16

            // the 68000 treats 16 bit indices as signed, so tables are addressed from their middle
            table[low ^ 0x8000] |= 1 << (high & 7)
            table[tableSize + (high ^ 0x8000)] |= 1 << (low & 7)
        }
    }

    return { tables, tableForDepth }
}

// How a numeral changes the part of the hash that is for the balance
function getBalanceDelta (count) {
    return -Math.imul(balanceMultiplier, balances[count]) >>> 0
}

// What to add to the hash when the letter at `depth` appears `count` times
function getDelta (depth, count) {
    let delta = Math.imul(multipliers[depth], count) + salts[depth + 1] - salts[depth]
    for (let j = 0; j <= depth; j++) { delta -= Math.imul(multipliers[j], signatures[count][j]) }
    if (depth + 1 >= balancedFrom) { delta += getBalanceDelta(count) }
    return delta >>> 0
}

// Letter `depth` was already used `used` times. Its count is at least that and at most `used` + everything
// that the remaining numerals could possibly add. The hash needs a correction for the ones already used.
function getStart (depth, used) {
    let supply = 0
    for (let k = depth; k < letterCount; k++) {
        supply += Math.max(...signatures.slice(1, limits[order[k]] + 1).map((signature) => signature[depth]))
    }

    const from = Math.max(used, 1)
    const to = Math.min(limits[order[depth]], used + supply)

    return { correction: -Math.imul(multipliers[depth], used) >>> 0, from, tries: Math.max(to - from + 1, 0) }
}

function pack (bytes) {
    return Buffer.from(bytes).readUInt32BE()
}

function range (length, callback) {
    return Array.from({ length }, (_, index) => callback(index))
}

function main () {
    const directory = process.argv[2]

    if (directory == null) {
        console.error('Usage: node genesis/make-tables.js <output directory>')
        process.exitCode = 1
        return
    }

    const usedMax = 64 // rows per letter in `starts`; must be a power of 2
    const reachable = getReachable()
    const { tables, tableForDepth } = getTables(reachable)

    const deltas = range(letterCount, (depth) => range(numerals.length, (count) => getDelta(depth, count)))
    const starts = range(letterCount, (depth) => range(usedMax, (used) => getStart(depth, used)))

    fs.mkdirSync(directory, { recursive: true })
    fs.writeFileSync(path.join(directory, 'tables.bin'), Buffer.concat(tables))

    const row = (values) => `    { ${values.join(', ')} },`

    fs.writeFileSync(path.join(directory, 'tables.h'), [
        '// Generated by make-tables.js',
        `#define LETTER_COUNT ${letterCount}`,
        `#define NUMERAL_COUNT ${numerals.length}`,
        `#define USED_MAX ${usedMax}`,
        `#define HASH_START ${salts[0]}u`,
        `#define HASH_END ${salts[letterCount]}u`,
        `#define BALANCED_FROM ${balancedFrom}`,
        `#define BALANCE_MULTIPLIER ${balanceMultiplier}u`,
        `#define ALPHABET "${alphabet}"`,
        `#define ORDER "${order.join('')}"`,
        '#ifdef DEFINE_TABLES',
        `const char* const numerals[NUMERAL_COUNT] = {`,
        ...numerals.map((numeral) => `    ${JSON.stringify(numeral)},`),
        '};',
        '#ifdef HOST',
        `const uint8_t signatures[NUMERAL_COUNT][LETTER_COUNT] = {`, ...signatures.map(row), '};',
        `const uint32_t deltas[LETTER_COUNT][NUMERAL_COUNT] = {`, ...deltas.map(row), '};',
        `const uint32_t balanceDeltas[NUMERAL_COUNT] = { ${balances.map((_, count) => getBalanceDelta(count)).join(', ')} };`,
        `const Start starts[LETTER_COUNT][USED_MAX] = {`,
        ...starts.map((entries) => row(entries.map(({ correction, from, tries }) => `{ ${correction}u, ${from}, ${tries} }`))),
        '};',
        `const uint8_t tableForDepth[LETTER_COUNT + 1] = { 0, ${tableForDepth.slice(1).join(', ')} };`,
        '#endif',
        '#endif',
        '',
    ].join('\n'))

    fs.writeFileSync(path.join(directory, 'tables.s'), [
        '| Generated by make-tables.js',
        `    .set hashStart, ${salts[0]}`,
        `    .set hashEnd, ${salts[letterCount]}`,
        `    .set balancedFrom, ${balancedFrom}`,
        `    .set balanceMultiplier, ${balanceMultiplier}`,
        '',
        '    .section .rodata.near, "a"',
        '    .balign 4',
        ...range(letterCount, (depth) => `    .set tries_${depth}, ${Math.max(...starts[depth].map(({ tries }) => tries))}`),
        `    .set numeralCount, ${numerals.length}`,
        '',
        '    .global deltaStarts',
        'deltaStarts:',
        `    .word ${range(letterCount, (depth) => `deltas_${depth}`).join(', ')}`,
        ...deltas.flatMap((values, depth) => [
            `deltas_${depth}:`,
            `    .long ${values.join(', ')}`,
            // the letters of each numeral, 4 in each number, without the ones that already have a count
            ...range(4 - Math.floor((depth + 1) / 4), (index) => {
                const from = (Math.floor((depth + 1) / 4) + index) * 4
                return `    .long ${signatures.map((signature) => pack(signature.slice(from, from + 4))).join(', ')}`
            }),
        ]),
        'balanceDeltas:',
        `    .long ${balances.map((_, count) => getBalanceDelta(count)).join(', ')}`,
        ...starts.flatMap((entries, depth) => [
            `starts_${depth}:`,
            ...entries.map(({ correction, from, tries }) =>
                `    .long ${correction}\n    .word try_${depth}_${tries}, deltas_${depth} + ${4 * from}`
            ),
        ]),
        '',
        '    .section .rodata.far, "a"',
        '    .global tables',
        'tables:',
        `    .incbin "${path.join(directory, 'tables.bin')}"`,
        '',
        ...range(letterCount, (depth) => `    .set table_${depth}, tables + ${tableForDepth[depth + 1] * tableSize * 2}`),
        '',
    ].join('\n'))

    console.log(`combinations: ${range(letterCount, (index) => reachable[index + 1].size).join(' ')}`)
    console.log(`tables: ${tables.length} x ${tableSize * 2 / 1024} KB`)
}

main()
