'use strict'

// Usage: node endings/tree.js [dutch | estonian | finnish | swedish]
//
// Adds the search tree of a language to ../trees.html; see ../tools/trees.js for the other languages.
// Finnish takes about 6 minutes.

const { execFile } = require('child_process')
const { promisify } = require('util')
const fs = require('fs')
const path = require('path')
const os = require('os')

const { branchesMax, addRecording, parseNumbers, compile, describeTree, writePage } = require('../tools/trees')
const { prepare, getTuning, generateSource } = require('./build')

const execFileAsync = promisify(execFile)

// Branches with fewer nodes are not recorded. It is not known in advance how large the tree is, and searching
// twice takes long, so this is low enough for large trees. Small ones are searched again with a lower one.
const nodesMinFirst = 50000

async function record (searchPath, nodesMin) {
    const { stdout } = await execFileAsync(searchPath, [String(nodesMin)], { maxBuffer: 2 ** 30 })
    const [levels, ...branches] = stdout.trim().split('\n').map(parseNumbers)
    return { levels, branches, wanted: Math.max(2, Math.round(levels.reduce((a, b) => a + b, 0) / branchesMax)) }
}

async function main () {
    const name = process.argv[2] ?? 'finnish'
    const language = require(`./${name}`)
    const prepared = prepare(language)
    const tuning = getTuning(name, prepared.letters)

    const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'autograms-tree-'))

    try {
        console.log('compiling...')
        const searchPath = path.join(directory, 'search')

        fs.writeFileSync(`${searchPath}.cpp`, addRecording(generateSource(language, tuning, os.cpus().length), 'run();'))
        await compile(`${searchPath}.cpp`, searchPath)

        console.log('searching...')
        let recorded = await record(searchPath, nodesMinFirst)
        if (recorded.wanted < nodesMinFirst) { recorded = await record(searchPath, recorded.wanted) }

        const { levels, branches, wanted } = recorded
        const large = branches.filter(([, , nodes, solutions]) => nodes >= wanted || solutions > 0)

        const tree = describeTree(name, tuning.order.join(''), levels, large)
        console.log(`${name}: ${tree.total} nodes, ${tree.sols} reflexicons, ${tree.pure} without fillers`)
        writePage([tree], (other) => other.name !== tree.name)
    } finally {
        fs.rmSync(directory, { recursive: true })
    }
}

main()
