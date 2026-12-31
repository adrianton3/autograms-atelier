(() => {
	'use strict'

	// Finds all reflexicons or autograms for any list of numerals. This is the same search as in by-numeral/search.cpp,
	// how it works is explained there. The differences are:
	//
	// - there can be text after the last letter as well
	// - a solution is only reported once, together with the number of ways to choose the letters for "one x"
	// - it is split into tasks, so that every worker can search a part of it

	const lettersMax = 31
	const numeralsMax = 250
	const lengthMax = 255
	const taskDepth = 3 // how many numerals are already chosen in a task

	// All letters of a text in lower case; accents that are separate characters don't count
	function getLetters (text) {
		return [...text].flatMap((char) => [...char.toLowerCase()]).filter((char) => /\p{L}/u.test(char))
	}

	// One numeral per line, starting with 1, with @ where the letter goes. If the ending depends on the letter then there is
	// a line for every ending: "@:n = abcde"
	function parseNumerals (text) {
		const lines = text.split('\n').map((line) => line.trim()).filter((line) => line !== '')
		const isEnding = (line) => line.startsWith('@') && line.includes('=')

		const endings = lines.filter(isEnding).map((line) => {
			const equals = line.indexOf('=')
			return { text: line.slice(1, equals).trim(), letters: getLetters(line.slice(equals + 1)) }
		})

		const numerals = lines.filter((line) => !isEnding(line))
		if (numerals.length < 2) { throw new Error('At least 2 numerals are needed') }
		if (numerals.length > numeralsMax) { throw new Error(`More than ${numeralsMax} numerals`) }

		const isPlain = numerals.every((numeral) => !numeral.includes('@'))
		const withLetter = isPlain ? numerals.map((numeral) => `${numeral} @`) : numerals
		withLetter.forEach((numeral, index) => {
			if (!numeral.includes('@')) { throw new Error(`There is no @ in numeral ${index + 1}: ${numeral}`) }
			if (getLetters(numeral).length > lengthMax) { throw new Error(`Numeral ${index + 1} is too long`) }
		})

		return { numerals: ['', ...withLetter], endings }
	}

	// The opposite, for the languages that come with this project
	function stringifyNumerals ({ numerals, endings }) {
		if (endings == null) { return numerals.slice(1).join('\n') }

		return [
			...numerals.slice(1).map((numeral) => `${numeral} @`),
			...Object.entries(endings).filter(([ending]) => ending !== '').map(([ending, letters]) => `@${ending} = ${letters}`),
		].join('\n')
	}

	function countWays (total, chosen) {
		let ways = 1
		for (let i = 1; i <= chosen; i++) { ways = ways * (total - chosen + i) / i }
		return Math.round(ways)
	}

	// All letters that are used by the numerals, by the rest of the sentence and by the endings that can appear
	function getUsedLetters (numerals, endings, rest) {
		const used = new Set(getLetters([...numerals, rest].join(' ')))

		for (let before = 0; before !== used.size;) {
			before = used.size
			endings
				.filter((ending) => ending.letters.some((letter) => used.has(letter)))
				.forEach((ending) => { getLetters(ending.text).forEach((letter) => { used.add(letter) }) })
		}

		return [...used]
	}

	// `alphabet` tells the order in which letters are written. With `isWholeAlphabet` its other letters can appear as well,
	// each of them once
	function makeSearch ({ numeralsText, intro = '', lastSeparator = '', outro = '', alphabet = '', isWholeAlphabet = false }) {
		const { numerals, endings: endingsListed } = parseNumerals(numeralsText)
		const rest = `${intro} ${lastSeparator} ${outro}`
		const isSentence = rest.trim() !== ''

		const countIn = (text, letter) => getLetters(text).filter((other) => other === letter).length

		// The counts have to be sorted all the time, which is faster if the most frequent letters go first
		const allNumerals = numerals.join(' ')
		const letters = getUsedLetters(numerals, endingsListed, rest)
			.map((letter) => ({ letter, frequency: countIn(allNumerals, letter) }))
			.sort((a, b) => b.frequency - a.frequency)
			.map(({ letter }) => letter)

		const letterCount = letters.length
		if (letterCount > lettersMax) { throw new Error(`More than ${lettersMax} different letters: ${[...letters].sort().join(' ')}`) }

		const alphabetLetters = [...new Set(getLetters(alphabet))]
		const moreLetters = isWholeAlphabet ? alphabetLetters.filter((letter) => !letters.includes(letter)) : []

		const getSupply = (text) => {
			const counts = new Array(letterCount).fill(0)
			getLetters(text).forEach((letter) => { counts[letters.indexOf(letter)]++ })
			return counts
		}
		const getSum = (counts) => counts.reduce((sum, count) => sum + count, 0)

		// ---------------------------------------------------------------- what each part supplies

		const numeralMax = numerals.length - 1
		const size = numeralMax + 1

		const supply = new Uint8Array(size * letterCount) // [numeral][letter]
		const balances = new Int16Array(size)
		for (let numeral = 1; numeral <= numeralMax; numeral++) {
			const counts = getSupply(numerals[numeral])
			supply.set(counts, numeral * letterCount)
			balances[numeral] = numeral - 1 - getSum(counts)
		}

		const supplyOfRest = getSupply(rest)
		const restLength = getSum(supplyOfRest)
		if (restLength > lengthMax) { throw new Error('The sentence is too long') }

		// the first one is for letters without an ending
		const endings = [{ text: '', letters: [] }, ...endingsListed]
		const endingOf = new Uint8Array(letterCount)
		{
			const listed = new Set
			endingsListed.forEach((ending, index) => {
				ending.letters.forEach((letter) => {
					if (listed.has(letter)) { throw new Error(`There are two endings for ${letter}`) }
					listed.add(letter)
					if (letters.includes(letter)) { endingOf[letters.indexOf(letter)] = index + 1 }
				})
			})
		}
		endings.forEach((ending, index) => {
			ending.letterCount = endingOf.filter((other) => other === index).length
			ending.supply = ending.letterCount > 0 ? getSupply(ending.text) : getSupply('')
			ending.length = getSum(ending.supply)
		})

		// [lowest][highest]: for any numeral between those two
		const rangeLeast = new Uint8Array(size * size * letterCount)
		const rangeMost = new Uint8Array(size * size * letterCount)
		const rangeBalanceLeast = new Int16Array(size * size)
		const rangeBalanceMost = new Int16Array(size * size)
		const rangeSize = new Int32Array(size * size)

		for (let low = 2; low <= numeralMax; low++) {
			const least = new Uint8Array(letterCount).fill(255)
			const most = new Uint8Array(letterCount)
			let balanceLeast = Infinity
			let balanceMost = -Infinity

			for (let high = low; high <= numeralMax; high++) {
				let difference = 0
				for (let j = 0; j < letterCount; j++) {
					least[j] = Math.min(least[j], supply[high * letterCount + j])
					most[j] = Math.max(most[j], supply[high * letterCount + j])
					difference += most[j] - least[j]
				}
				balanceLeast = Math.min(balanceLeast, balances[high])
				balanceMost = Math.max(balanceMost, balances[high])

				const range = low * size + high
				rangeLeast.set(least, range * letterCount)
				rangeMost.set(most, range * letterCount)
				rangeBalanceLeast[range] = balanceLeast
				rangeBalanceMost[range] = balanceMost
				rangeSize[range] = 1000 * (high - low + 4) / (difference + 1)
			}
		}

		// ---------------------------------------------------------------- searching

		const makeState = () => ({
			low: new Uint8Array(lettersMax), // the lowest and the highest numeral for each place; 0 where there is no place
			high: new Uint8Array(lettersMax),
			open: 0, // the places that can still have different numerals, one bit for each
			supplied: new Uint16Array(lettersMax), // how often each letter appears in everything that is settled
			balance: 0, // what the balances of the numerals in the open places have to add up to
			placeCount: 0,
			fillerCount: 0, // the number of entries like "one x"
			usedCounts: new Uint8Array(endings.length), // how many of the letters with each ending are used, without fillers
		})

		function copyState (from, to) {
			for (let j = 0; j < letterCount; j++) {
				to.low[j] = from.low[j]
				to.high[j] = from.high[j]
				to.supplied[j] = from.supplied[j]
			}
			for (let k = 0; k < endings.length; k++) { to.usedCounts[k] = from.usedCounts[k] }
			to.open = from.open
			to.balance = from.balance
			to.placeCount = from.placeCount
			to.fillerCount = from.fillerCount
		}

		const firstPlace = (open) => 31 - Math.clz32(open & -open)

		// The count of each letter is one higher than how often it is supplied, for the entry itself. Highest first
		function sortCounts (supplied, sorted) {
			for (let j = 0; j < letterCount; j++) {
				const count = supplied[j] === 0 ? 0 : supplied[j] + 1
				let k = j
				for (; k > 0 && sorted[k - 1] < count; k--) { sorted[k] = sorted[k - 1] }
				sorted[k] = count
			}
		}

		const impossible = 0
		const same = 1
		const changed = 2

		const sortedLeast = new Uint16Array(lettersMax)
		const sortedMost = new Uint16Array(lettersMax)

		// The numerals have to be the same as the counts, and both are sorted
		function compareWithCounts (state, least, most) {
			const { low, high } = state
			sortCounts(least, sortedLeast)
			sortCounts(most, sortedMost)

			let result = same
			for (let place = 0; place < letterCount; place++) {
				if (sortedLeast[place] > high[place] || sortedMost[place] < low[place]) { return impossible }
				if (sortedLeast[place] > low[place]) {
					low[place] = sortedLeast[place]
					result = changed
				}
				if (sortedMost[place] < high[place]) {
					high[place] = sortedMost[place]
					result = changed
				}
				if (low[place] > high[place]) { return impossible }
			}
			return result
		}

		const narrowLeast = new Uint16Array(lettersMax)
		const narrowMost = new Uint16Array(lettersMax)
		const narrowRanges = new Int32Array(lettersMax)
		const usedLeast = new Uint8Array(endings.length)
		const usedMost = new Uint8Array(endings.length)

		// Finds out how low and how high the numerals can be. Returns false if this can't turn out right anymore
		function narrow (state) {
			const { low, high, supplied, usedCounts } = state

			while (true) {
				for (let rest = state.open; rest !== 0; rest &= rest - 1) {
					const place = firstPlace(rest)
					const numeral = low[place]
					if (numeral !== high[place]) { continue }

					for (let j = 0; j < letterCount; j++) { supplied[j] += supply[numeral * letterCount + j] }
					state.balance -= balances[numeral]
					state.open ^= 1 << place
				}

				let balanceLeast = 0
				let balanceMost = 0
				for (let j = 0; j < letterCount; j++) { narrowLeast[j] = narrowMost[j] = supplied[j] }
				for (let rest = state.open; rest !== 0; rest &= rest - 1) {
					const place = firstPlace(rest)
					const range = low[place] * size + high[place]
					narrowRanges[place] = range
					for (let j = 0; j < letterCount; j++) {
						narrowLeast[j] += rangeLeast[range * letterCount + j]
						narrowMost[j] += rangeMost[range * letterCount + j]
					}
					balanceLeast += rangeBalanceLeast[range]
					balanceMost += rangeBalanceMost[range]
				}
				if (state.balance < balanceLeast || state.balance > balanceMost) { return false }

				// the right number of letters is used
				usedLeast.fill(0)
				usedMost.fill(0)
				for (let j = 0; j < letterCount; j++) {
					if (narrowLeast[j] > 0) { usedLeast[endingOf[j]]++ }
					if (narrowMost[j] > 0) { usedMost[endingOf[j]]++ }
				}
				for (let k = 0; k < endings.length; k++) {
					if (usedLeast[k] > usedCounts[k] || usedMost[k] < usedCounts[k]) { return false }
				}

				let result = compareWithCounts(state, narrowLeast, narrowMost)
				if (result === impossible) { return false }

				// the balance of each numeral has to make up for the others
				for (let rest = state.open; rest !== 0; rest &= rest - 1) {
					const place = firstPlace(rest)
					const range = narrowRanges[place]
					const from = state.balance - (balanceMost - rangeBalanceMost[range])
					const to = state.balance - (balanceLeast - rangeBalanceLeast[range])
					if (from <= rangeBalanceLeast[range] && rangeBalanceMost[range] <= to) { continue }

					while (low[place] <= high[place] && (balances[low[place]] < from || balances[low[place]] > to)) {
						low[place]++
						result = changed
					}
					while (low[place] <= high[place] && (balances[high[place]] < from || balances[high[place]] > to)) {
						high[place]--
						result = changed
					}
					if (low[place] > high[place]) { return false }
				}

				if (result === same) { return true }
			}
		}

		// Every numeral that is chosen needs a state of its own, and what the other places supply
		const levels = new Array(lettersMax + 1).fill(null).map(() => ({
			state: makeState(),
			othersLeast: new Uint16Array(lettersMax),
			othersMost: new Uint16Array(lettersMax),
		}))
		const least = new Uint16Array(lettersMax)
		const most = new Uint16Array(lettersMax)

		// Chooses the numerals of the open places; calls onTask(state) instead of going on once `depth` of them are chosen
		function searchFrom (state, level, depth, onSolution, onTask) {
			if (state.open === 0) {
				if (state.placeCount + state.fillerCount > 0) { onSolution(getSolution(state)) }
				return
			}
			if (level === depth) { return onTask(state) }

			// The next place is one with few numerals left, but they should also tell a lot
			let best = -1
			let bestSize = Infinity
			for (let rest = state.open; rest !== 0; rest &= rest - 1) {
				const place = firstPlace(rest)
				const placeSize = rangeSize[state.low[place] * size + state.high[place]]
				if (placeSize < bestSize) {
					best = place
					bestSize = placeSize
				}
			}

			const { state: next, othersLeast, othersMost } = levels[level]
			let balanceLeast = 0
			let balanceMost = 0
			for (let j = 0; j < letterCount; j++) { othersLeast[j] = othersMost[j] = state.supplied[j] }
			for (let rest = state.open ^ (1 << best); rest !== 0; rest &= rest - 1) {
				const place = firstPlace(rest)
				const range = state.low[place] * size + state.high[place]
				for (let j = 0; j < letterCount; j++) {
					othersLeast[j] += rangeLeast[range * letterCount + j]
					othersMost[j] += rangeMost[range * letterCount + j]
				}
				balanceLeast += rangeBalanceLeast[range]
				balanceMost += rangeBalanceMost[range]
			}

			for (let numeral = state.high[best]; numeral >= state.low[best]; numeral--) {
				// most numerals don't fit, and for that it is enough to look at the others once
				const balance = state.balance - balances[numeral]
				if (balance < balanceLeast || balance > balanceMost) { continue }

				// those before it can't be lower and those after it can't be higher
				copyState(state, next)
				for (let place = 0; place <= best; place++) { next.low[place] = Math.max(next.low[place], numeral) }
				for (let place = best; place < letterCount; place++) { next.high[place] = Math.min(next.high[place], numeral) }

				for (let j = 0; j < letterCount; j++) {
					least[j] = othersLeast[j] + supply[numeral * letterCount + j]
					most[j] = othersMost[j] + supply[numeral * letterCount + j]
				}
				if (compareWithCounts(next, least, most) !== impossible && narrow(next)) {
					searchFrom(next, level + 1, depth, onSolution, onTask)
				}
			}
		}

		// Chooses how many letters with each ending are used, from `index` on, and calls callback(state) for all that could work
		function chooseUsed (state, index, callback) {
			if (index === endings.length) {
				const unusedCount = letterCount - state.placeCount
				if (state.fillerCount > unusedCount + moreLetters.length) { return }

				const start = makeState()
				copyState(state, start)
				start.low.fill(2, 0, start.placeCount)
				start.high.fill(numeralMax, 0, start.placeCount)
				start.open = 2 ** start.placeCount - 1
				if (narrow(start)) { callback(start) }
				return
			}

			const next = makeState()
			copyState(state, next)
			for (let count = 0; count <= endings[index].letterCount; count++) {
				next.usedCounts[index] = count
				chooseUsed(next, index + 1, callback)
				for (let j = 0; j < letterCount; j++) { next.supplied[j] += endings[index].supply[j] }
				next.balance += endings[index].length
				next.placeCount++
			}
		}

		// Splits the search into tasks; solutions that turn up on the way are already reported
		function getTasks (onSolution) {
			const tasks = []
			const onTask = (state) => {
				const task = makeState()
				copyState(state, task)
				tasks.push(task)
			}

			for (let fillerCount = 0; fillerCount <= letterCount + moreLetters.length; fillerCount++) {
				const state = makeState()
				state.fillerCount = fillerCount
				for (let j = 0; j < letterCount; j++) { state.supplied[j] = supplyOfRest[j] + fillerCount * supply[letterCount + j] }
				state.balance = restLength - fillerCount * balances[1]
				chooseUsed(state, 0, (start) => { searchFrom(start, 0, taskDepth, onSolution, onTask) })
			}

			return tasks
		}

		function runTask (task, onSolution) { searchFrom(task, 0, -1, onSolution, null) }

		// ---------------------------------------------------------------- solutions

		// Letters that aren't in the alphabet, like é, go after the one they are made of
		const orderOf = (letter) => {
			const index = alphabetLetters.indexOf(letter)
			if (index !== -1) { return index }
			const baseIndex = alphabetLetters.indexOf(letter.normalize('NFD')[0])
			return baseIndex !== -1 ? baseIndex + .5 : alphabetLetters.length
		}
		const compareLetters = (a, b) => orderOf(a) - orderOf(b) || (a < b ? -1 : 1)

		// Everything else is worked out from the counts that are higher than 1, by letter, and the number of fillers
		function getSolution (state) {
			const counts = {}
			letters.forEach((letter, index) => {
				if (state.supplied[index] > 0) { counts[letter] = state.supplied[index] + 1 }
			})
			return { counts, fillerCount: state.fillerCount }
		}

		function getEntry (letter, count) {
			const ending = count > 1 ? endings.find(({ letters }) => letters.includes(letter))?.text ?? '' : ''
			return numerals[count].replaceAll('@', () => `${letter}${ending}`)
		}

		// Letters that aren't used otherwise can be chosen freely for "one x", these are the first ones in the alphabet
		function describe ({ counts, fillerCount }) {
			const unused = [...letters, ...moreLetters].filter((letter) => counts[letter] == null).sort(compareLetters)
			const all = { ...counts }
			unused.slice(0, fillerCount).forEach((letter) => { all[letter] = 1 })

			return {
				text: stringifySentence(Object.keys(all).sort(compareLetters).map((letter) => getEntry(letter, all[letter]))),
				counts: all,
				fillerCount,
				ways: countWays(unused.length, fillerCount),
				isPangram: alphabetLetters.length > 0 && alphabetLetters.every((letter) => all[letter] != null),
			}
		}

		function stringifySentence (entries) {
			const join = (parts) => parts.filter((part) => part !== '')
				.reduce((text, part) => text === '' || /^[,.;:!?)]/.test(part) ? `${text}${part}` : `${text} ${part}`, '')

			if (!isSentence) { return entries.join(', ') }

			const text = join([
				intro.trim(),
				...(lastSeparator.trim() !== ''
					? [entries.slice(0, -1).join(', '), lastSeparator.trim(), entries.at(-1)]
					: [entries.join(', ')]
				),
				outro.trim(),
			])
			return /[.!?…]$/.test(text) ? text : `${text}.`
		}

		// Shows where the texts go; the counts are made up
		function getExample () {
			const [first = 'a', ...others] = alphabetLetters
			const [beforeLast = 'y', last = 'z'] = others.slice(-2)
			return stringifySentence([getEntry(first, 2), '…', getEntry(beforeLast, Math.min(3, numeralMax)), getEntry(last, 1)])
		}

		return { getTasks, runTask, describe, getExample, numeralMax }
	}

	const exported = { getLetters, parseNumerals, stringifyNumerals, makeSearch }

	if (typeof window === 'undefined' && typeof WorkerGlobalScope === 'undefined') {
		Object.assign(module.exports, exported)
	} else {
		auto.runner = auto.runner || {}
		Object.assign(auto.runner, { byNumeral: exported })
	}
})()
