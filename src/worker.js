(() => {
	'use strict'

	self.auto = {}

	importScripts('runner/common.js')
	importScripts('runner/brute.js')

	;[
		'italian',
		'romanian',
		'latin',
        'english',
        'french',
        'german',
        'spanish',
        'turkish',
        'esperanto',
        'russian',
        'danish',
	].forEach((language) => {
		importScripts(`../languages/${language}.js`)
	})

	importScripts('romanian-without-de.js')

	self.addEventListener('message', ({ data }) => {
		if (data.type === 'solve') {
			const { parameters } = data

			const startTime = performance.now()

			auto.runner.runBrute(
				auto.languages[parameters.language].alphabet,
				auto.languages[parameters.language].numerals,
				parameters.startStrings,
				parameters.fudge,
				parameters.prefix,
				(data) => { postMessage({ type: 'solution', data }) },
			)

			const endTime = performance.now()

			postMessage({
				type: 'end',
				fudge: parameters.fudge,
				prefix: parameters.prefix,
				time: endTime - startTime,
			})
		}
	})
})()
