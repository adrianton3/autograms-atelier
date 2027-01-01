(() => {
	'use strict'

	// 'é' counts as 'e'. This is why the accent is written separately, as \u0301: it shows up on the vowel before it but it
	// is not counted.
	const italian = {
		alphabet: 'abcdefghilmnopqrstuvz',
		intros: [
			'Questa frase contiene',
			'Questo pangramma contiene',
			'In questa frase ci sono',
		],
		lastSeparators: [
			'e',
		],
		outros: [
			', e nient\'altro',
			'in totale',
		],
		numerals: [
			'',
			'una @',
			'due @',
			'tre @',
			'quattro @',
			'cinque @',
			'sei @',
			'sette @',
			'otto @',
			'nove @',
			'dieci @',
			'undici @',
			'dodici @',
			'tredici @',
			'quattordici @',
			'quindici @',
			'sedici @',
			'diciassette @',
			'diciotto @',
			'diciannove @',
			'venti @',
			'ventuno @',
			'ventidue @',
			'ventitre\u0301 @',
			'ventiquattro @',
			'venticinque @',
			'ventisei @',
			'ventisette @',
			'ventotto @',
			'ventinove @',
			'trenta @',
			'trentuno @',
			'trentadue @',
			'trentatre\u0301 @',
			'trentaquattro @',
			'trentacinque @',
			'trentasei @',
			'trentasette @',
			'trentotto @',
			'trentanove @',
			'quaranta @',
		],
	}

	if (typeof window === 'undefined' && typeof WorkerGlobalScope === 'undefined') {
		Object.assign(module.exports, italian)
	} else {
		auto.languages = auto.languages || {}
		Object.assign(auto.languages, {
			italian,
		})
	}
})()
