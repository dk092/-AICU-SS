#!/usr/bin/env node
'use strict';
/**
 * mvp-bridge —— 修理厂原型的「同源网关」
 *
 * 干两件事，别的什么都不干：
 *   1) 静态托管本目录（garage-tycoon.html 等），让游戏页面与 /api 同源；
 *   2) 把 /api/v1/* 转发到本机 mvp（默认 127.0.0.1:8787），并在 Node 侧用
 *      HMAC-SHA256 代签。设备密钥只存在于这个进程的内存里，浏览器一行都拿不到。
 *
 * 为什么不能直连：mvp 是单租户 HMAC + 设备号，密钥放前端等于公开。
 * 为什么不改 mvp：mvp 已入库并可作为第三方服务的既成接口，游戏侧适配应该在游戏侧完成。
 *
 * 用法：  node mvp-bridge.js        （或双击 start-game.cmd）
 * 环境变量：PORT（默认 8790）、BIZFLOW_DEVICE、BIZFLOW_SECRET、BIZFLOW_MVP
 *
 * 零依赖：只用 node:http / node:fs / node:path / node:crypto。
 */

const http = require('node:http');
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');

const PORT = Number(process.env.PORT || 8790);
const MVP = process.env.BIZFLOW_MVP || 'http://127.0.0.1:8787';
const DEVICE = process.env.BIZFLOW_DEVICE || 'DEV-GAME';
const SECRET = process.env.BIZFLOW_SECRET || 'sk-game-5e1c8b73a0';
const ROOT = __dirname;

/* ---------- 广告判重规则（唯一真源，改口径只改这里） ---------- */
/*
 * 判重为什么在网关 + SQLite 两层：
 *   前端拦不住任何人 —— 最后一道闸必须是数据库的 UNIQUE 约束。
 *   mvp 的 ad_event 已有 event_id PRIMARY KEY + client_req_id UNIQUE，
 *   所以把「会话 + 广告位 + 窗口」编码进 event_id，重复上报必然撞唯一键 →
 *   mvp 返回 DUPLICATE_EVENT 且不计费。**不改 mvp 表结构就拿到数据库级判重**。
 * 会话从哪来：网关下发 bf_sess cookie。刷新页面 = 同会话（刷新不重复计曝光），
 * 换浏览器/隐私窗口 = 新会话。
 */
const IMPRESSION_WINDOW_MS = 30 * 60 * 1000;   // 曝光：同会话同广告位 30 分钟只计 1 次
const CLICK_WINDOW_MS = 60 * 1000;             // 点击：同会话同广告位 60 秒只计 1 次
const CLICK_CAP_PER_SESSION = 3;               // 点击：单会话单广告位最多计 3 次
const AD_RULES = {
  'cmp-banner-cpm': { slot: 'slot-home-banner', name: '门头广告屏' },
  'cmp-shop-cpc': { slot: 'slot-shop-inter', name: '车间等候区屏' },
};

const SESSIONS = new Map();      // id -> { id, created, slots: { [slot]: {counted,dedup,capped,lastWindow} } }

function slotStat(sess, slot) {
  if (!sess.slots[slot]) sess.slots[slot] = { counted: 0, dedup: 0, capped: 0, lastWindow: '' };
  return sess.slots[slot];
}
function sessionOf(req) {
  const m = /(?:^|;\s*)bf_sess=([A-Za-z0-9_-]+)/.exec(req.headers.cookie || '');
  if (m) {
    if (!SESSIONS.has(m[1])) SESSIONS.set(m[1], { id: m[1], created: 0, slots: {} });   // 网关重启后沿用旧 cookie
    return SESSIONS.get(m[1]);
  }
  const id = 'GS-' + crypto.randomBytes(4).toString('hex');
  SESSIONS.set(id, { id, created: Date.now(), slots: {} });
  return SESSIONS.get(id);
}
const cookieHeader = (sess) => `bf_sess=${sess.id}; Path=/; Max-Age=86400; SameSite=Lax`;
const windowKey = (kind, tsMs) => {
  const w = kind === 'click' ? CLICK_WINDOW_MS : IMPRESSION_WINDOW_MS;
  return (kind === 'click' ? 'w60-' : 'w30-') + Math.floor(tsMs / w);
};

