'use strict'

// Prints the numerals of one of our languages the way search.cpp reads them: one per line, starting with 1, then the
// endings if they depend on the letter.
//
// Usage: node by-numeral/list.js <language> > numerals.txt

const fs = require('fs')
const path = require('path')

const name = process.argv[2]
const hasEndings = fs.existsSync(path.join(__dirname, '../endings', `${name}.js`))
const { numerals, endings = {} } = require(hasEndings ? `../endings/${name}` : `../languages/${name}`)

console.log(numerals.slice(1).map((numeral) => hasEndings ? `${numeral} @` : numeral).join('\n'))
Object.entries(endings).filter(([ending]) => ending !== '').forEach(([ending, letters]) => { console.log(`@${ending} = ${letters}`) })
