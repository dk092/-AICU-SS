#!/usr/bin/env node
'use strict';
/**
 * e2e-check —— 用本机 Edge（headless + CDP）把 garage-tycoon.html 真跑一遍
 *
 * 为什么不用 puppeteer：本仓零依赖是硬规矩。这里只用到 Node 22 内置的 WebSocket
 * 和 Edge 自带的 --remote-debugging-port，不引任何 npm 包。
 *
 * 覆盖：开局对账 → 接车 → 开工（车间屏曝光）→ 检测×2 → 确诊 → 报价决策 →
 *       配件真扣款 → 试车 → 交车 → 平台账户抽干 → 拒单 → 结转 → 再买件成功
 *       → 两广告位点击/结算 → 会员卡
 *
 * 用法：node e2e-check.js          （先把 mvp(8787) 与网关(8790) 起好）
 */

const { spawn } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');

const EDGE = 'C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe';
const PORT = 9222;
const PAGE = 'http://127.0.0.1:8790/';
const SHOTS = path.join(__dirname, 'screenshots');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

let ws = null;
let seq = 0;
const waiters = new Map();

function rpc(method, params) {
  return new Promise((resolve, reject) => {
    const id = ++seq;
    waiters.set(id, { resolve, reject });
    ws.send(JSON.stringify({ id, method, params: params || {} }));
  });
}

async function js(expr, awaitPromise = true) {
  const r = await rpc('Runtime.evaluate', { expression: expr, awaitPromise, returnByValue: true });
  if (r.exceptionDetails) {
    const d = r.exceptionDetails;
    throw new Error('EVAL 异常：' + (d.exception && d.exception.description ? d.exception.description.split('\n')[0] : d.text));
  }
  return r.result ? r.result.value : undefined;
}

async function shot(name) {
  /* 整页截图：3 栏布局比视口高，只截视口会看不到「③ 选件」和拒单提示 */
  const lm = await rpc('Page.getLayoutMetrics');
  const w = Math.ceil(lm.cssContentSize.width);
  const h = Math.ceil(lm.cssContentSize.height);
  const r = await rpc('Page.captureScreenshot', {
    format: 'png', captureBeyondViewport: true,
    clip: { x: 0, y: 0, width: w, height: Math.min(h, 2400), scale: 1 },
  });
  const p = path.join(SHOTS, name);
  fs.writeFileSync(p, Buffer.from(r.data, 'base64'));
  return p;
}

async function waitFor(expr, ms = 8000, label = '') {
  const t0 = Date.now();
  while (Date.now() - t0 < ms) {
    if (await js(expr)) return true;
    await sleep(200);
  }
  throw new Error('等待超时：' + (label || expr));
}

/* 点击（DOM 级，等同于用户点在那个按钮上）；页面每 160ms 重绘，所以要重试 */
async function clickSel(sel, verify, tries = 25) {
  for (let i = 0; i < tries; i++) {
    await js(`(()=>{const b=document.querySelector(${JSON.stringify(sel)});if(!b||b.disabled)return false;b.click();return true;})()`);
    await sleep(250);
    if (!verify || (await js(verify))) return true;
  }
  return false;
}

const PANEL = `(()=>{const t=(id)=>{const e=document.getElementById(id);return e?e.textContent.trim():null};
  return {state:t('srvState'),local:t('srvLocal'),balance:t('srvBalance'),diff:t('srvDiff'),
          chain:t('srvChain'),banner:t('srvWin'),workshop:t('srvWs'),today:t('srvAd'),
          settle:t('srvSettle'),btn:t('btnSettleLocal'),sess:(SRV.sess||{}).session,
          money:(typeof S!=='undefined'?S.money:null),rep:(typeof S!=='undefined'?S.rep:null),
          slots:(typeof S!=='undefined'?S.slots:null)};})()`;

const say = (tag, obj) => console.log('[' + tag + '] ' + JSON.stringify(obj));

/* 开场会弹出「教程」遮罩，截图前要关掉 */
async function closeModal() {
  await js(`(()=>{const m=document.getElementById('modal');if(m){m.classList.remove('show');}return true;})()`);
  await sleep(300);
}