const MIME = {
  '.html': 'text/html; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.png': 'image/png',
  '.jpg': 'image/jpeg',
  '.svg': 'image/svg+xml',
  '.ico': 'image/x-icon',
  '.md': 'text/markdown; charset=utf-8',
};

const sha256hex = (s) => crypto.createHash('sha256').update(s || '', 'utf8').digest('hex');

/**
 * 签名域（与 mvp/lib/httpapi.js 的 auth() 严格一致）：
 *   METHOD \n pathname(含 /api/v1 前缀、不含 query) \n sha256hex(rawBody) \n ts(秒) \n nonce
 * 注意 ts 是「秒」，不是毫秒；写成毫秒会被判 ts 超出 ±300s 窗口。
 */
function signHeaders(method, pathname, rawBody) {
  const ts = String(Math.floor(Date.now() / 1000));
  const nonce = crypto.randomBytes(8).toString('hex');
  const canonical = `${method}\n${pathname}\n${sha256hex(rawBody)}\n${ts}\n${nonce}`;
  const sign = crypto.createHmac('sha256', SECRET).update(canonical, 'utf8').digest('hex');
  return { 'x-device': DEVICE, 'x-ts': ts, 'x-nonce': nonce, 'x-sign': sign };
}

function sendJson(res, code, obj, extra) {
  const body = Buffer.from(JSON.stringify(obj), 'utf8');
  res.writeHead(code, Object.assign({
    'Content-Type': 'application/json; charset=utf-8',
    'Content-Length': body.length,
    'Cache-Control': 'no-store',
  }, extra || {}));
  res.end(body);
}

function readAll(req) {
  return new Promise((resolve) => {
    const chunks = [];
    req.on('data', (c) => chunks.push(c));
    req.on('end', () => resolve(Buffer.concat(chunks)));
    req.on('error', () => resolve(Buffer.alloc(0)));
  });
}

/** 转发到 mvp：原路径原样带过去（含 /api/v1），body 原样，头由这里代签
 *  sess 显式传入（不能用模块级变量：并发请求会互相覆盖 cookie） */
function proxy(req, res, pathname, search, override, sess) {
  return readAll(req).then((buf) => {
    const raw = override ? JSON.stringify(override.body) : buf.toString('utf8');
    const target = new URL(MVP);
    const opts = {
      hostname: target.hostname,
      port: target.port || 80,
      method: req.method,
      path: pathname + (search || ''),
      headers: Object.assign(
        { 'content-type': req.headers['content-type'] || 'application/json', 'content-length': Buffer.byteLength(raw) },
        signHeaders(req.method, pathname, req.method === 'POST' ? raw : '')
      ),
    };
    const up = http.request(opts, (ur) => {
      const chunks = [];
      ur.on('data', (c) => chunks.push(c));
      ur.on('end', () => {
        const out = Buffer.concat(chunks);
        const code = /"code":"([A-Z_]+)"/.exec(out.toString('utf8'));
        console.log(`[bridge] ${req.method} ${pathname}${search || ''} -> ${ur.statusCode} ${code ? code[1] : ''}`);
        res.writeHead(ur.statusCode, Object.assign({
          'Content-Type': ur.headers['content-type'] || 'application/json; charset=utf-8',
          'Content-Length': out.length,
          'Cache-Control': 'no-store',
          'Set-Cookie': cookieHeader(sess),
        }, override ? override.hdr : {}));
        res.end(out);
      });
    });
    up.on('error', (e) => {
      console.log(`[bridge] ${req.method} ${pathname} -> 502 ${e.code || e.message}`);
      sendJson(res, 502, {
        ok: false, code: 'MVP_DOWN',
        msg: `转发失败：${e.code || e.message}。mvp 是否在 ${MVP} 上跑着？（先启动 bizflow-server\\mvp\\start.cmd）`,
      });
    });
    up.setTimeout(8000, () => up.destroy(new Error('ETIMEDOUT')));
    if (raw.length) up.write(raw);
    up.end();
  }).then(() => { if (override && override.after) override.after(); });
}

