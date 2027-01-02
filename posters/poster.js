'use strict'

// Posters of the search trees, for a wall. Opens the trees in ../trees.html, so this needs a web server: npm start

const byId = (id) => document.getElementById(id)

// ---------------------------------------------------------------- choices

// Millimeters, portrait. With 3 mm more on every side the printer can cut it off, so that the background goes right up to the edge
const sizes = {
    'B2, 50 × 70.7 cm': [500, 707], '50 × 70 cm frame': [500, 700], 'B2 + 3 mm to cut off': [506, 713, 3],
    'A2, 42 × 59.4 cm': [420, 594], 'B1, 70.7 × 100 cm': [707, 1000], '70 × 100 cm frame': [700, 1000], 'A4, for a test at home': [210, 297],
}

const sliders = {
    shape: {
        wide: ['Spread, branches', .3, 1.8, .01], fine: ['Spread, twigs', .3, 2.4, .01], long: ['Length, twigs', .8, 1.25, .005],
        trunk: ['Trunk height', .3, 3, .01], pull: ['Grow upwards', -.15, .4, .01], tilt: ['Turn', -.6, .6, .01],
        leaning: ['Sorted by count', 0, 1, .01], lone: ['Lone ways', 0, 1.5, .05], wild: ['Wildness', 0, 4, .05],
    },
    drawing: {
        margin: ['Margin, mm', 0, 100, 1], thick: ['Trunk width', .3, 2, .01], thin: ['Thinnest twig, mm', .05, .6, .01],
        contrast: ['Wood contrast', 0, 2, .05],
        leaves: ['Leaves', 0, 60000, 500], leafSize: ['Leaf size', .2, 3, .05], reach: ['Leaves far out', .2, 2.5, .05],
        dots: ['Reflexicon dots', 0, 3, .05], ways: ['Ways to them', 0, 3, .05],
    },
    tint: {
        hue: ['Hue', -180, 180, 1], strength: ['Strength', 0, 2, .01], light: ['Lightness', -.3, .3, .01],
        rising: ['Leaves: by height', 0, 1, .05],
    },
    letters: { letterSize: ['Size', 0, 2, .05] },
}

// on or off
const switches = {
    fillers: 'Reflexicons with fillers', firstLetter: 'Letter of the first fork, on the trunk',
    numbers: 'How often it is used, at the next forks', secondLetter: 'Letter of the next forks, on a dotted line',
}

const colours = {
    paper: 'Paper', ink: 'Text', wood: 'Trunk', twig: 'Twigs', leaf: 'Leaves', leaf2: 'Leaves, second',
    pure: 'Reflexicons', fruit: '... with fillers',
}

const themes = {
    Summer: ['#fbf8f0', '#3a3129', '#5d4837', '#8d7560', '#3f8a3c', '#a3bf4c', '#e0457b', '#6a4ce2'],
    Night: ['#10161f', '#e8e2d4', '#b0967c', '#7d6b5b', '#2f9a62', '#b5d06a', '#ff9cc4', '#8f7ff0'],
    Autumn: ['#faf2e4', '#43301f', '#4b3529', '#86624a', '#c24d1f', '#ecb23d', '#7a1230', '#8a5a9c'],
    Blossom: ['#f4f1ec', '#3b2d2b', '#43332f', '#7d6560', '#e58fae', '#f9d3df', '#a50f45', '#8a6fc0'],
    Winter: ['#a9bccb', '#1f2a33', '#2f3a43', '#5c6b77', '#ffffff', '#dfe9f0', '#c8322b', '#4b6fa8'],
    Blueprint: ['#143a63', '#eaf2fa', '#eaf2fa', '#a9c6e2', '#6fa3d4', '#cfe3f5', '#ffd04f', '#f2975a'],
    Ink: ['#ffffff', '#111111', '#111111', '#444444', '#1d1d1d', '#9a9a9a', '#d3121f', '#777777'],
    Gold: ['#15120f', '#e9d3a1', '#c29a50', '#8d6d37', '#7d5f2b', '#efd58d', '#ffffff', '#b06a3c'],
}

// Each with others to use if a computer doesn't have it
const fonts = {
    'Noto Serif Display': "'Noto Serif Display', Didot, 'Bodoni MT', Georgia, serif",
    'Noto Serif': "'Noto Serif', Georgia, serif",
    'Liberation Serif': "'Liberation Serif', 'Times New Roman', serif",
    'DejaVu Sans Light': "'DejaVu Sans Light', 'Segoe UI Light', 'Helvetica Neue', sans-serif",
    'Noto Sans': "'Noto Sans', 'Segoe UI', Helvetica, sans-serif",
    'DejaVu Sans Mono': "'DejaVu Sans Mono', Consolas, Menlo, monospace",
}
// the first one is only good for large letters
const getFonts = (name) => [fonts[name], fonts[name === 'Noto Serif Display' ? 'Noto Serif' : name]]

