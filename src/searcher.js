(() => {
	'use strict'

	// Runs a search in several workers. The first one splits it into tasks, then every worker gets a few of them at a time
	// until there are none left. `parameters` are those of makeSearch in runner/by-numeral.js
	function startSearch (parameters, threadCount, { onSolution, onProgress, onEnd, onError }) {
		let tasks = []
		let taskIndex = 0
		let doneCount = 0

		const workers = new Array(threadCount).fill(null).map(() => new Worker('src/by-numeral-worker.js'))

		function stop () { workers.forEach((worker) => { worker.terminate() }) }

		// Some tasks take a lot longer than others, so the last ones are handed out one by one
		function postTasks (worker) {
			if (taskIndex >= tasks.length) { return }

			const count = Math.max(1, Math.floor((tasks.length - taskIndex) / (threadCount * 16)))
			worker.postMessage({ type: 'search', tasks: tasks.slice(taskIndex, taskIndex + count) })
			taskIndex += count
		}

		function reportProgress () {
			onProgress(tasks.length > 0 ? doneCount / tasks.length : 1)

			if (doneCount === tasks.length) {
				stop()
				onEnd()
			}
		}

		workers.forEach((worker) => {
			worker.addEventListener('message', ({ data }) => {
				if (data.type === 'solution') {
					onSolution(data.solution)
				} else if (data.type === 'tasks') {
					tasks = data.tasks
					workers.forEach(postTasks)
					reportProgress()
				} else if (data.type === 'done') {
					doneCount += data.count
					postTasks(worker)
					reportProgress()
				}
			})

			worker.addEventListener('error', (event) => {
				stop()
				onError(event.message || 'The search could not be started')
			})

			worker.postMessage({ type: 'prepare', parameters })
		})

		workers[0].postMessage({ type: 'split' })

		return { stop }
	}

	Object.assign(auto, { startSearch })
})()
