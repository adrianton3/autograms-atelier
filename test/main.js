(() => {
	'use strict'

	function run (parameters) {
		const messages = []

		auto.runner.runBrute(
			auto.languages[parameters.language].alphabet,
			auto.languages[parameters.language].numerals,
			parameters.startStrings,
			parameters.fudge,
			parameters.prefix,
			(data) => { messages.push(data.count) },
		)

		return messages
	}

	function reflexicon (language, prefix, fudge, expected) {
		return {
			input: {
				language,
				startStrings: [],
				fudge,
				prefix,
			},
			expected: [expected],
		}
	}

	let allTestsArePassing = true

	;[
		reflexicon('italian', [0, 0, 0], 6, '  0   0   0   3   0   0   0   3   0   0   0   7   7'),
		reflexicon('italian', [4, 3, 5], 6, '  4   3   5   3   4   0   8   6   3   2   6   8  12'),
		reflexicon('italian', [5, 7, 6], 6, '  5   7   6   3   5   0   2   3   0   5  10  12   5'),
	].forEach(({ input, expected }) => {
		const actual = run(input)

		const actualStr = JSON.stringify(actual)
		const expectedStr = JSON.stringify(expected)

		if (actualStr !== expectedStr) {
			allTestsArePassing = false

			console.error({
				message: 'Test failed',
				input,
				actual,
				expected,
			})
		}
	})

	function findByNumeral (language, parameters) {
		const { stringifyNumerals, makeSearch } = auto.runner.byNumeral
		const { alphabet } = auto.languages[language]
		const search = makeSearch({ numeralsText: stringifyNumerals(auto.languages[language]), alphabet, ...parameters })

		const solutions = []
		const onSolution = (solution) => { solutions.push(search.describe(solution)) }
		search.getTasks(onSolution).forEach((task) => { search.runTask(task, onSolution) })

		return solutions.map(({ text }) => text).sort()
	}

	;[
		{
			input: ['italian', {}],
			expected: [
				'sette c, cinque d, dodici e, dieci i, cinque n, due o, cinque q, tre r, tre s, cinque t, sei u',
				'sette e, tre r, tre s, sette t',
				'tre a, tre c, quattro d, otto e, sei i, due n, otto o, quattro q, sei r, tre s, dodici t, cinque u',
			],
		},
		{
			// letters with different endings, and text after the last letter
			input: ['swedish', { intro: 'Denna mening innehåller', lastSeparator: 'och', outro: ', och inget annat' }],
			expected: [
				'Denna mening innehåller elva a:n, tre c:n, två d:n, fjorton e:n, åtta f, fyra g:n, fyra h:n, sju i:n, fyra j:n, fyra l, tre m, tjugonio n, tio o:n, tretton r, tre s, nitton t:n, tre u:n, fyra v:n, två x, sex y:n och fem å:n, och inget annat.',
				'Denna mening innehåller tolv a:n, tre c:n, två d:n, tio e:n, sex f, fyra g:n, fyra h:n, åtta i:n, två j:n, fyra l, två m, tjugoåtta n, nio o:n, åtta r, fyra s, nitton t:n, två u:n, sex v:n, fyra x, sex y:n och nio å:n, och inget annat.',
			],
		},
	].forEach(({ input, expected }) => {
		const actual = findByNumeral(...input)

		if (JSON.stringify(actual) !== JSON.stringify(expected)) {
			allTestsArePassing = false

			console.error({
				message: 'Test failed',
				input,
				actual,
				expected,
			})
		}
	})

	if (allTestsArePassing) {
		console.log('All tests are succesful')
	}
})()