const toTheme = (name) => Object.fromEntries(Object.keys(colours).map((key, index) => [key, themes[name][index]]))

const common = {
    size: Object.keys(sizes)[0], direction: 'portrait', font: Object.keys(fonts)[0],
    margin: 38, thick: .85, thin: .12, contrast: .9, leaves: 24000, leafSize: 1, reach: 1, dots: 1, ways: 1,
    fillers: true, firstLetter: false, numbers: false, secondLetter: false,
    ...toTheme('Summer'), hue: 0, strength: 1, light: 0, rising: 0, letterSize: 1,
}

// ---------------------------------------------------------------- what is remembered

const storageName = 'tree-posters'
let store = { language: 'Romanian', all: common, own: {} } // `own`: for each language
try { store = { ...store, ...JSON.parse(localStorage.getItem(storageName)) } } catch {}
store.all = { ...common, ...store.all }
const remember = () => { try { localStorage.setItem(storageName, JSON.stringify(store)) } catch {} }

let trees // from trees.html, by name
const parsedTrees = {}
const getTree = (name) => parsedTrees[name] ??= parseTree(trees[name])

async function loadTrees () {
    const response = await fetch('../trees.html')
    if (!response.ok) { throw new Error(`trees.html: ${response.status}`) }
    const [, data] = (await response.text()).match(/^const DATA = (\[.*\]);$/m)
    return Object.fromEntries(JSON.parse(data).map((tree) => [tree.name, tree]))
}

const ownNames = {
    Ainu: 'Aynu itak', Bulgarian: 'Български', Czech: 'Čeština', Danish: 'Dansk', Dutch: 'Nederlands', English: 'English',
    Esperanto: 'Esperanto', Estonian: 'Eesti', Finnish: 'Suomi', French: 'Français', German: 'Deutsch', Italian: 'Italiano',
    Kazakh: 'Қазақша', Latin: 'Latina', Lithuanian: 'Lietuvių', Romanian: 'Română', Russian: 'Русский', Slovenian: 'Slovenščina',
    Spanish: 'Español', Swedish: 'Svenska', 'Toki Pona': 'toki pona', Turkish: 'Türkçe',
}

// As a sentence. In Turkish the capital i has a dot as well, and in Toki Pona sentences don't start with a capital letter
const toSentence = (name, index) => {
    const text = reflexicons[name][index]
    if (name === 'Toki Pona') { return `${text}.` }
    return `${text[0].toLocaleUpperCase(name === 'Turkish' ? 'tr' : 'en')}${text.slice(1)}.`
}

// Pure ones have no fillers ("one x")
function describeResult ({ total, sols, pure }) {
    const number = (value) => value === 1 ? 'one' : value.toLocaleString('en')
    const share = pure === 0 ? 'none of them' : pure === sols ? 'all of them' : `${number(pure)} of them`
    const found = sols === 0 ? 'no reflexicons' : sols === 1 ? `one reflexicon, ${pure ? 'a pure one' : 'with fillers'}` : `${number(sols)} reflexicons, ${share} pure`
    return `${total.toLocaleString('en')} steps, ${found}`
}

function getOwn (name) {
    return store.own[name] ??= {
        shape: { ...originalShape, lone: .4 }, isFitted: false, title: ownNames[name],
        line: describeResult(trees[name]),
        text: reflexicons[name].length > 0 ? toSentence(name, 0) : '',
    }
}

// ---------------------------------------------------------------- colours

function toHsl (colour) {
    const [r, g, b] = [1, 3, 5].map((at) => parseInt(colour.slice(at, at + 2), 16) / 255)
    const max = Math.max(r, g, b), min = Math.min(r, g, b), range = max - min, light = (max + min) / 2
    const hue = range === 0 ? 0 : max === r ? (g - b) / range : max === g ? 2 + (b - r) / range : 4 + (r - g) / range
    return [hue * 60, range === 0 ? 0 : range / (1 - Math.abs(2 * light - 1)), light]
}

function fromHsl (hue, strength, light) {
    const channel = (n) => {
        const k = ((n + hue / 30) % 12 + 12) % 12
        const value = light - strength * Math.min(light, 1 - light) * clamp(Math.min(k - 3, 9 - k), -1, 1)
        return Math.round(value * 255).toString(16).padStart(2, '0')
    }
    return `#${channel(0)}${channel(8)}${channel(4)}`
}

// Moves a colour of the tree, the paper and the text stay as they are
function tint (colour, { hue, strength, light }) {
    if (!hue && strength === 1 && !light) { return colour }
    const [h, s, l] = toHsl(colour)
    return fromHsl(h + hue, clamp(s * strength, 0, 1), clamp(l + light, 0, 1))
}