/* ---------- 广告打点：判重的最后一道闸在 mvp 的 UNIQUE 上 ---------- */
/* 上行一次调用，把 mvp 的响应原样读回来，好让网关知道「这次到底计没计」 */
function upstream(req, pathname, search, rawBody) {
  return new Promise((resolve) => {
    const target = new URL(MVP);
    const up = http.request({
      hostname: target.hostname,
      port: target.port || 80,
      method: req.method,
      path: pathname + (search || ''),
      headers: Object.assign(
        { 'content-type': 'application/json', 'content-length': Buffer.byteLength(rawBody) },
        signHeaders(req.method, pathname, rawBody)
      ),
    }, (ur) => {
      const chunks = [];
      ur.on('data', (c) => chunks.push(c));
      ur.on('end', () => resolve({ status: ur.statusCode, buf: Buffer.concat(chunks) }));
    });
    up.on('error', (e) => resolve({
      status: 502,
      buf: Buffer.from(JSON.stringify({ ok: false, code: 'MVP_DOWN', msg: `转发失败：${e.code || e.message}` })),
    }));
    up.setTimeout(8000, () => up.destroy(new Error('ETIMEDOUT')));
    up.write(rawBody);
    up.end();
  });
}

async function handleAdEvent(req, res, sess, pathname, search) {
  const buf = await readAll(req);
  let body = {};
  try { body = JSON.parse(buf.toString('utf8') || '{}'); } catch (_) { return sendJson(res, 400, { ok: false, code: 'BAD_JSON' }); }
  const rule = AD_RULES[body.campaign_id];
  if (!rule) return sendJson(res, 400, { ok: false, code: 'AD_RULE_UNKNOWN', msg: `未配置的广告活动 ${body.campaign_id}` });
  const kind = body.kind === 'click' ? 'click' : 'impression';
  const st = slotStat(sess, rule.slot);
  const wk = windowKey(kind, Date.now());

  /* 封顶只数「真的计了费」的点击，被 60s 窗口撞掉的击不算 */
  if (kind === 'click' && st.capped >= CLICK_CAP_PER_SESSION) {
    console.log(`[bridge] ad click 会话封顶 ${sess.id}/${rule.slot} -> SESSION_CAP_REACHED`);
    return sendJson(res, 200, {
      ok: true, code: 'SESSION_CAP_REACHED',
      data: { slot_id: rule.slot, kind, window: wk, counted: false, cap: CLICK_CAP_PER_SESSION, billed_fen: 0 },
    }, { 'Set-Cookie': cookieHeader(sess), 'x-bf-session': sess.id, 'x-bf-ad': 'cap', 'x-bf-window': wk });
  }

  const eventId = (kind === 'click' ? 'ADCLK:' : 'ADIMP:') + rule.slot + ':' + sess.id + ':' + wk;
  const clientReqId = (kind === 'click' ? 'adc:' : 'adi:') + rule.slot + ':' + sess.id + ':' + wk;
  const fwd = Object.assign({}, body, { event_id: eventId, client_req_id: clientReqId, player_id: 'sess:' + sess.id });

  const r = await upstream(req, pathname, search, JSON.stringify(fwd));
  let j = {};
  try { j = JSON.parse(r.buf.toString('utf8')); } catch (_) { }
  const dup = j.code === 'DUPLICATE_EVENT';
  let verdict;
  if (r.status >= 400) verdict = 'error';
  else if (dup) { verdict = 'dedup'; st.dedup += 1; }
  else { verdict = 'counted'; st.counted += 1; st.lastWindow = wk; if (kind === 'click') st.capped += 1; }

  /* 撞键时 mvp 会把你原来那条的 billed_fen 原样回显 —— 客户端容易误读成「又收了一次钱」。
   * 网关把这一趟明确改成 0，语义变成「这条没计费」。 */
  let out = r.buf;
  if (dup && j.data) {
    j.data = Object.assign({}, j.data, { billed_fen: 0, note: 'repeat_not_billed' });
    out = Buffer.from(JSON.stringify(j), 'utf8');
  }

  console.log(`[bridge] ad ${kind} ${sess.id}/${rule.slot} ${wk} -> ${verdict} (${j.code || r.status})`);
  res.writeHead(r.status, {
    'Content-Type': 'application/json; charset=utf-8',
    'Content-Length': out.length,
    'Cache-Control': 'no-store',
    'Set-Cookie': cookieHeader(sess),
    'x-bf-session': sess.id,
    'x-bf-window': wk,
    'x-bf-ad': verdict,
  });
  res.end(out);
}

