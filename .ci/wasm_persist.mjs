/***************************************************************************
 *   Copyright (C) 2026 by Bruno Alexandre Rosa                            *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, see <https://www.gnu.org/licenses/>. *
 ***************************************************************************/

// usage: node --experimental-websocket wasm_persist.mjs <devtools port> <seconds>
// Runs against a page that has started; checks that its data root survives reloads.
const [, , port, seconds] = process.argv
const devtools = `http://127.0.0.1:${port}`
const database = '/cockatrice-data'
const root = `${database}/Cockatrice/Cockatrice/`
const started = 'ui.show() finished'
const refusal = 'already open in another tab'
const writeFailed = 'could not be stored'
const noStorage = 'does not let the page store data'
const loadFailed = 'could not be loaded'
const mayDelete = text => text.includes('may delete') && text.includes('Export to device in the Deck Storage tab')
const deck = 'decks/persist-smoke.cod'
const deckName = 'persist smoke'
const deckFile = '<?xml version="1.0" encoding="UTF-8"?>\n<cockatrice_deck version="1">\n' +
  `    <deckname>${deckName}</deckname>\n    <comments></comments>\n</cockatrice_deck>\n`
const servers = 'settings/servers.ini'
const intros = 'settings/featureIntros.ini'
const testSound = 'sounds/Default/player_join.wav'
const playerData = ['settings/', 'decks/', 'replays/', 'filters/', 'themes/', 'customsets/']
const notPlayerData = path =>
  ['settings/logs/', 'settings/sentry/'].some(dir => path.startsWith(dir)) ||
  /\.(png|jpe?g|gif|webp|bmp|svg|avif|tiff?)$/i.test(path) || /(^|\/)(cards|tokens|spoiler)\.xml$/i.test(path) ||
  /(^|\/)(pics|cache)\/|\.cache$/i.test(path)
const screen = "document.querySelector('#qt-shadow-container').shadowRoot"
const statusLine = "[...document.querySelectorAll('[role=status]')].map(e => e.textContent).join(' ')"

const everyLine = []

const sleep = ms => new Promise(resolve => setTimeout(resolve, ms))
const until = async (what, test, ms = seconds * 1000) => {
  for (const end = Date.now() + ms; Date.now() < end; await sleep(250)) {
    if (await test()) {
      return
    }
  }
  throw new Error(`${what} within ${ms / 1000} s`)
}

const attach = async target => {
  const socket = new WebSocket(target.webSocketDebuggerUrl)
  await new Promise((resolve, reject) => {
    socket.onopen = resolve
    socket.onerror = reject
  })
  const replies = new Map()
  const logged = []
  socket.onmessage = event => {
    const message = JSON.parse(event.data)
    if (message.id) {
      replies.get(message.id)?.(message)
      replies.delete(message.id)
    } else if (message.method === 'Runtime.consoleAPICalled') {
      logged.push(message.params.args.map(arg => String(arg.value)).join(' '))
      everyLine.push(logged.at(-1))
    }
  }
  socket.onclose = () => {
    for (const reply of replies.values()) {
      reply({ error: { message: `the tab ${target.id} closed` } })
    }
    replies.clear()
  }
  const count = text => logged.filter(line => line.includes(text)).length
  let lastId = 0
  const send = (method, params = {}) =>
    new Promise((resolve, reject) => {
      if (socket.readyState !== WebSocket.OPEN) {
        throw new Error(`the tab ${target.id} is closed`)
      }
      replies.set(++lastId, message => (message.error ? reject(new Error(message.error.message)) : resolve(message.result)))
      socket.send(JSON.stringify({ id: lastId, method, params }))
    })
  const evaluate = async expression => {
    const { result, exceptionDetails } = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true })
    if (exceptionDetails) {
      throw new Error(exceptionDetails.exception?.description?.split('\n')[0] ?? exceptionDetails.text)
    }
    return result.value
  }
  await send('Runtime.enable')
  return {
    target,
    send,
    evaluate,
    count,
    startups: () => count(started),
    // the old document keeps answering until the new one commits
    reload: async () => {
      const before = count(started)
      await evaluate('window.persistSmokeOldDocument = true')
      await send('Page.reload')
      await until('no new document', async () => !(await evaluate('window.persistSmokeOldDocument ?? false').catch(() => true)))
      return before
    },
    started: before => until('no start-up', () => count(started) > before),
  }
}