function mix (from, to, share) {
    const channel = (at) => {
        const [a, b] = [from, to].map((colour) => parseInt(colour.slice(at, at + 2), 16))
        return clamp(Math.round(a + (b - a) * share), 0, 255).toString(16).padStart(2, '0')
    }
    return `#${channel(1)}${channel(3)}${channel(5)}`
}

// ---------------------------------------------------------------- drawing

function getPaper ({ size, direction }) {
    const [width, height, cut = 0] = sizes[size]
    const unit = (Math.min(width, height) - 2 * cut) / 500 // everything is meant for B2 and gets smaller with the paper
    return direction === 'portrait' ? { width, height, cut, unit } : { width: height, height: width, cut, unit }
}

const measuring = document.createElement('canvas').getContext('2d')

function breakLines (text, font, size, width) {
    measuring.font = `100px ${font}`
    const lines = ['']
    for (const word of text.trim().split(/\s+/)) {
        const longer = lines.at(-1) ? `${lines.at(-1)} ${word}` : word
        if (lines.at(-1) && measuring.measureText(longer).width * size / 100 > width) { lines.push(word) } else { lines[lines.length - 1] = longer }
    }
    return lines.filter(Boolean)
}

// As many lines as needed, but all about the same length, so that no single word is left for the last one
function balanceLines (text, font, size, width) {
    const { length } = breakLines(text, font, size, width)
    while (width > size && breakLines(text, font, size, width * .98).length === length) { width *= .98 }
    return breakLines(text, font, size, width)
}

// The lines of text at the bottom, in millimeters
function layText (own, all, paper) {
    const [titleFont, textFont] = getFonts(all.font)
    const unit = paper.unit * all.letterSize
    const edge = all.margin * paper.unit + paper.cut
    const texts = []
    if (unit === 0) { return { texts, top: paper.height - edge } }

    const widthMax = Math.min(paper.width - 2 * edge, 400 * unit)
    const lines = [
        ...(own.title.trim() ? [[own.title, 16, 0, titleFont]] : []),
        ...(own.line.trim() ? [[own.line, 4.6, 6]] : []),
        ...balanceLines(own.text, textFont, 5.2 * unit, widthMax).map((line, index) => [line, 5.2, index === 0 ? 6 : 3.4]),
    ].map(([text, size, before, font = textFont]) => ({ text, font, size: size * unit, before: before * unit }))

    let y = paper.height - edge
    for (const line of lines.reverse()) {
        texts.push({ text: line.text, font: line.font, size: line.size, x: paper.width / 2, y: y - line.size * .22 })
        y -= line.size + line.before
    }
    return { texts, top: lines.length ? y - 13 * unit : y }
}

// A letter with the middle of what is visible of it at (x, y). Not every letter stands on the line or is as high as the others
function layLetter (text, font, size, x, y) {
    measuring.font = `100px ${font}`
    measuring.textAlign = 'center'
    const { actualBoundingBoxLeft: left, actualBoundingBoxRight: right, actualBoundingBoxAscent: up, actualBoundingBoxDescent: down }
        = measuring.measureText(text)
    return {
        text, font, size, x: x + (left - right) / 200 * size, y: y + (up - down) / 200 * size,
        width: (left + right) / 100 * size, height: (up + down) / 100 * size,
    }
}

// The first letter is carved into the trunk, as large as it can be there. Right below the fork, or a bit lower if that is too narrow for it.
// If it still can't be read, it goes next to the trunk. (trunk.x, trunk.y) is the fork
function layFirstLetter (text, font, trunk, unit) {
    const { width, height } = layLetter(text, font, 1, 0, 0)
    let size, top
    for (let share = .06; share < .25; share += .02) {
        top = trunk.y + trunk.height * share
        const trunkWidth = trunk.width * (.68 + .67 * share) // where the letter starts, it gets wider further down
        size = Math.min(trunkWidth * .92 / width, trunk.width / height, trunk.height * (.92 - share) / height)
        if (size > 14 * unit) { break }
    }
    return size > 8 * unit ? { ...layLetter(text, font, size, trunk.x, top + height * size / 2), isCarved: true }
        : layLetter(text, font, 15 * unit, trunk.x - trunk.width * .6 - 7 * unit, trunk.y + height * 15 * unit / 2)
}

