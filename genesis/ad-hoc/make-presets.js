'use strict'

// Usage: node genesis/ad-hoc/make-presets.js > presets.h
//
// Writes the numerals and texts of our languages in the form that the cartridge needs, and how their special letters look.
// Nothing else is prepared on the PC.

const fs = require('fs')
const path = require('path')

const languages = [
    'english', 'danish', 'esperanto', 'french', 'german', 'italian', 'latin', 'romanian', 'spanish', 'turkish',
]

const introLengthMax = 36 // see Problem in search.h

// ---------------------------------------------------------------- special letters

const font = fs.readFileSync(path.join(__dirname, '../font.h'), 'utf8')
    .split('font[][5] = {')[1].match(/\{[^}]+\}/g).map((glyph) => glyph.slice(1, -1).split(',').map(Number))

const getColumns = (letter) => font[letter.charCodeAt(0) - 32]

// one number per column, the lowest bit is at the top
const marks = {
    acute: [0, 0, 2, 1, 0],
    grave: [0, 1, 2, 0, 0],
    circumflex: [0, 2, 1, 2, 0],
    breve: [1, 2, 2, 2, 1],
    dots: [0, 1, 0, 1, 0],
    ring: [0, 3, 1, 3, 0],
    tilde: [2, 1, 2, 1, 0],
    below: [0, 0, 0x80, 0, 0],
}

const addMark = (columns, mark) => columns.map((column, x) => column | marks[mark][x])
const dotless = getColumns('i').map((column) => column & 0xFC)

// These are letters of their own
const ownLetters = {
    'ä': addMark(getColumns('a'), 'dots'),
    'å': addMark(getColumns('a'), 'ring'),
    'æ': [0x24, 0x54, 0x7C, 0x54, 0x48],
    'ă': addMark(getColumns('a'), 'breve'),
    'â': addMark(getColumns('a'), 'circumflex'),
    'ç': addMark(getColumns('c'), 'below'),
    'ĉ': addMark(getColumns('c'), 'circumflex'),
    'ĝ': addMark(getColumns('g'), 'circumflex'),
    'ğ': addMark(getColumns('g'), 'breve'),
    'ĥ': addMark(getColumns('h'), 'circumflex'),
    'ı': dotless,
    'î': addMark(dotless, 'circumflex'),
    'ĵ': addMark(getColumns('j').map((column) => column & 0xFC), 'circumflex'),
    'ñ': addMark(getColumns('n'), 'tilde'),
    'ö': addMark(getColumns('o'), 'dots'),
    'õ': addMark(getColumns('o'), 'tilde'),
    'ø': [0x58, 0x24, 0x54, 0x48, 0x34],
    'ß': [0x7E, 0x01, 0x49, 0x49, 0x36],
    'ŝ': addMark(getColumns('s'), 'circumflex'),
    'ș': addMark(getColumns('s'), 'below'),
    'ş': addMark(getColumns('s'), 'below'),
    'ț': addMark(getColumns('t'), 'below'),
    'ŭ': addMark(getColumns('u'), 'breve'),
    'ü': addMark(getColumns('u'), 'dots'),
}

// Here the accent only belongs to the spelling, they are counted as the letter below it
const accented = {
    'á': ['a', 'acute'], 'à': ['a', 'grave'], 'é': ['e', 'acute'], 'è': ['e', 'grave'], 'ê': ['e', 'circumflex'],
    'í': ['i', 'acute'], 'ó': ['o', 'acute'], 'ú': ['u', 'acute'],
}

const extras = [
    ...Object.entries(ownLetters).map(([letter, columns]) => ({ letter, countsAs: 0, columns })),
    ...Object.entries(accented).map(([letter, [base, mark]]) => ({
        letter, countsAs: `'${base}'`, columns: addMark(base === 'i' ? dotless : getColumns(base), mark),
    })),
]

// ---------------------------------------------------------------- texts

// The bytes of a text, or undefined if it has other characters
function encode (text) {
    const codes = [...text.normalize('NFC')].map((char) => {
        const code = char.charCodeAt(0)
        return code >= 32 && code < 127 ? code : 128 + extras.findIndex(({ letter }) => letter === char)
    })
    return codes.includes(127) ? undefined : codes
}

function toString (text) {
    const codes = encode(text)
    if (!codes) { throw new Error(`no letters for this: ${text}`) }
    // octal, because hexadecimal numbers have no fixed length in C
    return `"${codes.map((code) => code < 127 ? String.fromCharCode(code).replace(/["\\]/, '\\$&') : `\\${code.toString(8)}`).join('')}"`
}

// An accent that is written separately doesn't count, and a letter of its own does
function check (language, text) {
    const separate = [...text].filter((char) => char === '\u0301').length
    const counted = extras.filter(({ countsAs }) => countsAs).map(({ letter }) => letter)
    const shown = [...text.normalize('NFC')].filter((char) => counted.includes(char)).length
    if (separate !== shown) { throw new Error(`${language}: letters in "${text}" would be counted in a different way`) }
}

const presets = languages.map((language) => {
    const { alphabet, numerals, intros, lastSeparators } = require(`../../languages/${language}`)
    const texts = intros.filter((intro) => encode(intro) && intro.length <= introLengthMax).slice(0, 8)
    ;[...numerals, ...texts].forEach((text) => { check(language, text) })

    return `    {
        ${toString(language[0].toUpperCase() + language.slice(1))}, ${toString(alphabet)}, ${toString(lastSeparators[0])},
        (const char* const[]) { ${texts.map(toString).join(', ')}, 0 },
        (const char* const[]) { ${numerals.slice(1).map(toString).join(', ')}, 0 },
    },`
})

console.log(`// Made by make-presets.js
const Extra extras[] = {
${extras.map(({ letter, countsAs, columns }) => `    { ${countsAs}, { ${columns.join(', ')} } }, // ${letter}`).join('\n')}
};
const uint8_t extraCount = ${extras.length};
#ifdef HOST
const char* const extraNames[] = { ${extras.map(({ letter }) => `"${letter}"`).join(', ')} };
#endif

const Preset presets[] = {
${presets.join('\n')}
};
const uint8_t presetCount = ${languages.length};`)
