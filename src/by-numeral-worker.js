(() => {
	'use strict'

	self.auto = {}

	importScripts('runner/by-numeral.js')

	let search = null

	const onSolution = (solution) => { postMessage({ type: 'solution', solution }) }

	self.addEventListener('message', ({ data }) => {
		if (data.type === 'prepare') {
			search = auto.runner.byNumeral.makeSearch(data.parameters)
		} else if (data.type === 'split') {
			postMessage({ type: 'tasks', tasks: search.getTasks(onSolution) })
		} else if (data.type === 'search') {
			data.tasks.forEach((task) => { search.runTask(task, onSolution) })
			postMessage({ type: 'done', count: data.tasks.length })
		}
	})
})()
