(() => {
	'use strict'

	// Words stay in the singular after a number, so letters do not get any ending: 'iki a'
	const turkish = {
		alphabet: 'abcçdefgğhıijklmnoöprsştuüvyz',
		intros: [
			// 'the letters in this sentence:'
			'Bu cümledeki harfler:',
			// 'in this sentence there are …'
			'Bu cümlede … var',
		],
		lastSeparators: [
			've',
		],
		outros: [
			// 'there are'; only goes with 'Bu cümlede'
			'var',
		],
		numerals: [
			'',
			'bir @',
			'iki @',
			'üç @',
			'dört @',
			'beş @',
			'altı @',
			'yedi @',
			'sekiz @',
			'dokuz @',
			'on @',
			'on bir @',
			'on iki @',
			'on üç @',
			'on dört @',
			'on beş @',
			'on altı @',
			'on yedi @',
			'on sekiz @',
			'on dokuz @',
			'yirmi @',
			'yirmi bir @',
			'yirmi iki @',
			'yirmi üç @',
			'yirmi dört @',
			'yirmi beş @',
			'yirmi altı @',
			'yirmi yedi @',
			'yirmi sekiz @',
			'yirmi dokuz @',
			'otuz @',
			'otuz bir @',
			'otuz iki @',
			'otuz üç @',
			'otuz dört @',
			'otuz beş @',
			'otuz altı @',
			'otuz yedi @',
			'otuz sekiz @',
			'otuz dokuz @',
			'kırk @',
			'kırk bir @',
			'kırk iki @',
			'kırk üç @',
			'kırk dört @',
			'kırk beş @',
			'kırk altı @',
			'kırk yedi @',
			'kırk sekiz @',
			'kırk dokuz @',
			'elli @',
			'elli bir @',
			'elli iki @',
			'elli üç @',
			'elli dört @',
			'elli beş @',
			'elli altı @',
			'elli yedi @',
			'elli sekiz @',
			'elli dokuz @',
			'altmış @',
			'altmış bir @',
			'altmış iki @',
			'altmış üç @',
			'altmış dört @',
			'altmış beş @',
			'altmış altı @',
			'altmış yedi @',
			'altmış sekiz @',
			'altmış dokuz @',
			'yetmiş @',
		],
	}

	if (typeof window === 'undefined' && typeof WorkerGlobalScope === 'undefined') {
		Object.assign(module.exports, turkish)
	} else {
		auto.languages = auto.languages || {}
		Object.assign(auto.languages, {
			turkish,
		})
	}
})()