/** 静态文件；目录默认 index.html，缺省回落 garage-tycoon.html */
function serveStatic(req, res, pathname, sess) {
  let rel = decodeURIComponent(pathname);
  if (rel === '/' || rel === '') rel = '/garage-tycoon.html';
  const abs = path.join(ROOT, path.normalize(rel).replace(/^([/\\])+/, ''));
  if (!abs.startsWith(ROOT)) return sendJson(res, 403, { ok: false, code: 'FORBIDDEN' });
  fs.readFile(abs, (err, data) => {
    if (err) return sendJson(res, 404, { ok: false, code: 'NOT_FOUND', msg: `没有这个文件：${rel}` });
    res.writeHead(200, {
      'Content-Type': MIME[path.extname(abs).toLowerCase()] || 'application/octet-stream',
      'Content-Length': data.length,
      'Cache-Control': 'no-store',
      'Set-Cookie': cookieHeader(sess),
    });
    res.end(data);
  });
}

let cursess = null;   // 仅用于 /api/bf/session 的自检输出，不参与响应头

const server = http.createServer((req, res) => {
  const u = new URL(req.url, 'http://localhost');
  const sess = sessionOf(req);
  cursess = sess;

  /* 网关自己的只读视图：界面用它显示「本会话计了几次 / 撞掉几个窗口」 */
  if (u.pathname === '/api/bf/session') {
    return sendJson(res, 200, {
      ok: true, data: {
        session: sess.id, device: DEVICE, mvp: MVP,
        rules: { impression_window_ms: IMPRESSION_WINDOW_MS, click_window_ms: CLICK_WINDOW_MS, click_cap: CLICK_CAP_PER_SESSION },
        slots: sess.slots, campaigns: AD_RULES,
      },
    }, { 'Set-Cookie': cookieHeader(sess) });
  }

  if (u.pathname.startsWith('/api/')) {
    if (!u.pathname.startsWith('/api/v1/')) return sendJson(res, 404, { ok: false, code: 'NOT_FOUND' });
    if (req.method === 'POST' && u.pathname === '/api/v1/ad/events') return handleAdEvent(req, res, sess, u.pathname, u.search);
    return proxy(req, res, u.pathname, u.search, null, sess);
  }
  if (req.method !== 'GET' && req.method !== 'HEAD') return sendJson(res, 405, { ok: false, code: 'METHOD_NOT_ALLOWED' });
  return serveStatic(req, res, u.pathname, sess);
});

server.listen(PORT, '127.0.0.1', () => {
  console.log('');
  console.log('  修理厂原型 · 同源网关');
  console.log(`  页面   http://127.0.0.1:${PORT}/`);
  console.log(`  转发   /api/v1/*  ->  ${MVP}   （设备 ${DEVICE}，密钥在服务端内存里）`);
  console.log(`  广告   曝光 ${IMPRESSION_WINDOW_MS / 60000} 分钟窗口去重 / 点击 ${CLICK_WINDOW_MS / 1000} 秒频控 + 会话封顶 ${CLICK_CAP_PER_SESSION} 次`);
  console.log('  会话   cookie bf_sess（刷新沿用同一会话，换浏览器才换会话）');
  console.log('  关闭窗口即停。Ctrl+C 也可以。');
  console.log('');
});