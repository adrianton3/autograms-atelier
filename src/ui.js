(() => {
	'use strict'

	const own = '' // the value of the option for something that isn't one of the suggestions
	const shownMax = 200

	// toki-pona -> Toki Pona
	const toTitle = (name) => name.split('-').map((word) => `${word[0].toUpperCase()}${word.slice(1)}`).join(' ')

	function setOptions (select, options, ownLabel) {
		select.replaceChildren(
			...options.map(({ value, label }) => new Option(label, value)),
			new Option(ownLabel, own),
		)
	}

	function getElements () {
		const elements = {}
		document.querySelectorAll('[id]').forEach((element) => {
			elements[element.id.replace(/-(.)/g, (_match, char) => char.toUpperCase())] = element
		})
		return elements
	}

	// Everything can be picked from a list or be typed in. What counts is always the text, the lists only fill it in
	function Ui ({ languages, threadCountMax, handleRun, handleStop, handleChange }) {
		this.languages = languages
		this.elements = getElements()
		this.solutions = []
		this.isEverythingShown = false

		const { elements } = this

		setOptions(
			elements.language,
			Object.keys(languages).sort().map((name) => ({ value: name, label: toTitle(name) })),
			'My own numerals',
		)

		elements.threadCount.max = threadCountMax
		elements.threadCount.value = threadCountMax

		elements.language.addEventListener('input', () => {
			if (elements.language.value === own) {
				elements.numeralsDetails.open = true
				elements.numerals.select()
			} else {
				this.setLanguage(elements.language.value)
			}
		})

		const suggestions = [
			[elements.introSuggestions, () => this.setIntro(elements.introSuggestions.value), elements.intro],
			[elements.separatorSuggestions, () => { elements.separator.value = elements.separatorSuggestions.value }, elements.separator],
			[elements.outroSuggestions, () => { elements.outro.value = elements.outroSuggestions.value }, elements.outro],
		]
		suggestions.forEach(([select, fillIn, input]) => {
			select.addEventListener('input', () => {
				if (select.selectedOptions[0].dataset.own != null) { return input.select() }
				fillIn()
				this.updateSuggestions()
			})
		})

		elements.showAll.addEventListener('click', () => {
			this.isEverythingShown = true
			this.showSolutions()
		})

		elements.form.addEventListener('input', ({ target }) => {
			if (target.tagName !== 'SELECT') { this.updateSuggestions() }
			handleChange()
		})

		elements.form.addEventListener('submit', (event) => {
			event.preventDefault()
			handleRun()
		})
		elements.stop.addEventListener('click', handleStop)
	}

	Ui.prototype.setLanguage = function (name) {
		const { elements } = this
		const { alphabet, intros, lastSeparators } = this.languages[name]

		elements.language.value = name
		elements.numerals.value = auto.runner.byNumeral.stringifyNumerals(this.languages[name])
		elements.alphabet.value = alphabet
		this.setSuggestions(name)

		this.setIntro(intros[0])
		elements.separator.value = lastSeparators[0]
		this.updateSuggestions()
	}

	// The suggestions stay those of the last language that was picked, also for numerals that are changed after that
	Ui.prototype.setSuggestions = function (name) {
		const { elements } = this
		const { intros, lastSeparators, outros } = this.languages[name]
		const toOptions = (texts) => texts.map((text) => ({ value: text, label: text }))

		this.suggestedBy = name
		setOptions(elements.introSuggestions, toOptions(intros), 'my own')
		setOptions(elements.separatorSuggestions, [...toOptions(lastSeparators), { value: '', label: 'nothing' }], 'my own')
		setOptions(elements.outroSuggestions, [{ value: '', label: 'nothing' }, ...toOptions(outros)], 'my own')
		;[elements.introSuggestions, elements.separatorSuggestions, elements.outroSuggestions].forEach((select) => {
			select.options[select.options.length - 1].dataset.own = ''
		})
	}

	// "In this sentence … can be found": what comes after the dots goes after the last letter
	Ui.prototype.setIntro = function (suggestion) {
		const [intro, outro = ''] = suggestion.split('…').map((part) => part.trim())
		this.elements.intro.value = intro
		this.elements.outro.value = outro
	}

	// Shows what the texts are: one of the suggestions or something else
	Ui.prototype.updateSuggestions = function () {
		const { elements } = this

		const select = (element, isSelected) => {
			const options = [...element.options]
			const index = options.findIndex((option) => option.dataset.own == null && isSelected(option.value))
			element.selectedIndex = index !== -1 ? index : options.length - 1
		}

		const intro = elements.intro.value.trim()
		const outro = elements.outro.value.trim()
		select(elements.introSuggestions, (value) => value === intro || value === `${intro} … ${outro}`)
		select(elements.separatorSuggestions, (value) => value === elements.separator.value.trim())
		select(elements.outroSuggestions, (value) => value === outro)

		const language = this.languages[this.suggestedBy]
		const isUnchanged = elements.numerals.value.trim() === auto.runner.byNumeral.stringifyNumerals(language)
		elements.language.value = isUnchanged ? this.suggestedBy : own

		elements.sentence.hidden = elements.isReflexicon.checked
	}

	Ui.prototype.getParameters = function () {
		const { elements } = this
		const texts = elements.isReflexicon.checked ? {} : {
			intro: elements.intro.value.trim(),
			lastSeparator: elements.separator.value.trim(),
			outro: elements.outro.value.trim(),
		}

		return {
			numeralsText: elements.numerals.value,
			alphabet: elements.alphabet.value,
			isWholeAlphabet: elements.isWholeAlphabet.checked,
			...texts,
		}
	}

	Ui.prototype.getThreadCount = function () {
		const { value, max } = this.elements.threadCount
		return Math.min(Number(max), Math.max(1, Math.floor(Number(value)) || 1))
	}

	{
		const texts = ['numerals', 'alphabet', 'intro', 'separator', 'outro', 'threadCount']
		const checks = ['isAutogram', 'isReflexicon', 'isWholeAlphabet']

		Ui.prototype.getState = function () {
			return {
				suggestedBy: this.suggestedBy,
				...Object.fromEntries(texts.map((key) => [key, this.elements[key].value])),
				...Object.fromEntries(checks.map((key) => [key, this.elements[key].checked])),
			}
		}

		Ui.prototype.setState = function (state) {
			if (this.languages[state.suggestedBy] == null) { return }

			this.setLanguage(state.suggestedBy)
			texts.forEach((key) => { this.elements[key].value = state[key] ?? this.elements[key].value })
			checks.forEach((key) => { this.elements[key].checked = state[key] ?? this.elements[key].checked })
			this.updateSuggestions()
			this.elements.numeralsDetails.open = this.elements.language.value === own
		}
	}

	Ui.prototype.setPreview = function (text) { this.elements.preview.textContent = text }

	Ui.prototype.setRunning = function (isRunning) {
		this.elements.settings.disabled = isRunning
		this.elements.run.disabled = isRunning
		this.elements.stop.disabled = !isRunning
		this.elements.progress.hidden = !isRunning
	}

	Ui.prototype.setProgress = function (progress) { this.elements.progress.value = progress }

	Ui.prototype.setStatus = function (text, isError = false) {
		this.elements.status.textContent = text
		this.elements.status.classList.toggle('error', isError)
	}

	Ui.prototype.clearError = function () {
		if (this.elements.status.classList.contains('error')) { this.setStatus('') }
	}

	Ui.prototype.clear = function () {
		this.solutions = []
		this.isEverythingShown = false
		this.setProgress(0)
		this.showSolutions()
	}

	// Those with few letters that only appear once are the most interesting ones. With the whole alphabet it is the other
	// way around: the pangrams are
	Ui.prototype.addSolutions = function (solutions, isWholeAlphabet) {
		this.solutions.push(...solutions)
		this.solutions.sort((a, b) =>
			(isWholeAlphabet ? b.isPangram - a.isPangram : 0) || a.fillerCount - b.fillerCount || (a.text < b.text ? -1 : 1)
		)
		this.showSolutions()
	}

	function describeSolution ({ fillerCount, ways, isPangram }) {
		const notes = []
		if (isPangram) { notes.push('pangram') }
		if (fillerCount === 0) { notes.push('no letter appears only once') }
		if (ways > 1) {
			notes.push(`${ways.toLocaleString('en')} ways to choose the ${fillerCount === 1 ? 'letter that appears' : `${fillerCount} letters that appear`} only once`)
		}
		return notes.join(', ')
	}

	Ui.prototype.showSolutions = function () {
		const { elements, solutions } = this
		const shown = this.isEverythingShown ? solutions : solutions.slice(0, shownMax)

		elements.solutions.replaceChildren(...shown.map((solution) => {
			const item = document.createElement('li')
			item.append(solution.text)

			const description = describeSolution(solution)
			if (description !== '') {
				const note = document.createElement('small')
				note.textContent = description
				item.append(note)
			}
			return item
		}))

		elements.showAll.hidden = shown.length === solutions.length
		elements.showAll.textContent = `Show all ${solutions.length.toLocaleString('en')}`
	}

	function stringifyTime (ms) {
		return ms >= 1000 * 60 * 60 ? `${(ms / (1000 * 60 * 60)).toFixed(1)} h`
			: ms >= 1000 * 60 ? `${(ms / (1000 * 60)).toFixed(1)} m`
			: ms >= 1000 ? `${(ms / 1000).toFixed(1)} s`
			: `${ms.toFixed(1)} ms`
	}

	Object.assign(window.auto, {
		Ui,
		stringifyTime,
	})
})()
