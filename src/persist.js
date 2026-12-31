(() => {
    'use strict'

    const key = 'autograms-search'

    function save (data) {
        try {
            localStorage.setItem(key, JSON.stringify(data))
        } catch {
            console.warn('could not save state to local storage')
        }
    }

    function load () {
        try {
            return JSON.parse(localStorage.getItem(key))
        } catch {
            console.warn('could not load state from local storage')
        }
    }

    Object.assign(window.auto, {
        persist: {
            save,
            load,
        },
	})
})()