const pages = async () => (await (await fetch(`${devtools}/json`)).json()).filter(target => target.type === 'page')

const newTab = async (url, script) => {
  const tab = await attach(await (await fetch(`${devtools}/json/new?about:blank`, { method: 'PUT' })).json())
  if (script) {
    await tab.send('Page.enable')
    await tab.send('Page.addScriptToEvaluateOnNewDocument', { source: script })
  }
  await tab.send('Page.navigate', { url })
  return tab
}

const closeTab = async tab => {
  await fetch(`${devtools}/json/close/${tab.target.id}`)
  await until('a tab did not close', async () => !(await pages()).some(target => target.id === tab.target.id))
}

// IDBFS keeps one record per path: { timestamp, mode, contents }
const readStore = page =>
  page.evaluate(`new Promise((resolve, reject) => {
    const open = indexedDB.open(${JSON.stringify(database)})
    open.onerror = () => reject(open.error)
    open.onsuccess = () => {
      const db = open.result
      const store = db.transaction('FILE_DATA').objectStore('FILE_DATA')
      const keys = store.getAllKeys()
      const values = store.getAll()
      values.onsuccess = () => {
        db.close()
        const files = {}
        keys.result.forEach((key, i) => {
          const { timestamp, contents } = values.result[i]
          if (!contents || !key.startsWith(${JSON.stringify(root)}))
            return
          let text = null
          try {
            if (/\\.(ini|cod)$/.test(key))
              text = new TextDecoder('utf-8', { fatal: true }).decode(contents)
          } catch {}
          files[key.slice(${root.length})] = { time: new Date(timestamp).getTime(), size: contents.length, text }
        })
        resolve(files)
      }
      values.onerror = () => reject(values.error)
    }
  })`)

const clientId = async page => {
  const network = (await readStore(page))['settings/network.ini']
  const id = network?.text?.match(/^clientId=(.*)$/m)?.[1]
  if (!id || id === 'notset') {
    throw new Error(`no client id in the stored settings/network.ini: ${JSON.stringify(network?.text)}`)
  }
  return id
}

// without text, a folder
const plant = (page, path, text = null) =>
  page.evaluate(`new Promise((resolve, reject) => {
    const open = indexedDB.open(${JSON.stringify(database)})
    open.onsuccess = () => {
      const store = open.result.transaction('FILE_DATA', 'readwrite').objectStore('FILE_DATA')
      const text = ${JSON.stringify(text)}
      const entry = text === null ? { mode: 0o40755 } : { mode: 0o100644, contents: new TextEncoder().encode(text) }
      store.put({ timestamp: new Date(1000), ...entry }, ${JSON.stringify(root + path)})
      store.transaction.oncomplete = () => (open.result.close(), resolve())
      store.transaction.onerror = () => reject(store.transaction.error)
    }
    open.onerror = () => reject(open.error)
  })`)

