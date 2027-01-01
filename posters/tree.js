'use strict'

// Grows a tree from the recorded search and fits its shape to the paper. It grows in the same way as in ../tools/trees-template.html, but
// here every number that decides about the shape can be changed. Lengths are relative, poster.js turns them into millimeters.

const lengths = [1.15, .8, .62, .5, .42, .36, .31, .27, .24, .21, .19, .17, .15, .14, .13]
const spreads = [2.7, 1.75, 1.45, 1.25, 1.1, 1, .95, .9, .85, .8, .8, .8, .8, .8, .8]

// What the trees look like in trees.html
const originalShape = { wide: 1, fine: 1, long: 1, trunk: 1.25, pull: .07, tilt: 0, leaning: .75, lone: 1, wild: 1, seed: 7 }

// How far the fitting may go, so that it still looks like a tree
const fitLimits = { wide: [.35, 1.35], fine: [.5, 1.9], long: [.88, 1.2], trunk: [.7, 2.2], pull: [-.1, .22], tilt: [-.45, .45],
    leaning: [.25, .85] }

const sum = (values) => values.reduce((a, b) => a + b, 0)
const clamp = (value, min, max) => Math.max(min, Math.min(max, value))
const atOrLast = (values, index) => values[Math.min(index, values.length - 1)]

// Always gives the same numbers for a seed (this is known as mulberry32)
function makeRandom (seed) {
    return () => {
        seed = seed + 0x6D2B79F5 | 0
        let t = Math.imul(seed ^ seed >>> 15, 1 | seed)
        t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t
        return ((t ^ t >>> 14) >>> 0) / 4294967296
    }
}

function parseTree (data) {
    const root = { depth: 0, kids: [], sols: data.sols, pure: data.pure }
    const list = [root]
    const path = [root]

    for (const row of data.nodes.split(';')) {
        const [depth, count, size, sols = 0, pure = 0] = row.split(',').map((part) => parseInt(part, 36))
        const parent = path[depth - 1]
        const node = { depth, count, size, sols, pure, parent, kids: [] }
        parent.kids.push(node)
        path[depth] = node
        path.length = depth + 1
        list.push(node)
    }
    root.size = sum(root.kids.map((kid) => kid.size))

    // everything below that only depends on the data, so it is done once
    const levels = data.levels.length
    const ranges = Array.from({ length: levels + 1 }, (_, depth) => {
        const level = list.filter((node) => node.depth === depth && depth > 0)
        const total = sum(level.map((node) => node.size)) || 1
        const counts = level.map((node) => node.count)
        const middle = (Math.min(...counts) + Math.max(...counts)) / 2
        const common = level.filter((node) => node.size > total / 2000)
        return { middle, width: Math.max(1, ...common.map((node) => Math.abs(node.count - middle))) }
    })

    for (const node of list) {
        node.own = node.size - sum(node.kids.map((kid) => kid.size)) // not drawn as branches, these are the leaves
        const weights = node.kids.map((kid) => Math.sqrt(kid.size))
        const total = sum(weights), heaviest = Math.max(...weights)
        let before = 0
        node.kids.forEach((kid, index) => {
            const { middle, width } = ranges[kid.depth]
            kid.even = (before + weights[index] / 2) / total - .5
            kid.byCount = clamp((kid.count - middle) / width, -1, 1) / 2 // high counts to the right
            kid.strength = .5 + .5 * Math.sqrt(weights[index] / heaviest)
            // the ways to reflexicons are always there, even where nothing else is large enough to be drawn
            kid.isLone = kid.size < root.size / 20000
            before += weights[index]
        })
    }

    return { data, list, root, levels }
}

// Every branch goes from (x0, y0) to (x, y). An angle of 0 points straight up
function placeBranches ({ list, root }, shape) {
    const random = makeRandom(shape.seed)
    Object.assign(root, { x0: 0, y0: shape.trunk, x: 0, y: 0, angle: 0 })

    for (const node of list) {
        if (!node.parent) { continue }
        const { parent } = node
        const depth = parent.depth
        // `wide` is for the large branches and `fine` for the twigs, in between it is some of both
        const mix = Math.min(1, depth / 4)
        const spread = atOrLast(spreads, depth) * (shape.wide * (1 - mix) + shape.fine * mix) * Math.min(1, .35 + parent.kids.length / 9)
        const position = node.even * (1 - shape.leaning) + node.byCount * shape.leaning

        node.angle = parent.angle * (1 - shape.pull) + position * spread + (random() - .5) * .16 * shape.wild + (depth === 0 ? shape.tilt : 0)
        const length = atOrLast(lengths, depth) * shape.long ** (depth * 1.5) * node.strength * (1 + (random() - .5) * .3 * shape.wild)
            * (node.isLone ? shape.lone : 1)

        node.x0 = parent.x
        node.y0 = parent.y
        node.x = parent.x + Math.sin(node.angle) * length
        node.y = parent.y - Math.cos(node.angle) * length
    }
}