// A smooth line through all points, given as many points close to each other. It bends less where two of them are close together, so that it
// makes no loops there (this is known as a centripetal Catmull-Rom spline)
function smooth (points) {
    const line = []
    const between = (a, b, from, to, at) => a.map((value, axis) => value + (b[axis] - value) * (at - from) / (to - from))
    const mirror = (a, b) => [2 * a[0] - b[0], 2 * a[1] - b[1]]
    for (let index = 0; index + 1 < points.length; index++) {
        const b = points[index], c = points[index + 1]
        const a = points[index - 1] ?? mirror(b, c), d = points[index + 2] ?? mirror(c, b)
        const step = (from, to) => Math.sqrt(Math.hypot(to[0] - from[0], to[1] - from[1])) + 1e-6
        const tb = step(a, b), tc = tb + step(b, c), td = tc + step(c, d)
        for (let t = tb; t < tc; t += (tc - tb) / 40) {
            const ab = between(a, b, 0, tb, t), bc = between(b, c, tb, tc, t), cd = between(c, d, tc, td, t)
            line.push(between(between(ab, bc, 0, tc, t), between(bc, cd, tb, td, t), tb, tc, t))
        }
    }
    return [...line, points.at(-1)]
}

// Where the tree may be
function getPlace (own, all) {
    const paper = getPaper(all)
    const edge = all.margin * paper.unit + paper.cut
    const { texts, top } = layText(own, all, paper)
    return { paper, texts, left: edge, top: edge, width: Math.max(20, paper.width - 2 * edge), height: Math.max(20, top - edge) }
}

const round = (value) => Math.round(value * 100) / 100

