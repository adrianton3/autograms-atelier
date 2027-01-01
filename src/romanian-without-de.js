(() => {
	'use strict'

	// Only for the benchmarks. Romanian needs 'de' between a number from 20 on and a noun, 'douăzeci și trei de r-uri'.
	// These are the numerals from before that was added here. Keeping them makes new times comparable with older ones, and
	// the only reflexicon with 'de' is a lot harder to find for the searches that are measured.
	const isNode = typeof window === 'undefined' && typeof WorkerGlobalScope === 'undefined'
	const { numerals, ...rest } = isNode ? require('../languages/romanian') : auto.languages.romanian

	const withoutDe = {
		...rest,
		numerals: numerals.map((numeral) => numeral.replace(' de @', ' @')),
	}

	if (isNode) {
		Object.assign(module.exports, withoutDe)
	} else {
		Object.assign(auto.languages, {
			'romanian-without-de': withoutDe,
		})
	}
})()
