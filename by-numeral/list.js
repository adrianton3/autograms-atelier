'use strict'

// Prints the numerals of one of our languages the way search.cpp reads them: one per line, starting with 1.
//
// Usage: node by-numeral/list.js <language> > numerals.txt

const { numerals } = require(`../languages/${process.argv[2]}`)

console.log(numerals.slice(1).join('\n'))