// Collects everything that has to be drawn as outlines in millimeters, the same for the screen and for every kind of file
function describePoster (tree, own, all) {
    const place = getPlace(own, all)
    const { shape } = own
    placeBranches(tree, shape)
    const leaves = placeLeaves(tree, shape, all.leaves, all.reach)
    const box = getBox([...tree.list, ...leaves], shape)
    const scale = Math.min(place.width / (box.right - box.left), place.height / (box.bottom - box.top))
    const toX = (x) => place.left + place.width / 2 + (x - (box.left + box.right) / 2) * scale
    const toY = (y) => place.top + place.height - (box.bottom - y) * scale

    const parts = new Map() // one outline for everything that looks the same, in the order in which it is drawn
    const add = (layer, colour, width, alpha, outline) => {
        const key = `${layer}|${colour}|${width}|${alpha}`
        if (!parts.has(key)) { parts.set(key, { colour, width, alpha, outline: [] }) }
        parts.get(key).outline.push(outline)
    }

    const colour = Object.fromEntries(Object.keys(colours).map((name) => [name, tint(all[name], all)]))
    const { unit } = place.paper
    const thin = all.thin * unit
    const thickMax = .2 * all.thick * scale
    const getWidth = (node) => Math.max(thin, thickMax * Math.sqrt(node.size / tree.root.size))

    // From (x0, y0) to (x1, y1), bent towards (cx, cy)
    const getCurve = (node) => {
        const x0 = toX(node.x0), y0 = toY(node.y0), x1 = toX(node.x), y1 = toY(node.y)
        // starts in the same direction as the one it grows out of, so that there is no kink
        const angle = node.parent ? node.parent.angle : 0
        const bend = Math.hypot(x1 - x0, y1 - y0) * .45
        return { x0, y0, cx: x0 + Math.sin(angle) * bend, cy: y0 - Math.cos(angle) * bend, x1, y1 }
    }
    const getBranchPoint = (node, share) => {
        const { x0, y0, cx, cy, x1, y1 } = getCurve(node)
        const at = (from, over, to) => (1 - share) ** 2 * from + 2 * share * (1 - share) * over + share ** 2 * to
        return [at(x0, cx, x1), at(y0, cy, y1)]
    }

    const addBranch = (layer, node, colour, from, to) => {
        const { x0, y0, cx, cy, x1, y1 } = getCurve(node)

        if (from < .8) {
            const width = Math.max(.01, Math.round((from + to) * 25) / 50)
            add(layer, colour, width, 1, `M${round(x0)} ${round(y0)}Q${round(cx)} ${round(cy)} ${round(x1)} ${round(y1)}`)
            return
        }

        // gets thinner towards its end
        const side = (x, y, dx, dy, width) => {
            const length = Math.hypot(dx, dy) || 1
            return [[x + dy / length * width, y - dx / length * width], [x - dy / length * width, y + dx / length * width]]
        }
        const [a, b] = side(x0, y0, cx - x0, cy - y0, from / 2)
        const [c, d] = side(cx, cy, x1 - x0, y1 - y0, (from + to) / 4)
        const [e, f] = side(x1, y1, x1 - cx, y1 - cy, to / 2)
        const write = ([x, y]) => `${round(x)} ${round(y)}`
        const foot = node.parent ? `A${round(from / 2)} ${round(from / 2)} 0 0 1 ${write(a)}` : ''
        const end = `A${round(to / 2)} ${round(to / 2)} 0 0 1 ${write(f)}`
        add(layer, colour, 0, 1, `M${write(a)}Q${write(c)} ${write(e)}${end}Q${write(d)} ${write(b)}${foot}Z`)
    }

    // thick ones first, so that the twigs are not covered by them, and light ones in front of dark ones, so that they can be told apart
    const shadeMax = 16
    const random = makeRandom(shape.seed + 2000)
    for (const node of tree.list) {
        const depth = clamp((node.depth - 1) / (tree.levels - 2), 0, 1)
        node.shade = Math.round(clamp(depth + (random() - .5) * all.contrast * clamp((node.depth - 1) / 2, .2, 1), -.4, 1.4) * shadeMax)
        node.width = getWidth(node)
        node.thickest = Math.max(thin, ...node.kids.map(getWidth))
        node.end = node.parent ? clamp(node.thickest * 1.05, node.width * .55, node.width) : node.width * .68
    }
    const byDepth = [...tree.list].sort((a, b) => a.depth - b.depth || a.shade - b.shade)
    for (const node of byDepth) {
        const { parent, width, end, shade } = node
        // wider where it grows out of a thick branch, the strongest ones most of all
        const start = !parent ? width * 1.35 : width < .8 ? width : width + Math.max(0, parent.end - width) * .85 * width / parent.thickest
        addBranch('wood', node, mix(colour.wood, colour.twig, shade / shadeMax), start, end)
    }

    const shades = 12
    const leafLength = 3.8 * unit * all.leafSize
    for (const { x, y, turn, size, shade } of leaves) {
        const height = (box.bottom - y) / (box.bottom - box.top)
        const step = Math.round(clamp(shade * (1 - all.rising) + height * all.rising, 0, 1) * (shades - 1))
        // two curves from one tip to the other
        const dx = Math.sin(turn) * leafLength * size / 2, dy = -Math.cos(turn) * leafLength * size / 2
        const px = toX(x), py = toY(y)
        const tip = `${round(px + dx)} ${round(py + dy)}`, end = `${round(px - dx)} ${round(py - dy)}`
        add('leaves', mix(colour.leaf, colour.leaf2, step / (shades - 1)), 0, .8,
            `M${end}Q${round(px - dy * 1.1)} ${round(py + dx * 1.1)} ${tip}Q${round(px + dy * 1.1)} ${round(py - dx * 1.1)} ${end}Z`)
    }

    const addDot = (layer, x, y, colour, size) => {
        const left = round(x - size), right = round(x + size), r = round(size), middle = round(y)
        add(layer, colour, 0, 1, `M${left} ${middle}A${r} ${r} 0 1 1 ${right} ${middle}A${r} ${r} 0 1 1 ${left} ${middle}Z`)
    }

    // the ways to the reflexicons. The ones without fillers come last, so that they are never hidden behind the others
    const addWinners = (layer, winners, colour) => {
        const ends = winners.filter((node) => !node.kids.some((kid) => kid.sols > 0))
        const radius = 2.3 * unit * all.dots * (ends.length > 60 ? .4 : 1)
        if (all.ways > 0) {
            winners.forEach((node) => {
                const width = clamp(getWidth(node) * .3, .35 * unit, 1.6 * unit) * all.ways
                addBranch(`${layer} ways`, node, colour, Math.min(width, .79), Math.min(width, .79))
            })
        }
        if (radius > 0) {
            ends.forEach(({ x, y }) => { addDot(`${layer} rings`, toX(x), toY(y), all.paper, radius * 1.3) })
            ends.forEach(({ x, y }) => { addDot(`${layer} dots`, toX(x), toY(y), colour, radius) })
        }
    }
    const winners = tree.list.filter((node) => node.sols > 0 && node.depth > 0)
    if (all.fillers) { addWinners('fruit', winners.filter((node) => node.pure === 0), colour.fruit) }
    addWinners('pure', winners.filter((node) => node.pure > 0), colour.pure)

    // The branches that grow out of the trunk differ in how often the first letter is used, those that grow out of them in the second one
    const [firstLetter, secondLetter] = tree.data.order
    const [letterFont, numberFont] = getFonts(all.font)
    const letters = []
    const first = layFirstLetter(firstLetter, letterFont, { x: toX(0), y: toY(0), width: tree.root.width, height: shape.trunk * scale }, unit)
    if (all.firstLetter) { letters.push(first.isCarved ? { ...first, colour: all.paper } : first) }
    if (all.secondLetter) {
        const nodes = [...tree.root.kids].sort((a, b) => a.angle - b.angle)
        // the line goes around the first fork, and on for some millimeters at the end where the letter is
        const getEnd = (node, side) => (distance) => {
            const length = Math.hypot(node.x, node.y), angle = node.angle + side * distance * unit / (length * scale)
            return [toX(Math.sin(angle) * length), toY(-Math.cos(angle) * length)]
        }
        const ends = [getEnd(nodes.at(-1), 1), getEnd(nodes[0], -1)].map((getPoint) => {
            const [x, y] = getPoint(22)
            const isClose = (point) => Math.hypot(toX(point.x) - x, toY(point.y) - y) < 12 * unit
            const isOutside = x < place.left || x > place.left + place.width
            return { getPoint, crowd: isOutside ? Infinity : [...tree.list, ...leaves].filter(isClose).length }
        })
        const isRight = ends[0].crowd <= ends[1].crowd
        const { getPoint } = ends[isRight ? 0 : 1]
        const points = nodes.map((node) => [toX(node.x), toY(node.y)])
        if (!isRight) { points.reverse() }

        const dots = []
        let left = 0, before = points[0]
        for (const point of smooth([...points, getPoint(7), getPoint(14)])) {
            left -= Math.hypot(point[0] - before[0], point[1] - before[1])
            if (left <= 0) { dots.push(point); left += 2.2 * unit }
            before = point
        }
        // with some of the paper's colour around them, for the dark branches
        dots.forEach(([x, y]) => { addDot('line rings', x, y, all.paper, .8 * unit) })
        dots.forEach(([x, y]) => { addDot('line', x, y, all.ink, .48 * unit) })
        letters.push(layLetter(secondLetter, letterFont, Math.min(14 * unit, first.size * .8), ...getPoint(22)))
    }
    if (all.numbers) {
        // each on its own branch: at the end of it, or closer to the trunk if another one is there already. Without any room it is left out
        const radius = 3.5 * unit
        const taken = []
        for (const node of [...tree.root.kids].sort((a, b) => b.size - a.size)) {
            for (let share = 1; share > .35; share -= .02) {
                const [x, y] = getBranchPoint(node, share)
                if (taken.some((other) => Math.hypot(other.x - x, other.y - y) < 1.9 * radius)) { continue }
                taken.push({ x, y })
                addDot('numbers', x, y, all.paper, radius)
                letters.push(layLetter(String(node.count), numberFont, 4.8 * unit, x, y))
                break
            }
        }
    }

    return { ...place, texts: [...place.texts, ...letters], scale, parts: [...parts.values()].map((part) => ({ ...part, outline: part.outline.join('') })) }
}

