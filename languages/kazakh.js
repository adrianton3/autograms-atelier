(() => {
	'use strict'

	// Words stay in the singular after a number, so letters do not get any ending: 'екі а'.
	// The list stops at 49, which is enough to miss nothing. Larger numerals would only bring in the letters 'у' and 'п', which could
	// never be more than fillers, and make the searches a lot slower.
	const kazakh = {
		alphabet: 'аәбвгғдеёжзийкқлмнңоөпрстуұүфхһцчшщъыіьэюя',
		intros: [
			// 'in this sentence there are …'
			'Бұл сөйлемде … бар',
		],
		lastSeparators: [
			'және',
		],
		outros: [
			// 'there are'; only goes with 'Бұл сөйлемде'
			'бар',
		],
		numerals: [
			'',
			'бір @',
			'екі @',
			'үш @',
			'төрт @',
			'бес @',
			'алты @',
			'жеті @',
			'сегіз @',
			'тоғыз @',
			'он @',
			'он бір @',
			'он екі @',
			'он үш @',
			'он төрт @',
			'он бес @',
			'он алты @',
			'он жеті @',
			'он сегіз @',
			'он тоғыз @',
			'жиырма @',
			'жиырма бір @',
			'жиырма екі @',
			'жиырма үш @',
			'жиырма төрт @',
			'жиырма бес @',
			'жиырма алты @',
			'жиырма жеті @',
			'жиырма сегіз @',
			'жиырма тоғыз @',
			'отыз @',
			'отыз бір @',
			'отыз екі @',
			'отыз үш @',
			'отыз төрт @',
			'отыз бес @',
			'отыз алты @',
			'отыз жеті @',
			'отыз сегіз @',
			'отыз тоғыз @',
			'қырық @',
			'қырық бір @',
			'қырық екі @',
			'қырық үш @',
			'қырық төрт @',
			'қырық бес @',
			'қырық алты @',
			'қырық жеті @',
			'қырық сегіз @',
			'қырық тоғыз @',
		],
	}

	if (typeof window === 'undefined' && typeof WorkerGlobalScope === 'undefined') {
		Object.assign(module.exports, kazakh)
	} else {
		auto.languages = auto.languages || {}
		Object.assign(auto.languages, {
			kazakh,
		})
	}
})()
