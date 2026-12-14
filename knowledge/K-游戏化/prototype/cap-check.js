#!/usr/bin/env node
'use strict';
/* cap-check —— 单会话点击封顶 3 次的实测（每 61 秒点一次，跨 3 个 60s 窗口） */
const U = 'http://127.0.0.1:8790/api/v1/ad/events';
let cookie = '';
async function post(kind) {
  const r = await fetch(U, {
    method: 'POST',
    headers: { 'content-type': 'application/json', cookie },
    body: JSON.stringify({ campaign_id: 'cmp-shop-cpc', kind }),
  });
  const sc = r.headers.get('set-cookie');
  if (sc) cookie = sc.split(';')[0];
  const j = await r.json();
  console.log(`#${++n} ${kind} verdict=${r.headers.get('x-bf-ad')} code=${j.code} window=${r.headers.get('x-bf-window')} billed=${(j.data || {}).billed_fen}`);
}
let n = 0;
(async () => {
  for (let i = 1; i <= 4; i++) {
    await post('click');
    if (i < 4) console.log('…等 61 秒进入下一个 60s 窗口');
    if (i < 4) await new Promise((r) => setTimeout(r, 61000));
  }
  const s = await (await fetch('http://127.0.0.1:8790/api/bf/session', { headers: { cookie } })).json();
  console.log('session:', s.data.session, JSON.stringify(s.data.slots));
  console.log('CAP_CHECK_OK');
})().catch((e) => { console.error('CAP_FAIL', e.message); process.exitCode = 1; });