function paint (canvas, poster, all, pixelsPerMillimeter) {
    const { paper, parts, texts } = poster
    canvas.width = Math.round(paper.width * pixelsPerMillimeter)
    canvas.height = Math.round(paper.height * pixelsPerMillimeter)
    const context = canvas.getContext('2d')
    context.scale(canvas.width / paper.width, canvas.height / paper.height)
    context.fillStyle = all.paper
    context.fillRect(0, 0, paper.width, paper.height)
    context.lineCap = 'round'

    for (const { colour, width, alpha, outline } of parts) {
        context.globalAlpha = alpha
        const path = new Path2D(outline)
        if (width > 0) {
            context.strokeStyle = colour
            context.lineWidth = width
            context.stroke(path)
        } else {
            context.fillStyle = colour
            context.fill(path)
        }
    }

    context.globalAlpha = 1
    context.textAlign = 'center'
    for (const { text, font, size, x, y, colour = all.ink } of texts) {
        context.fillStyle = colour
        context.font = `${size}px ${font}`
        context.fillText(text, x, y)
    }
}

function toSvg (poster, all) {
    const { paper, parts, texts } = poster
    const escape = (text) => text.replace(/[&<>"]/g, (char) => `&#${char.charCodeAt(0)};`)
    const paths = parts.map(({ colour, width, alpha, outline }) => {
        const look = width > 0 ? `fill="none" stroke="${colour}" stroke-width="${width}" stroke-linecap="round"` : `fill="${colour}"`
        return `<path ${look}${alpha < 1 ? ` opacity="${alpha}"` : ''} d="${outline}"/>`
    })
    const lines = texts.map(({ text, font, size, x, y, colour = all.ink }) => {
        const look = `font-family="${font}" font-size="${round(size)}" fill="${colour}" text-anchor="middle"`
        return `<text x="${round(x)}" y="${round(y)}" ${look}>${escape(text)}</text>`
    })
    return `<svg xmlns="http://www.w3.org/2000/svg" width="${paper.width}mm" height="${paper.height}mm" viewBox="0 0 ${paper.width} ${paper.height}">
<rect width="${paper.width}" height="${paper.height}" fill="${all.paper}"/>
${[...paths, ...lines].join('\n')}
</svg>`
}

// ---------------------------------------------------------------- saving

function download (content, type, ending) {
    const link = document.createElement('a')
    link.href = URL.createObjectURL(content instanceof Blob ? content : new Blob([content], { type }))
    link.download = `${store.language.toLowerCase().replace(' ', '-')}-${getPaper(store.all).width}x${getPaper(store.all).height}mm${ending}`
    link.click()
    setTimeout(() => { URL.revokeObjectURL(link.href) }, 60000)
}

// Tells how large the picture is on paper: adds a pHYs chunk right after the header of the PNG
async function setDensity (blob, dotsPerMeter) {
    const bytes = new Uint8Array(await blob.arrayBuffer())
    const chunk = new DataView(new ArrayBuffer(21))
    chunk.setUint32(0, 9)
    ;[...'pHYs'].forEach((char, index) => { chunk.setUint8(4 + index, char.charCodeAt(0)) })
    chunk.setUint32(8, dotsPerMeter)
    chunk.setUint32(12, dotsPerMeter)
    chunk.setUint8(16, 1)
    let check = ~0
    for (let i = 4; i < 17; i++) {
        check ^= chunk.getUint8(i)
        for (let bit = 0; bit < 8; bit++) { check = check >>> 1 ^ (check & 1 ? 0xEDB88320 : 0) }
    }
    chunk.setUint32(17, ~check >>> 0)
    return new Blob([bytes.subarray(0, 33), chunk.buffer, bytes.subarray(33)], { type: 'image/png' })
}

const describeNow = () => describePoster(getTree(store.language), getOwn(store.language), store.all)

async function makePng () {
    const dpi = 300
    const canvas = document.createElement('canvas')
    paint(canvas, describeNow(), store.all, dpi / 25.4)
    const blob = await new Promise((resolve) => { canvas.toBlob(resolve, 'image/png') })
    canvas.width = canvas.height = 0 // gives the memory back right away, that is 200 MB for B2
    if (!blob) { throw new Error('This paper is too large for the browser. The PDF is sharp at any size.') }
    return setDensity(blob, Math.round(dpi / .0254))
}

function preparePrint () {
    byId('print').innerHTML = toSvg(describeNow(), store.all)
}

// ---------------------------------------------------------------- the page

let isLarge = false, fitting = null, isWaiting = false

function draw () {
    const poster = describeNow()
    const { width, height } = poster.paper
    const stage = byId('stage'), canvas = byId('paper')
    const fitted = Math.min((stage.clientWidth - 44) / width, (stage.clientHeight - 44) / height)
    const scale = isLarge ? 96 / 25.4 : fitted // CSS pixels per millimeter, large is the real size
    paint(canvas, poster, store.all, scale * (window.devicePixelRatio || 1))
    canvas.style.width = `${width * scale}px`
    canvas.style.height = `${height * scale}px`
    canvas.classList.toggle('large', isLarge)
    byId('page').textContent = `@page { size: ${width}mm ${height}mm; margin: 0; }`
    const cut = poster.paper.cut ? ', 3 mm of that on every side are to be cut off' : ''
    byId('info').textContent = `${width} × ${height} mm${cut}. Click on the poster to see it in its real size.`
}

// At most once per frame
function refresh () {
    if (isWaiting || !trees) { return }
    isWaiting = true
    requestAnimationFrame(() => { isWaiting = false; draw() })
}

function showValues () {
    const own = getOwn(store.language)
    for (const [group, entries] of Object.entries(sliders)) {
        for (const name in entries) {
            const value = group === 'shape' ? own.shape[name] : store.all[name]
            byId(name).value = value
            byId(name).nextElementSibling.textContent = Math.round(value * 100) / 100
        }
    }
    for (const name in switches) { byId(name).checked = store.all[name] }
    for (const name in colours) { byId(`colour-${name}`).value = store.all[name] }
    for (const name of ['size', 'font']) { byId(name).value = store.all[name] }
    document.querySelectorAll('[data-direction]').forEach((button) => {
        button.setAttribute('aria-pressed', button.dataset.direction === store.all.direction)
    })
    for (const name of ['title', 'line', 'text']) { byId(name).value = own[name] }
    byId('language').value = store.language

    const choices = reflexicons[store.language].map((text, index) => new Option(`${index + 1}: ${text}`, index + 1))
    byId('which').replaceChildren(new Option(choices.length > 0 ? 'Choose a reflexicon' : 'There are no reflexicons', 0), ...choices)
    byId('which').disabled = choices.length === 0
}

function change () {
    remember()
    showValues()
    refresh()
}

// Fits the shape a few tries per frame, so the tree can be watched while it grows into the paper
function fit () {
    const name = store.language, own = getOwn(name), tree = getTree(name)
    const place = getPlace(own, store.all)
    const tries = fitShape(tree, { ...own.shape }, place.width / place.height)
    const mine = fitting = {}
    own.isFitted = true

    const next = () => {
        if (fitting !== mine) { return }
        const end = performance.now() + 25
        let isBetter = false, result
        do {
            result = tries.next()
            if (result.done) { break }
            if (result.value.isBetter) { own.shape = result.value.shape; isBetter = true }
        } while (performance.now() < end)
        if (isBetter) { showValues(); draw() }
        if (result.done) { fitting = null; change() } else { requestAnimationFrame(next) }
    }
    next()
}

function show (name) {
    fitting = null
    store.language = name
    const isNew = !getOwn(name).isFitted
    change()
    if (isNew) { fit() }
}

function addSliders (group) {
    for (const [name, [label, min, max, step]] of Object.entries(sliders[group])) {
        const row = document.createElement('label')
        row.className = 'slider'
        const input = Object.assign(document.createElement('input'), { type: 'range', id: name, min, max, step })
        input.addEventListener('input', () => {
            fitting = null
            const target = group === 'shape' ? getOwn(store.language).shape : store.all
            target[name] = Number(input.value)
            change()
        })
        row.append(label, input, document.createElement('output'))
        byId(group).append(row)
    }
}

Object.keys(sliders).forEach(addSliders)

for (const [name, label] of Object.entries(switches)) {
    const row = document.createElement('label')
    const input = Object.assign(document.createElement('input'), { type: 'checkbox', id: name })
    input.addEventListener('change', () => { store.all[name] = input.checked; change() })
    row.append(input, label)
    byId('switches').append(row)
}

for (const [name, label] of Object.entries(colours)) {
    const row = document.createElement('label')
    const input = Object.assign(document.createElement('input'), { type: 'color', id: `colour-${name}` })
    input.addEventListener('input', () => { store.all[name] = input.value; change() })
    row.append(input, label)
    byId('colours').append(row)
}

for (const name in themes) {
    const button = document.createElement('button')
    const theme = toTheme(name)
    button.append(...['paper', 'wood', 'leaf', 'leaf2', 'pure'].map((part) => {
        const swatch = document.createElement('i')
        swatch.style.background = theme[part]
        return swatch
    }), name)
    button.addEventListener('click', () => { Object.assign(store.all, theme, { hue: 0, strength: 1, light: 0 }); change() })
    byId('themes').append(button)
}

byId('size').append(...Object.keys(sizes).map((name) => new Option(name)))
byId('font').append(...Object.keys(fonts).map((name) => new Option(name)))

byId('language').addEventListener('change', (event) => { show(event.target.value) })
function changePaper (name, value) {
    if (store.all[name] === value) { return }
    store.all[name] = value
    for (const own of Object.values(store.own)) { own.isFitted = false } // other proportions
    show(store.language)
}
byId('size').addEventListener('change', (event) => { changePaper('size', event.target.value) })
document.querySelectorAll('[data-direction]').forEach((button) => {
    button.addEventListener('click', () => { changePaper('direction', button.dataset.direction) })
})
byId('font').addEventListener('change', (event) => { store.all.font = event.target.value; change() })
for (const name of ['title', 'line', 'text']) {
    byId(name).addEventListener('input', (event) => { getOwn(store.language)[name] = event.target.value; remember(); refresh() })
}
byId('which').addEventListener('change', (event) => {
    const index = Number(event.target.value)
    if (index) { getOwn(store.language).text = toSentence(store.language, index - 1); change() }
})

byId('fit').addEventListener('click', fit)
byId('another').addEventListener('click', () => {
    getOwn(store.language).shape.seed = Math.floor(Math.random() * 1e6)
    fit()
})
byId('original').addEventListener('click', () => { fitting = null; getOwn(store.language).shape = { ...originalShape }; change() })
byId('reset').addEventListener('click', () => {
    if (!confirm('Forget all changes, for all languages?')) { return }
    store = { language: store.language, all: { ...common }, own: {} }
    show(store.language)
})

byId('paper').addEventListener('click', (event) => {
    const { offsetX, offsetY, target } = event
    const x = offsetX / target.clientWidth, y = offsetY / target.clientHeight
    isLarge = !isLarge
    draw()
    const stage = byId('stage')
    if (isLarge) { stage.scrollTo(x * stage.scrollWidth - stage.clientWidth / 2, y * stage.scrollHeight - stage.clientHeight / 2) }
})
addEventListener('resize', refresh)

byId('svg').addEventListener('click', () => { download(toSvg(describeNow(), store.all), 'image/svg+xml', '.svg') })
byId('png').addEventListener('click', async ({ target }) => {
    target.disabled = true
    try { download(await makePng(), '', '-300dpi.png') } catch (error) { alert(error.message) } finally { target.disabled = false }
})
byId('pdf').addEventListener('click', () => { print() })
addEventListener('beforeprint', preparePrint)
addEventListener('afterprint', () => { byId('print').replaceChildren() })

loadTrees().then((loaded) => {
    trees = loaded
    byId('language').append(...Object.keys(trees).map((name) => new Option(name)))
    show(store.language)
}, (error) => {
    byId('stage').textContent = `The trees could not be loaded (${error.message}). This page needs a web server: npm start`
})