const brokenIni = files =>
  Object.entries(files)
    .filter(([path]) => path.endsWith('.ini'))
    .filter(([, { text }]) => text === null || !text.endsWith('\n') ||
            !text.split('\n').slice(0, -1).every(line => /^(\[.*\]|[^=[;#][^=]*=.*|[;#].*|\s*)$/.test(line)))
    .map(([path]) => path)

const control = (role, name) =>
  `[...${screen}.querySelectorAll('.qt-window-a11y-container ${role}')].find(e => (e.getAttribute('aria-label') || e.textContent) === ${JSON.stringify(name)})`

const openDeck = async page => {
  // Qt mirrors its widgets into the page only once a screen reader is asked for
  await page.evaluate(`${screen}.querySelectorAll('button.hidden-visually-read-by-screen-reader').forEach(b => b.click())`)
  await until('no Deck Storage tab', () => page.evaluate(`!!${control('[role=tab]', 'Deck Storage')}`), 10000)
  await page.evaluate(`${control('[role=tab]', 'Deck Storage')}.click()`)
  const open = control('button', 'Open in deck editor')
  await until('no deck storage toolbar', () => page.evaluate(`${open}?.getBoundingClientRect().height > 0`), 10000)
  const bar = await page.evaluate(`(r => ({ x: r.x, y: r.y }))(${open}.getBoundingClientRect())`)
  // after a start the client loads every deck by itself, and until its list is filled a click selects no deck
  const opened = `[...${screen}.querySelectorAll('.qt-window-a11y-container input')]` +
    `.filter(e => e.value === ${JSON.stringify(deckName)}).length`
  const loads = await page.evaluate(opened)
  await until('the deck did not open', async () => {
    // the local deck list sits above its toolbar; its first row takes the Down key
    for (const type of ['mousePressed', 'mouseReleased']) {
      await page.send('Input.dispatchMouseEvent', { type, x: bar.x + 10, y: bar.y - 40, button: 'left', clickCount: 1 })
    }
    for (const type of ['rawKeyDown', 'keyUp']) {
      await page.send('Input.dispatchKeyEvent', { type, key: 'ArrowDown', code: 'ArrowDown', windowsVirtualKeyCode: 40 })
    }
    await page.evaluate(`${open}.click()`)
    await sleep(750)
    return (await page.evaluate(opened)) > loads
  }, 15000)
  await sleep(1000)
}

const saveDeck = async page => {
  const mac = await page.evaluate(`${screen}.querySelector('.qt-window-input-element').focus(), navigator.platform.startsWith('Mac')`)
  for (const type of ['rawKeyDown', 'keyUp']) {
    await page.send('Input.dispatchKeyEvent', { type, modifiers: mac ? 4 : 2, key: 's', code: 'KeyS', windowsVirtualKeyCode: 83 })
  }
}

const checks = {
  async a(state) {
    const files = await state.page.evaluate('cockatricePersist.files()')
    console.log(`files after start-up: ${files.join(' ')}`)
    if (!files.includes('settings/network.ini')) {
      throw new Error('settings/network.ini is not in the data root')
    }
  },

  async b(state) {
    await state.page.evaluate('cockatricePersist.flush()')
    const before = await clientId(state.page)
    await state.page.started(await state.page.reload())
    await state.page.evaluate('cockatricePersist.flush()')
    const after = await clientId(state.page)
    if (after !== before) {
      throw new Error(`the client id was ${before} before the reload and ${after} after it`)
    }
    console.log(`files after a second start: ${(await state.page.evaluate('cockatricePersist.files()')).join(' ')}`)
    console.log(`settings/paths.ini after a second start:\n${(await readStore(state.page))['settings/paths.ini']?.text}`)
    const text = (await readStore(state.page))[intros]?.text ?? ''
    const decisions = text.match(/\\decision=.*$/gm) ?? []
    if (!decisions.length || decisions.some(line => line.endsWith('=pending'))) {
      throw new Error(`a first visit must find every feature introduction answered: ${JSON.stringify(text)}`)
    }
  },

  async c(state) {
    const first = state.page
    const second = await newTab(state.url)
    await until(`the second tab did not say "${refusal}"`,
                () => second.evaluate(`!!document.body?.innerText.includes(${JSON.stringify(refusal)})`))
    const keptMessage = await second.evaluate(`document.querySelector('#message')?.textContent.includes(${JSON.stringify(refusal)}) === false`)
    await sleep(5000)
    if (second.startups()) {
      throw new Error('the second tab started')
    }
    await closeTab(first)
    state.page = second
    // nothing holds the data root now, so nothing writes over this deck
    await plant(second, deck, deckFile)
    await second.started(await second.reload())
    if (keptMessage) {
      throw new Error('the refused tab kept its loading message instead of the refusal')
    }
  },

  async '3a'(state) {
    const page = state.page
    await openDeck(page)
    const line = await page.evaluate(statusLine)
    if (line) {
      throw new Error(`a line shows before anything was saved: ${line}`)
    }
    const before = (await readStore(page))[deck]?.time
    await page.evaluate(`{
      const flushPlayerData = cockatricePersist.flushPlayerData
      cockatricePersist.flushPlayerData = () => (window.deckFlush = flushPlayerData())
    }`)
    await saveDeck(page)
    await until('saving the deck did not write to storage at once', () => page.evaluate('!!window.deckFlush'), 3000)
    await page.evaluate('window.deckFlush')
    // headless Chrome refuses persistent storage to a site nobody has used
    await until('no line says how to keep a deck', async () => mayDelete(await page.evaluate(statusLine)), 5000)
    const close = "document.querySelector('[role=status] + button:not([hidden])')"
    await until('no button closes the line', () => page.evaluate(`!!${close}`), 3000)
    const button = await page.evaluate(`(r => ({ x: r.x + r.width / 2, y: r.y + r.height / 2 }))(${close}.getBoundingClientRect())`)
    for (const type of ['mousePressed', 'mouseReleased']) {
      await page.send('Input.dispatchMouseEvent', { type, ...button, button: 'left', clickCount: 1 })
    }
    await until('the closed line still shows', async () => !(await page.evaluate(statusLine)), 3000)
    await page.evaluate('cockatricePersist.flush()')
    const back = await page.evaluate(statusLine)
    if (back) {
      throw new Error(`the closed line came back after a write: ${back}`)
    }
    const restart = await page.reload()
    const after = (await readStore(page))[deck]?.time
    if (!(after > before)) {
      throw new Error(`the stored deck is from ${before} before the save and ${after} after it`)
    }
    await page.started(restart)
  },

  async e(state) {
    const page = state.page
    await openDeck(page)
    const before = (await readStore(page))[deck].time
    // closes the client's connection, as a browser does when it drops a page's storage
    await page.evaluate(`{
      const flushPlayerData = cockatricePersist.flushPlayerData
      cockatricePersist.flushPlayerData = () => (window.deckFlush = flushPlayerData())
      window.transaction = IDBDatabase.prototype.transaction
      IDBDatabase.prototype.transaction = function () {
        this.close()
        throw new DOMException('closed by the check', 'InvalidStateError')
      }
    }`)
    await saveDeck(page)
    // the page's 5 s timer can fail first and show the line before the client has written the deck
    await until('saving the deck did not write to storage at once', () => page.evaluate('!!window.deckFlush'), 10000)
    if (await page.evaluate('window.deckFlush.then(() => true, () => false)')) {
      throw new Error('the deck was stored although writes fail')
    }
    await until('no line says the write failed', async () => (await page.evaluate(statusLine)).includes(writeFailed), 10000)
    await page.evaluate('IDBDatabase.prototype.transaction = window.transaction')
    await page.evaluate('cockatricePersist.flush()')
    const line = await page.evaluate(statusLine)
    if (line.includes(writeFailed)) {
      throw new Error(`a write succeeded and the line still says: ${line}`)
    }
    const restart = await page.reload()
    const after = (await readStore(page))[deck].time
    if (!(after > before)) {
      throw new Error(`the deck saved while writes failed is not in storage: ${before} before, ${after} after`)
    }
    await page.started(restart)
  },

  async f(state) {
    const noLocks = await newTab(state.url, "Object.defineProperty(Navigator.prototype, 'locks', { get: () => undefined })")
    await noLocks.started(0)
    const memoryLine = await noLocks.evaluate(statusLine)
    await closeTab(noLocks)
    if (!memoryLine.includes(noStorage)) {
      throw new Error(`without Web Locks the line says: ${memoryLine}`)
    }
    await closeTab(state.page)
    state.page = await newTab(state.url, "IDBFactory.prototype.open = () => { throw new DOMException('refused by the check', 'UnknownError') }")
    await state.page.started(0)
    const failedLine = await state.page.evaluate(statusLine)
    if (!failedLine.includes(loadFailed)) {
      throw new Error(`when the stored data cannot be loaded the line says: ${failedLine}`)
    }
  },

  // every page of the origin can read what the client stores
  async g(state) {
    await closeTab(state.page)
    state.page = await newTab(state.url)
    await state.page.started(0)
    await sleep(30000)
    await state.page.evaluate('cockatricePersist.flush()')
    const files = await state.page.evaluate('cockatricePersist.files()')
    const stored = await readStore(state.page)
    const size = Object.values(stored).reduce((sum, file) => sum + file.size, 0)
    console.log(`files after a session of 30 s: ${files.join(' ')} (${size} bytes)`)
    const kept = files.filter(path => !playerData.some(dir => path.startsWith(dir)) || notPlayerData(path))
    if (kept.length) {
      throw new Error(`stored beside the player's data: ${kept.join(' ')}`)
    }
    if (size >= 2 * 1024 * 1024) {
      throw new Error(`the stored files take ${size} bytes`)
    }
    const intoStorage = (stored['settings/paths.ini']?.text ?? '').split('\n')
      .filter(line => /^(pics|customPics|cardDatabase|tokenDatabase|spoilerDatabase)=/.test(line))
      .filter(line => line.includes(`=${database}/`))
    if (intoStorage.length) {
      throw new Error(`settings/paths.ini points into the stored data: ${intoStorage.join(' ')}`)
    }
  },

  async h(state) {
    const first = state.page
    const second = await newTab(state.url)
    await until(`the second tab did not say "${refusal}"`,
                () => second.evaluate(`!!document.body?.innerText.includes(${JSON.stringify(refusal)})`))
    await closeTab(first)
    state.page = second
    const login = ['password=secret', 'port=4748', 'saveName=persist smoke', 'savePassword=true',
                   'server=persist.example', 'site=', 'username=smoke']
    await plant(second, servers, ['[server]', 'previousHostName=persist smoke',
                                  ...login.map(line => `server_details\\servers\\1\\${line}`),
                                  'server_details\\servers\\size=1', ''].join('\n'))
    await second.started(await second.reload())
    await second.evaluate('cockatricePersist.flush()')
    const text = (await readStore(second))[servers]?.text ?? ''
    console.log(`${servers} after a start with a saved password:\n${text}`)
    if (!text.includes('persist.example')) {
      throw new Error(`the server saved with a password is gone from ${servers}`)
    }
    if (/\\(password=\S|savePassword=true)/.test(text)) {
      throw new Error(`${servers} still holds the saved password`)
    }
  },

  // an earlier build stored these in the data root
  async i(state) {
    const first = state.page
    const second = await newTab(state.url)
    await until(`the second tab did not say "${refusal}"`,
                () => second.evaluate(`!!document.body?.innerText.includes(${JSON.stringify(refusal)})`))
    await closeTab(first)
    state.page = second
    const left = ['settings/logs/cockatrice.log', 'settings/sentry/session-7', 'pics/downloadedPics/card.jpg',
                  'spoiler.xml', 'cards.xml', 'tokens.xml', 'cards.xml.cache']
    const kept = ['decks/kept.cod', 'settings/network.ini']
    for (const folder of ['settings/logs', 'settings/sentry', 'pics', 'pics/downloadedPics']) {
      await plant(second, folder)
    }
    for (const path of left) {
      await plant(second, path, 'planted by the check\n')
    }
    await plant(second, kept[0], deckFile)
    await second.started(await second.reload())
    await second.evaluate('cockatricePersist.flush()')
    const stored = await readStore(second)
    const still = left.filter(path => path in stored)
    if (still.length) {
      throw new Error(`still stored after a start: ${still.join(' ')}`)
    }
    const lost = kept.filter(path => !(path in stored))
    if (lost.length) {
      throw new Error(`lost at the start: ${lost.join(' ')}`)
    }
  },

  async j(state) {
    const first = state.page
    const second = await newTab(state.url)
    await until(`the second tab did not say "${refusal}"`,
                () => second.evaluate(`!!document.body?.innerText.includes(${JSON.stringify(refusal)})`))
    await closeTab(first)
    state.page = second
    await plant(second, intros, '[featureIntros]\nglobalEnabled=true\n')
    await second.started(await second.reload())
    await until('a visitor who used an earlier build is not told about a new feature', async () => {
      await second.evaluate('cockatricePersist.flush()')
      return /\\decision=pending$/m.test((await readStore(second))[intros]?.text ?? '')
    }, 10000)
  },

  async k(state) {
    const first = state.page
    const second = await newTab(state.url)
    await until(`the second tab did not say "${refusal}"`,
                () => second.evaluate(`!!document.body?.innerText.includes(${JSON.stringify(refusal)})`))
    await closeTab(first)
    state.page = second
    await plant(second, 'settings/sound.ini', '[sound]\nenabled=true\n')
    await second.started(await second.reload())
    await second.evaluate(`${screen}.querySelectorAll('button.hidden-visually-read-by-screen-reader').forEach(b => b.click())`)
    const home = control('[role=tab]', 'Home')
    await until('no Home tab', () => second.evaluate(`${home}?.getBoundingClientRect().height > 0`), 10000)
    const tab = await second.evaluate(`(r => ({ x: r.x + r.width / 2, y: r.y + r.height / 2 }))(${home}.getBoundingClientRect())`)
    // a browser plays no sound for a page that nobody has clicked
    for (const type of ['mousePressed', 'mouseReleased']) {
      await second.send('Input.dispatchMouseEvent', { type, ...tab, button: 'left', clickCount: 1 })
    }
    const settings = `${screen}.querySelector('.qt-window-a11y-container [role=menuitem][title="Settings..."]')`
    await until('no Settings menu entry', () => second.evaluate(`!!${settings}`), 10000)
    await second.evaluate(`${settings}.click()`)
    const test = control('button', 'Test system sound engine')
    await until('no button to test the sounds', () => second.evaluate(`!!${test}`), 10000)
    await second.evaluate(`${test}.click()`)
    await until(`the sound test did not load ${testSound} from the site`, () => second.evaluate(
      `globalThis.cockatriceSound?.readyState > 0 && new URL(cockatriceSound.src).pathname.endsWith(${JSON.stringify('/' + testSound)})`), 10000)
    await until('the sound test loaded its sound and did not play it', () => second.evaluate('cockatriceSound.currentTime > 0'), 10000)
  },

  async l(state) {
    // (k) leaves the Settings dialog open with the text cursor in its search field. The field has no
    // accessible name: it is the first text field of the mirror that has a size.
    const field = `[...${screen}.querySelectorAll('.qt-window-a11y-container input[type=text]')]` +
      '.find(e => e.getBoundingClientRect().width > 100)'
    await until('no search field in the Settings dialog', () => state.page.evaluate(`!!${field}`), 10000)
    const clip = await state.page.evaluate(
      `(r => ({ x: r.x, y: r.y, width: r.width, height: r.height, scale: 1 }))(${field}.getBoundingClientRect())`)
    const shot = async () => (await state.page.send('Page.captureScreenshot', { format: 'png', clip })).data
    const before = await shot()
    await until('the text cursor in the Settings search field did not blink: no repaint without an input event',
                async () => (await shot()) !== before, 10000)
  },

  async m() {
    const debugLines = everyLine.filter(line => line.includes('\u001b[36mD\u001b[0m]')).length
    if (debugLines > 0) {
      throw new Error(`the client wrote ${debugLines} debug lines to the console: its logging rules are not applied`)
    }
    const refused = everyLine.find(line => line.includes('Ignoring malformed logging rule'))
    if (refused) {
      throw new Error(`Qt refuses a line of the logging rules: ${refused.trim()}`)
    }
  },
}

setTimeout(() => {
  console.log('the persistence checks stopped answering')
  process.exit(1)
}, seconds * 10000)
const [first] = await pages()
const state = { page: await attach(first), url: first.url }
let failed = false
for (const [name, check] of Object.entries(checks)) {
  try {
    await check(state)
    console.log(`persistence check (${name}) passed`)
  } catch (e) {
    console.log(`persistence check (${name}) FAILED: ${e.message}`)
    failed = true
  }
}
process.exit(failed ? 1 : 0)
