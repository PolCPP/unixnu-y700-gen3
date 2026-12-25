// node cdp.mjs URL WAIT_MS 'expression' — open URL in the test browser's first tab, wait, print what the expression gives.
const [url, wait, expr] = process.argv.slice(2);
const tab = (await (await fetch('http://127.0.0.1:9333/json')).json()).find(t => t.type === 'page');
const ws = new WebSocket(tab.webSocketDebuggerUrl); let id = 0; const open = {};
ws.onmessage = e => { const m = JSON.parse(e.data); if (m.id) { open[m.id]?.(m); delete open[m.id]; } };
await new Promise(r => ws.onopen = r);
const call = (method, params = {}) => new Promise(r => { open[++id] = r; ws.send(JSON.stringify({ id, method, params })); });
if (url !== '-') await call('Page.navigate', { url });
await new Promise(r => setTimeout(r, +wait));
const r = await call('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true, userGesture: true });
console.log(r.result?.result?.value ?? JSON.stringify(r));
ws.close();
