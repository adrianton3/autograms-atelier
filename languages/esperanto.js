(() => {
	'use strict'

	const esperanto = {
		alphabet: 'abcĉdefgĝhĥijĵklmnoprsŝtuŭvz',
		intros: [
			// not 'enhavas' (contains): the letters would have to be in the accusative, 'du a-ojn'
			'En ĉi tiu frazo estas',
		],
		lastSeparators: [
			'kaj',
		],
		outros: [
			', kaj nenio alia',
		],
		numerals: [
			'',
			'unu @',
			'du @-oj',
			'tri @-oj',
			'kvar @-oj',
			'kvin @-oj',
			'ses @-oj',
			'sep @-oj',
			'ok @-oj',
			'naŭ @-oj',
			'dek @-oj',
			'dek unu @-oj',
			'dek du @-oj',
			'dek tri @-oj',
			'dek kvar @-oj',
			'dek kvin @-oj',
			'dek ses @-oj',
			'dek sep @-oj',
			'dek ok @-oj',
			'dek naŭ @-oj',
			'dudek @-oj',
			'dudek unu @-oj',
			'dudek du @-oj',
			'dudek tri @-oj',
			'dudek kvar @-oj',
			'dudek kvin @-oj',
			'dudek ses @-oj',
			'dudek sep @-oj',
			'dudek ok @-oj',
			'dudek naŭ @-oj',
			'tridek @-oj',
			'tridek unu @-oj',
			'tridek du @-oj',
			'tridek tri @-oj',
			'tridek kvar @-oj',
			'tridek kvin @-oj',
			'tridek ses @-oj',
			'tridek sep @-oj',
			'tridek ok @-oj',
			'tridek naŭ @-oj',
			'kvardek @-oj',
			'kvardek unu @-oj',
			'kvardek du @-oj',
			'kvardek tri @-oj',
			'kvardek kvar @-oj',
			'kvardek kvin @-oj',
			'kvardek ses @-oj',
			'kvardek sep @-oj',
			'kvardek ok @-oj',
			'kvardek naŭ @-oj',
			'kvindek @-oj',
			'kvindek unu @-oj',
			'kvindek du @-oj',
			'kvindek tri @-oj',
			'kvindek kvar @-oj',
			'kvindek kvin @-oj',
			'kvindek ses @-oj',
			'kvindek sep @-oj',
			'kvindek ok @-oj',
			'kvindek naŭ @-oj',
			'sesdek @-oj',
			'sesdek unu @-oj',
			'sesdek du @-oj',
			'sesdek tri @-oj',
			'sesdek kvar @-oj',
			'sesdek kvin @-oj',
			'sesdek ses @-oj',
			'sesdek sep @-oj',
			'sesdek ok @-oj',
			'sesdek naŭ @-oj',
			'sepdek @-oj',
		],
	}

	if (typeof window === 'undefined' && typeof WorkerGlobalScope === 'undefined') {
		Object.assign(module.exports, esperanto)
	} else {
		auto.languages = auto.languages || {}
		Object.assign(auto.languages, {
			esperanto,
		})
	}
})()
