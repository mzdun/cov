(() => {
	function sleep(ms) {
		return new Promise((resolve) => { setTimeout(resolve, ms); });
	}

	/**
	 * Shows the outcome next to the button (see .copy::after) and tells
	 * assistive technologies about it.
	 *
	 * @param {HTMLElement} link
	 * @param {string|null} message
	 */
	function feedback(link, message) {
		if (message === null) {
			link.removeAttribute('data-feedback');
			link.setAttribute('aria-label', link.getAttribute('title') ?? '');
			return;
		}
		link.setAttribute('data-feedback', message);
		link.setAttribute('aria-label', message);
	}

	/**
	 *
	 * @param {HTMLElement} link
	 */
	async function copyPath(link) {
		if (link.getAttribute('data-copy') !== null) {
			return;
		}
		link.setAttribute('data-copy', '1');
		const path = link.getAttribute('data-path');

		try {
			await navigator.clipboard.writeText(path);
			link.classList.remove('ready');
			link.classList.add('ok');
			feedback(link, link.getAttribute('data-copied') ?? 'Copied');
		} catch (cause) {
			console.error(cause);
			link.classList.remove('ready');
			link.classList.add('failed');
			feedback(link, link.getAttribute('data-copy-failed') ?? 'Copy failed');
		}

		await sleep(1200);
		link.classList.remove('ok');
		link.classList.remove('failed');
		link.classList.add('ready');
		feedback(link, null);
		link.removeAttribute('data-copy');
	}

	window.onload = () => {
		for (const link of Array.from(
		         document.querySelectorAll('[data-path]'))) {
			link.onclick = () => copyPath(link);
			link.classList.remove('ok');
			link.classList.remove('failed');
			link.classList.add('ready');
		}
	};
})()