(async () => {
  fs.mkdirSync(SHOTS, { recursive: true });
  const profile = path.join(__dirname, '.edge-e2e');
  const proc = spawn(EDGE, [
    '--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check',
    '--remote-debugging-port=' + PORT, '--user-data-dir=' + profile,
    '--window-size=1500,1250', PAGE,
  ], { stdio: 'ignore' });

  let target = null;
  for (let i = 0; i < 40 && !target; i++) {
    await sleep(300);
    try {
      const list = await (await fetch('http://127.0.0.1:' + PORT + '/json/list')).json();
      target = list.find((t) => t.type === 'page' && t.webSocketDebuggerUrl);
    } catch (_) { }
  }
  if (!target) throw new Error('Edge 调试端口没起来');

  ws = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
  ws.onmessage = (ev) => {
    const m = JSON.parse(ev.data);
    if (m.id && waiters.has(m.id)) {
      const w = waiters.get(m.id);
      waiters.delete(m.id);
      m.error ? w.reject(new Error(m.error.message)) : w.resolve(m.result);
    }
  };
  await rpc('Runtime.enable');
  await rpc('Page.enable');

  try {
    /* ---------- 1. 开局 ---------- */
    await waitFor('typeof SRV !== "undefined" && SRV.online === true && SRV.balance !== null', 15000, 'SRV.online');
    await sleep(1200);
    const p1 = await js(PANEL);
    say('01-开局', p1);
    await closeModal();
    await shot('03-对账面板-开局对齐1200.png');

    /* ---------- 1.5 刷新页面：曝光不重复计（会话 cookie 不变） ---------- */
    const beforeReload = await js('({today: document.getElementById("srvAd").textContent, banner: SRV.sess.slots["slot-home-banner"] || null, sess: SRV.sess.session})');
    await rpc('Page.navigate', { url: PAGE });
    await waitFor('typeof SRV !== "undefined" && SRV.online === true && SRV.balance !== null', 15000, 'reload SRV.online');
    await sleep(1200);
    await closeModal();
    const afterReload = await js('({today: document.getElementById("srvAd").textContent, banner: SRV.sess.slots["slot-home-banner"] || null, sess: SRV.sess.session, balance: document.getElementById("srvBalance").textContent, log: document.getElementById("log").textContent.trim().split("\\n").slice(-3)})');
    say('01.5-刷新去重', { before: beforeReload, after: afterReload });

    /* ---------- 2. 接车 ---------- */
    await js(`(()=>{for(let i=0;i<15;i++){spawnCar();if(S.queue.some(c=>c.kind==='repair'))break;}render();return S.queue.map(c=>c.id+':'+c.kind+':'+c.faultId);})()`);
    say('02-门口', await js('S.queue.map(c=>({id:c.id,kind:c.kind,fault:c.faultId,fee:c.fee}))'));
    const got = await clickSel('.btn-recv', 'S.waiting.length > 0');
    say('02-接待', { ok: got, waiting: await js('S.waiting.map(c=>c.id+":"+c.kind)') });

    /* ---------- 3. 开工（这里会打车间屏曝光） ---------- */
    const worked = await clickSel('.btn-work', 'S.order !== null');
    say('03-开工', { ok: worked, order: await js('S.order && {id:S.order.id,fault:S.order.faultId,fee:S.order.fee,pf:S.order.pf}') });
    await sleep(600);

    /* ---------- 4. 检测 2 项 ---------- */
    await js(`(()=>{const c=document.querySelectorAll('.check');c[0]&&c[0].click();c[1]&&c[1].click();return S.order.revealed;})()`);
    await sleep(400);
    say('04-检测', { revealed: await js('S.order.revealed'), order: await js('S.order.id') });

    /* ---------- 5. 确诊（点真实故障，保证链路正向） ---------- */
    const trueFault = await js('S.order.faultId');
    await clickSel('[data-fault="' + trueFault + '"]', 'S.order.diagnosed !== null');
    say('05-确诊', { diagnosed: await js('S.order.diagnosed') });

    /* ---------- 6. ②.5 报价决策：推原厂件 ---------- */
    const accBefore = await js('clientAcceptance(S.order)');
    const adSeen = await js('!!SRV.expo["slot-shop-inter"]');
    await clickSel('[data-push="oem"]', 'S.order.push !== null && S.order.push !== undefined');
    say('06-报价', { acceptance: accBefore, adSeen, push: await js('S.order.push'), fee: await js('S.order.fee'), rep: await js('S.rep') });

    /* ---------- 7. 选件：真扣款 ---------- */
    await clickSel('[data-part="oem"]', 'S.order.part !== null || !!S.order.partErr');
    await sleep(500);
    say('07-选件', { part: await js('S.order.part'), partErr: await js('S.order.partErr || null'), panel: await js(PANEL) });
    await shot('04-报价决策与选件-平台真扣款.png');

    /* ---------- 8. 试车 + 交车 ---------- */
    await clickSel('#btnDrive', 'S.order.result !== undefined && S.order.result !== null');
    await sleep(400);
    say('08-试车', { result: await js('S.order.result'), money: await js('S.money'), rep: await js('S.rep') });
    await clickSel('#btnNext', 'S.order === null');
    await sleep(300);
    say('09-交车', { money: await js('S.money'), rep: await js('S.rep'), slots: await js('S.slots'), panel: await js(PANEL) });
    await shot('05-交车后-对账面板差额.png');

    /* ---------- 10. 把平台账户抽干（模拟"钱都花在采购上了"） ---------- */
    const drain = await js(`(async()=>{
      const bal = await (await fetch('/api/v1/account/acc-player-1')).json();
      const yuan = Math.max(1, Math.floor((bal.data.account.balance_fen/100) - 1));
      const r = await fetch('/api/v1/orders',{method:'POST',headers:{'content-type':'application/json'},
        body:JSON.stringify({client_req_id:'DRAIN-'+Date.now(),product_id:'SKU-PART-CREDIT',qty:yuan,account_id:'acc-player-1',pay_type:'wx',operator:'e2e-drain'})});
      const j = await r.json();
      const p = await fetch('/api/v1/orders/'+j.data.order.biz_flow_id+'/pay',{method:'POST',headers:{'content-type':'application/json'},body:'{}'});
      const pj = await p.json();
      await srvRefresh(); srvRender();
      return {drained:yuan, order:j.data.order.biz_flow_id, status:pj.data.order.status, balance:SRV.balance};
    })()`);
    say('10-抽干', drain);

    /* ---------- 11. 余额不足 → 拒单 ---------- */
    await js(`(()=>{S.queue = S.queue.filter(c=>c.kind==='repair');
      for(let i=0;i<20 && !S.queue.some(c=>c.kind==='repair');i++) spawnCar();
      S.queue = S.queue.filter(c=>c.kind==='repair').slice(0,1); render();
      return S.queue.map(c=>c.id+':'+c.kind+':'+c.faultId);})()`);
    say('11-门口(仅维修车)', await js('S.queue.map(c=>({id:c.id,fault:c.faultId,fee:c.fee}))'));
    await clickSel('.btn-recv', 'S.waiting.length > 0');
    await clickSel('.btn-work', 'S.order !== null && S.order.kind === "repair"');
    await sleep(500);
    await js(`(()=>{const c=document.querySelectorAll('.check');c[0]&&c[0].click();c[1]&&c[1].click();})()`);
    const f2 = await js('S.order.faultId');
    await clickSel('[data-fault="' + f2 + '"]', 'S.order.diagnosed !== null');
    await clickSel('[data-push="oem"]', 'S.order.push !== null && S.order.push !== undefined');
    const balBeforeBuy = await js('SRV.balance');
    await clickSel('[data-part="oem"]', 'S.order.part !== null || !!S.order.partErr');
    await sleep(400);
    say('11-拒单', { balance: balBeforeBuy, partErr: await js('S.order.partErr || null'),
                    part: await js('S.order.part'), money: await js('S.money') });
    await shot('06-余额不足拒单.png');

    /* ---------- 12. 结转（死锁逃生口）→ 再买件成功 ---------- */
    const beforeSettle = await js(PANEL);
    await clickSel('#btnSettleLocal', 'SRV.balance > 500');
    await sleep(500);
    say('12-结转', { before: beforeSettle, after: await js(PANEL) });
    await shot('07-结转营业款后.png');
    await clickSel('[data-part="oem"]', 'S.order.part !== null || !!S.order.partErr');
    await sleep(700);
    say('12b-结转后再买件', { part: await js('S.order.part'), partErr: await js('S.order.partErr || null'),
                              balance: await js('SRV.balance'), money: await js('S.money') });

    /* ---------- 13. 车间屏点击（CPC 计费）+ 两个广告位各自结算 ---------- */
    await js(`(()=>{const b=document.getElementById('wsAd');if(b)b.click();return true;})()`);
    await sleep(600);
    say('13-车间屏点击', { workshop: await js('(SRV.sess.slots||{})["slot-shop-inter"]'), balance: await js('SRV.balance') });
    await clickSel('#btnSrvSettle', 'true');
    await clickSel('#btnSrvSettleShop', 'true');
    await sleep(400);
    say('14-两广告位结算', { settle: await js('document.getElementById("srvSettle").textContent'), today: await js('document.getElementById("srvAd").textContent') });
    await shot('08-两个广告位与结算.png');

    /* ---------- 14. 会员卡 ---------- */
    const beforeVip = await js('SRV.balance');
    await clickSel('#btnMemberCard', 'S.vip === true');
    await sleep(500);
    say('15-会员卡', { before: beforeVip, after: await js('SRV.balance'), vip: await js('S.vip') });

    /* ---------- 15. 收尾：日志尾 ---------- */
    say('16-最终面板', await js(PANEL));
    say('16-日志尾', await js('document.getElementById("log").textContent.trim().split("\\n").slice(-14)'));
    await shot('09-收尾全链路.png');
    console.log('E2E_OK');
  } finally {
    try { ws.close(); } catch (_) { }
    try { proc.kill(); } catch (_) { }
  }
})().catch((e) => { console.error('E2E_FAIL', e.message); process.exitCode = 1; });
