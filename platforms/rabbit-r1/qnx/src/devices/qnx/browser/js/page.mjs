// This module lives only in the disposable worker. No native functions are
// exposed to the page. Fetch decisions and navigation stay in the Qt process.
globalThis.__marathonPage = (() => {
    const encode = JSON.stringify.bind(JSON)
    const evaluate = globalThis.eval
    let doc, scripts, buttons, current, partial = false
    // Classic scripts may insert markup at the parser's current position.
    // Buffer one script's writes so split tags and text keep their ordering.
    let written = ''
    function write(...parts) {
        if (!current) { partial = true; return }
        const text = parts.join('')
        if (written.length + text.length > 512 * 1024) throw new RangeError('Page output limit')
        written += text
    }
    function flush() {
        if (!written) return
        const markup = written
        written = ''
        if (!current.parentNode) { partial = true; return }
        const tpl = doc.createElement('template')
        tpl.innerHTML = markup
        const fragment = tpl.content
        // Never let a write trigger another round of fetches or evaluation.
        if (fragment.querySelector('script')) partial = true
        current.parentNode.insertBefore(fragment, current)
    }
    function snapshot() {
        const clone = doc.documentElement.cloneNode(true)
        for (const el of clone.querySelectorAll('script,style,noscript,template,iframe,object,embed,[hidden]')) el.remove()
        buttons = Array.from(doc.querySelectorAll('button:not([disabled]),input[type=button]:not([disabled])'))
            .filter(el => !el.closest('[hidden]')).slice(0, 24)
        // The native controls below the article already show these captions.
        const controls = clone.querySelectorAll('button:not([disabled]),input[type=button]:not([disabled])')
        for (const el of Array.from(controls).slice(0,buttons.length)) el.remove()
        return encode({
            title: String(doc.title || '').slice(0,96),
            markup: clone.outerHTML,
            buttons: buttons.map(el => (el.textContent || el.value || 'Button').trim().slice(0,80)),
            partial
        })
    }
    return async message => {
        if (!doc) {
            doc = parseHTML(message.html).document
            doc.write = write
            doc.writeln = (...parts) => write(...parts, '\n')
            Object.defineProperty(doc, 'currentScript', {get: () => current || null})
            const events = new DOMEventTarget()
            Object.assign(globalThis, {
                document: doc, window: globalThis, self: globalThis, Event: GlobalEvent,
                HTMLElement, Element, Node, CustomEvent, DOMParser,
                location: Object.freeze({href:message.url, ...message.location, toString(){ return this.href }}),
                navigator: Object.freeze({userAgent:'Marathon/1.0'}),
                addEventListener: events.addEventListener.bind(events),
                removeEventListener: events.removeEventListener.bind(events),
                dispatchEvent: events.dispatchEvent.bind(events),
                queueMicrotask: fn => Promise.resolve().then(fn),
                console: {log(){},info(){},warn(){},error(){},debug(){}}
            })
            // Do not execute code when the document sets a policy we cannot enforce.
            const policy = Array.from(doc.querySelectorAll('meta[http-equiv]')).some(el =>
                el.getAttribute('http-equiv').toLowerCase() === 'content-security-policy')
            if (policy) partial = true
            scripts = policy ? [] : Array.from(doc.querySelectorAll('script')).filter(el => {
                if (el.hasAttribute('integrity')) { partial = true; return false }
                const type = (el.getAttribute('type')||'').trim().toLowerCase()
                if (type === 'module') partial = true
                return !type || /^(text|application)\/(java|ecma)script$/.test(type)
            })
            if (scripts.length > 64) { partial = true; scripts.length = 64 }
            return encode({scripts:scripts.map(el => el.getAttribute('src') || '')})
        }
        try {
            if (scripts) {
                for (let i=0;i<scripts.length;i++) {
                    const el = scripts[i]
                    const code = el.hasAttribute('src') ? message.sources[i] : el.textContent
                    if (typeof code !== 'string') { partial = true; continue }
                    current = el
                    try { evaluate(code) } catch { partial = true }
                    try { flush() } catch { partial = true }
                    current = null
                    await Promise.resolve()
                }
                scripts = null
                doc.dispatchEvent(new GlobalEvent('DOMContentLoaded'))
                globalThis.dispatchEvent(new GlobalEvent('load'))
            } else if (Number.isInteger(message.click) && buttons[message.click]) {
                buttons[message.click].click()
            } else throw Error('bad command')
        } catch { partial = true }
        await Promise.resolve()
        await Promise.resolve()
        return snapshot()
    }
})()
