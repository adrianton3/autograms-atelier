(() => {
	'use strict'

	const updateInterval = 200 // ms

	const ui = new auto.Ui({
		languages: auto.languages,
		threadCountMax: navigator.hardwareConcurrency,
		handleRun,
		handleStop,
		handleChange,
	})

	let current = null // the search that is running

	ui.setLanguage('english')
	{
		const savedState = auto.persist.load()
		if (savedState != null) { ui.setState(savedState) }
	}
	ui.setRunning(false)
	handleChange()

	function getKind ({ intro, lastSeparator, outro }) { return intro || lastSeparator || outro ? 'autogram' : 'reflexicon' }

	function stringifyCount (count, kind) { return `${count.toLocaleString('en')} ${kind}${count === 1 ? '' : 's'}` }

	// Tells right away if something is wrong with the numerals, and shows where the texts go
	function handleChange () {
		if (current != null) { return }

		try {
			ui.setPreview(auto.runner.byNumeral.makeSearch(ui.getParameters()).getExample())
			ui.clearError()
		} catch (error) {
			ui.setPreview('')
			ui.setStatus(error.message, true)
		}
	}

	function handleRun () {
		if (current != null) { return }

		const parameters = ui.getParameters()
		const kind = getKind(parameters)

		let search
		try {
			search = auto.runner.byNumeral.makeSearch(parameters)
		} catch (error) {
			ui.setStatus(error.message, true)
			return
		}

		auto.persist.save(ui.getState())
		ui.clear()
		ui.setRunning(true)

		const startTime = performance.now()
		let progress = 0
		let foundCount = 0
		let waiting = [] // solutions that aren't shown yet

		function update () {
			if (waiting.length > 0) {
				ui.addSolutions(waiting.map(search.describe), parameters.isWholeAlphabet)
				waiting = []
			}
			ui.setProgress(progress)
			ui.setStatus(`Searching, ${stringifyCount(foundCount, kind)} so far, ${auto.stringifyTime(performance.now() - startTime)}`)
		}

		function finish (getText, isError) {
			clearInterval(current.timer)
			current.search.stop()
			update()
			current = null
			ui.setRunning(false)
			ui.setStatus(getText(stringifyCount(foundCount, kind), auto.stringifyTime(performance.now() - startTime)), isError)
		}

		current = {
			search: auto.startSearch(parameters, ui.getThreadCount(), {
				onSolution (solution) {
					foundCount++
					waiting.push(solution)
				},
				onProgress (value) { progress = value },
				onEnd () {
					finish((found, time) => {
						const all = foundCount === 0 ? `There is no ${kind}`
							: foundCount === 1 ? `Found the only ${kind}`
							: `Found all ${found}`
						return `${all} with counts up to ${search.numeralMax}, searched everything in ${time}`
					})
				},
				onError (message) { finish(() => message, true) },
			}),
			timer: setInterval(update, updateInterval),
			stop () { finish((found, time) => `Stopped after ${time}, ${found} found`) },
		}

		update()
	}

	function handleStop () {
		if (current != null) { current.stop() }
	}
})()