// Everything that is too small to be a branch turns into leaves, each of them stands for the same number of steps of the search
function placeLeaves ({ list, root }, shape, leafCount, reach) {
    const random = makeRandom(shape.seed + 1000)
    const leaves = []
    let pending = 0
    for (const node of list) {
        if (node.depth === 0) { continue }
        pending += node.own / root.size * leafCount
        const distanceMax = reach * (.06 + .5 * atOrLast(lengths, node.depth) * shape.long ** (node.depth * 1.5))
        for (; pending >= 1; pending--) {
            const angle = node.angle + (random() + random() - 1) * 1.5
            const distance = distanceMax * Math.sqrt(random())
            leaves.push({
                x: node.x + Math.sin(angle) * distance, y: node.y - Math.cos(angle) * distance,
                turn: angle + (random() - .5) * 2, size: .75 + random() * .5, shade: random(),
            })
        }
    }
    return leaves
}

function getBox (points, shape) {
    const box = { left: 0, right: 0, top: 0, bottom: shape.trunk }
    for (const { x, y } of points) {
        if (x < box.left) { box.left = x }
        if (x > box.right) { box.right = x }
        if (y < box.top) { box.top = y }
        if (y > box.bottom) { box.bottom = y }
    }
    return box
}

// ---------------------------------------------------------------- fitting

// How much of the crown's place on the paper gets leaves, from 0 to 1. `ratio` is width / height of that place.
// A tree with the wrong proportions has to be drawn smaller and leaves some of it empty, and so does one that is all in one spot
function rate (tree, shape, ratio) {
    placeBranches(tree, shape)
    const box = getBox(tree.list, shape)
    const scale = Math.min(ratio / (box.right - box.left), 1 / (box.bottom - box.top))
    const middle = (box.left + box.right) / 2

    const cells = 26, size = Math.sqrt(ratio) / cells // about the same number for every paper
    const across = Math.ceil(ratio / size), down = Math.ceil(1 / size)
    const weights = new Float64Array(across * down)
    let lowest = 0
    for (const node of tree.list) {
        if (node.depth > 0 && node.y - box.top > lowest) { lowest = node.y - box.top }
        const column = Math.floor(((node.x - middle) * scale + ratio / 2) / size)
        const row = Math.floor((1 - (box.bottom - node.y) * scale) / size)
        weights[clamp(row, 0, down - 1) * across + clamp(column, 0, across - 1)] += 1 + node.own / tree.root.size * 4000
    }

    // an oval that leaves some room for the trunk
    const crown = .84
    const inside = []
    for (let row = 0; row < down; row++) {
        for (let column = 0; column < across; column++) {
            const x = ((column + .5) * size / ratio - .5) * 2, y = ((row + .5) * size / crown - .5) * 2
            if (Math.abs(x) ** 2.4 + Math.abs(y) ** 2.4 < 1) { inside.push(weights[row * across + column]) }
        }
    }
    const enough = sum([...weights]) / inside.length * .3
    const filled = sum(inside.map((weight) => Math.min(1, weight / enough))) / inside.length

    // the trunk should not stand too far from the middle
    const aside = Math.abs(middle) * scale / (ratio / 2)

    // and nothing should hang lower than its foot, otherwise the tree floats. What hangs close to the foot is not nice either
    const hanging = Math.max(0, box.bottom - shape.trunk) * scale + .5 * Math.max(0, lowest * scale - .9)

    // how much of the paper is used at all
    const used = (box.right - box.left) * scale / ratio * (box.bottom - box.top) * scale

    // shapes that are far from the original one should have a good reason
    const odd = sum(Object.entries(fitLimits).map(([name, [low, high]]) => ((shape[name] - originalShape[name]) / (high - low)) ** 2))
    return filled + .5 * used - .3 * Math.max(0, aside - .1) - 3 * hanging - .02 * odd
}

// Changes the shape a little and keeps what is better, again and again. Yields after every try, so that it can be shown
function * fitShape (tree, from, ratio, steps = 320) {
    const random = makeRandom(from.seed + 5)
    const getBell = () => (random() + random() + random() + random() - 2) * 1.2
    // starts with the best of a few: as it is now, and from narrow to wide
    const starts = [{}, { wide: .5, fine: .65, long: 1.1, pull: .15 }, { wide: .75, fine: .8, long: 1.05, pull: .1 }, { wide: 1, fine: 1, pull: .05 }]
        .map((start) => {
            const shape = { ...from, ...start }
            for (const [name, [low, high]] of Object.entries(fitLimits)) { shape[name] = clamp(shape[name], low, high) }
            return { shape, score: rate(tree, shape, ratio) }
        })
    let { shape: best, score } = starts.reduce((a, b) => b.score > a.score ? b : a)

    for (let step = 0; step < steps; step++) {
        const reach = .32 * (1 - step / steps) + .02
        const next = { ...best }
        for (const [name, [low, high]] of Object.entries(fitLimits)) {
            if (random() < .5) { next[name] = clamp(next[name] + getBell() * reach * (high - low), low, high) }
        }
        const nextScore = rate(tree, next, ratio)
        if (nextScore > score) { best = next; score = nextScore }
        yield { shape: best, score, isBetter: best === next }
    }
}
