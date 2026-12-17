#!/usr/bin/env node
/*
 * 移动端阅读器实测脚本：node knowledge/check_reader_mobile.js [--outdir DIR] [--no-shots]
 * 通过 Node 22 内置 WebSocket 直连 Edge/Chrome DevTools Protocol（不依赖 Playwright/Puppeteer），
 * 在 390x844、360x640 两个手机视口实测：无水平溢出、可点元素均 >=48x48 CSS px、相邻间距 >=8px、
 * 主按钮宽度 >=1/2 屏且高度 >=56px、底部控制条不遮挡追光当前块、抽屉/搜索/目录可展开，并截图。
 * 同时以 1440x900 跑一遍桌面端回归（侧栏/顶栏按钮/单行朗读条保持可用）。
 */
'use strict';
const fs = require('fs');
const os = require('os');
const path = require('path');
const http = require('http');
const net = require('net');
const { spawn } = require('child_process');
const { pathToFileURL } = require('url');

const ROOT = __dirname;
const args = process.argv.slice(2);
const getArg = (flag) => { const i = args.indexOf(flag); return i >= 0 ? args[i + 1] : null; };
const OUTDIR = getArg('--outdir') || path.join(os.tmpdir(), 'aicu-kb-mobile-shots');
const NO_SHOTS = args.includes('--no-shots');

function findBrowser() {
  const env = process.env.BROWSER_PATH || process.env.EDGE_PATH;
  const candidates = [
    env,
    'C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe',
    'C:\\Program Files\\Microsoft\\Edge\\Application\\msedge.exe',
    'C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe',
    '/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge',
    '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
    '/usr/bin/google-chrome', '/usr/bin/chromium', '/usr/bin/chromium-browser'
  ].filter(Boolean);
  for (const c of candidates) { try { if (fs.existsSync(c)) return c; } catch (e) {} }
  throw new Error('未找到 Edge/Chrome 可执行文件，可用 BROWSER_PATH 指定');
}

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
function freePort() {
  return new Promise((res, rej) => {
    const s = net.createServer();
    s.once('error', rej);
    s.listen(0, '127.0.0.1', () => { const p = s.address().port; s.close(() => res(p)); });
  });
}
function httpJson(url) {
  return new Promise((res, rej) => {
    const req = http.get(url, (r) => {
      let d = ''; r.on('data', (c) => d += c); r.on('end', () => { try { res(JSON.parse(d)); } catch (e) { rej(e); } });
    });
    req.on('error', rej);
    req.setTimeout(2000, () => { req.destroy(new Error('timeout')); });
  });
}

class CDP {
  constructor(url) {
    this.wsUrl = url; this.nextId = 1; this.pending = new Map(); this.events = [];
    this.closed = false;
  }
  async open() {
    await new Promise((res, rej) => {
      this.ws = new WebSocket(this.wsUrl);
      this.ws.addEventListener('open', res, { once: true });
      this.ws.addEventListener('error', (e) => rej(new Error('WebSocket 连接失败: ' + (e && e.message || 'error'))), { once: true });
    });
    this.ws.addEventListener('message', (ev) => {
      let msg; try { msg = JSON.parse(ev.data); } catch (e) { return; }
      if (msg.id && this.pending.has(msg.id)) {
        const { resolve, reject, timer } = this.pending.get(msg.id);
        clearTimeout(timer); this.pending.delete(msg.id);
        if (msg.error) reject(new Error(msg.error.message || JSON.stringify(msg.error)));
        else resolve(msg.result || {});
      } else if (msg.method) {
        this.events.push(msg);
      }
    });
    this.ws.addEventListener('close', () => { this.closed = true; });
  }
  send(method, params) {
    return new Promise((resolve, reject) => {
      if (this.closed) { reject(new Error('CDP closed')); return; }
      const id = this.nextId++;
      const timer = setTimeout(() => { this.pending.delete(id); reject(new Error('CDP timeout: ' + method)); }, 15000);
      this.pending.set(id, { resolve, reject, timer });
      this.ws.send(JSON.stringify({ id, method, params: params || {} }));
    });
  }
  close() { try { if (this.ws) this.ws.close(); } catch (e) {} }
}

async function connectTarget(port) {
  let page = null;
  for (let i = 0; i < 80; i++) {
    try {
      const list = await httpJson(`http://127.0.0.1:${port}/json/list`);
      page = Array.isArray(list) ? list.find((t) => t.type === 'page' && t.webSocketDebuggerUrl) : null;
      if (page) break;
    } catch (e) {}
    await sleep(150);
  }
  if (!page) throw new Error('未能发现 Edge/Chrome 调试目标');
  const cdp = new CDP(page.webSocketDebuggerUrl);
  await cdp.open();
  return cdp;
}

async function waitReady(cdp, timeoutMs = 15000) {
  const start = Date.now();
  while (Date.now() - start < timeoutMs) {
    try {
      const r = await cdp.send('Runtime.evaluate', { expression: 'document.readyState', returnByValue: true });
      if (r.result && r.result.value === 'complete') return true;
    } catch (e) {}
    await sleep(80);
  }
  return false;
}

async function evalValue(cdp, expression, awaitPromise = true) {
  const r = await cdp.send('Runtime.evaluate', { expression, awaitPromise, returnByValue: true, userGesture: true });
  if (r.exceptionDetails) {
    const d = r.exceptionDetails;
    throw new Error('页面脚本异常: ' + (d.exception && (d.exception.description || d.exception.value) || d.text || 'unknown'));
  }
  return r.result ? r.result.value : undefined;
}

async function screenshot(cdp, outPath) {
  const r = await cdp.send('Page.captureScreenshot', { format: 'png', fromSurface: true, captureBeyondViewport: false });
  fs.writeFileSync(outPath, Buffer.from(r.data, 'base64'));
}

/* ---------- 页面内实测函数（会被序列化后在浏览器执行） ---------- */
async function pageChecks(mode) {
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  const rect = (el) => { const r = el.getBoundingClientRect(); return { w: Math.round(r.width * 10) / 10, h: Math.round(r.height * 10) / 10, left: Math.round(r.left * 10) / 10, right: Math.round(r.right * 10) / 10, top: Math.round(r.top * 10) / 10, bottom: Math.round(r.bottom * 10) / 10 }; };
  const visible = (el) => { const cs = getComputedStyle(el); const r = el.getBoundingClientRect(); return cs.display !== 'none' && cs.visibility !== 'hidden' && r.width > 0.5 && r.height > 0.5; };
  const out = { mode, viewport: [innerWidth, innerHeight], overflow: Math.max(document.documentElement.scrollWidth, document.body.scrollWidth) - innerWidth, errors: [], groups: {}, spacing: {}, notes: [] };
  const check = (label, sels, min = 48) => {
    const rows = [];
    for (const sel of sels) {
      for (const el of document.querySelectorAll(sel)) {
        if (!visible(el) || el.closest('[hidden]')) continue;
        const rr = rect(el);
        const item = { sel, id: el.id || '', text: (el.textContent || '').trim().replace(/\s+/g, ' ').slice(0, 24), w: rr.w, h: rr.h };
        rows.push(item);
        if (rr.w < min - 0.5 || rr.h < min - 0.5) out.errors.push(`${label} ${sel}${el.id ? '#' + el.id : ''} "${item.text}" ${rr.w}x${rr.h} < ${min}`);
      }
    }
    out.groups[label] = rows;
  };
  const checkGap = (label, parentSel, min = 8, vertical = false) => {
    const p = document.querySelector(parentSel);
    if (!p) return;
    const cs = getComputedStyle(p);
    const gapVal = vertical ? parseFloat(cs.rowGap || cs.gap || '0') : parseFloat(cs.columnGap || cs.gap || '0');
    out.spacing[label] = isNaN(gapVal) ? 0 : Math.round(gapVal * 10) / 10;
    if (out.spacing[label] < min - 0.1) out.errors.push(`间距 ${label} (${parentSel}) = ${out.spacing[label]}px < ${min}px`);
  };

  // overflow check in initial state
  if (out.overflow > 0.5) out.errors.push(`初始水平溢出 ${out.overflow}px`);

  // header visible controls
  check('header', ['#menu-btn', '#search-toggle', '#more-btn', '.brand'].filter((s) => { const el = document.querySelector(s); return el && visible(el); }));
  checkGap('header', '#site-header', 8);
  const headerH = document.querySelector('#site-header').getBoundingClientRect().height;
  out.headerHeight = Math.round(headerH * 10) / 10;

  // header more drawer
  const moreBtn = document.querySelector('#more-btn');
  if (moreBtn) {
    moreBtn.click(); await sleep(120);
    check('headerMore', ['#header-actions .btn', '#header-actions a.btn']);
    checkGap('headerMore', '#header-actions', 8);
    const hdr = document.querySelector('#site-header');
    out.headerMoreOpen = hdr.classList.contains('more-open');
    if (out.overflow > 0.5) out.errors.push(`更多抽屉打开后水平溢出 ${out.overflow}px`);
    moreBtn.click(); await sleep(60);
  }

  // search toggle expands full-width row
  const st = document.querySelector('#search-toggle');
  if (st) {
    st.click(); await sleep(160);
    const si = document.querySelector('#search'); const sr = si.getBoundingClientRect();
    out.search = { w: Math.round(sr.width * 10) / 10, h: Math.round(sr.height * 10) / 10, left: Math.round(sr.left), right: Math.round(sr.right), vw: innerWidth };
    if (sr.width < innerWidth - 24 || sr.height < 47.5 || sr.left < 0 || sr.right > innerWidth + 0.5) out.errors.push('搜索展开后不是全宽/尺寸不足: ' + JSON.stringify(out.search));
    if (document.activeElement !== si) out.errors.push('搜索展开后未聚焦输入框');
    st.click(); await sleep(60);
  }

  // sidebar drawer
  const mb = document.querySelector('#menu-btn');
  if (mb) {
    mb.click(); await sleep(280);
    const side = document.querySelector('#sidebar');
    out.sidebarOpen = side.classList.contains('open');
    check('sideLevels', ['.side-levels-nav a']);
    check('sideTabs', ['.side-tabs button']);
    check('sidebarSummary', ['nav.sidebar-nav summary']);
    check('sidebarItem', ['nav.sidebar-nav a.item']);
    // spacing between first few article items
    const items = Array.from(document.querySelectorAll('nav.sidebar-nav a.item')).slice(0, 6).map((el) => el.getBoundingClientRect());
    if (items.length > 2) {
      const gaps = [];
      for (let i = 1; i < items.length; i++) gaps.push(Math.round((items[i].top - items[i - 1].bottom) * 10) / 10);
      out.spacing.sidebarItemGaps = gaps;
      if (gaps.some((g) => g < 7.9)) out.errors.push('侧栏目录相邻项间距 < 8px: ' + gaps.join(','));
    }
    mb.click(); await sleep(140);
  }

  if (mode === 'article') {
    check('articleTop', ['#btn-read', '.doc-actions .btn', '.banner button', '.crumbs a', '.prev-next a', '.idx-links a']);
    checkGap('docActions', '.doc-actions', 8);
    check('readerPrimary', ['#rb-play', '#rb-next', '#rb-more']);
    checkGap('readerRow', '.reader-bar .rb-row', 8);
    const bar = document.querySelector('#reader-bar');
    const play = document.querySelector('#rb-play'), next = document.querySelector('#rb-next'), more = document.querySelector('#rb-more');
    const pr = play.getBoundingClientRect(), nr = next.getBoundingClientRect(), mr = more.getBoundingClientRect(), br = bar.getBoundingClientRect();
    const gapPN = Math.round((nr.left - pr.right) * 10) / 10, gapNM = Math.round((mr.left - nr.right) * 10) / 10;
    out.spacing.readerPrimaryGaps = [gapPN, gapNM];
    if (gapPN < 7.9 || gapNM < 7.9) out.errors.push('底部主按钮相邻间距 < 8px: ' + gapPN + ',' + gapNM);
    out.bar = {
      h: Math.round(br.height * 10) / 10,
      playW: Math.round(pr.width * 10) / 10, playH: Math.round(pr.height * 10) / 10,
      halfViewport: innerWidth / 2,
      playWidthOk: pr.width >= innerWidth / 2 - 0.5,
      playHeightOk: pr.height >= 56 - 0.5,
      next: { w: Math.round(nr.width * 10) / 10, h: Math.round(nr.height * 10) / 10 },
      more: { w: Math.round(mr.width * 10) / 10, h: Math.round(mr.height * 10) / 10 }
    };
    const bodyPadBottom = parseFloat(getComputedStyle(document.body).paddingBottom) || 0;
    out.bodyPaddingBottom = Math.round(bodyPadBottom * 10) / 10;
    if (bodyPadBottom < out.bar.h) out.errors.push(`body padding-bottom ${bodyPadBottom} < 控制条高 ${out.bar.h}`);
    if (!out.bar.playWidthOk) out.errors.push(`主朗读按钮宽 ${out.bar.playW} < 半屏 ${out.bar.halfViewport}`);
    if (!out.bar.playHeightOk) out.errors.push(`主朗读按钮高 ${out.bar.playH} < 56`);
    if (out.bar.next.h < 56 || out.bar.next.w < 48) out.errors.push('下一块按钮尺寸不足: ' + JSON.stringify(out.bar.next));
    if (out.bar.more.h < 56 || out.bar.more.w < 48) out.errors.push('更多按钮尺寸不足: ' + JSON.stringify(out.bar.more));
    out.primaryTexts = { play: play.textContent.trim(), next: next.textContent.trim(), more: more.textContent.trim() };
    ['播放/暂停/继续主按钮', '下一块'].forEach((label, i) => {
      const txt = i === 0 ? play.textContent : next.textContent;
      if (!/[\u4e00-\u9fff]/.test(txt)) out.errors.push(label + '缺少中文文字标签: ' + txt);
    });
    if (!/[\u4e00-\u9fff]/.test(more.textContent)) out.errors.push('更多按钮缺少中文文字标签');

    // reader more sheet
    if (more) {
      more.click(); await sleep(220);
      check('readerSheet', ['.rb-sheet-head .btn', '#rb-prev-mobile', '.rb-secondary .btn', '.rb-secondary select', '.rb-secondary input[type=range]']);
      const sec = document.querySelector('#rb-secondary');
      const sr = sec.getBoundingClientRect();
      out.sheet = { w: Math.round(sr.width * 10) / 10, h: Math.round(sr.height * 10) / 10, top: Math.round(sr.top), bottom: Math.round(sr.bottom), overflowY: getComputedStyle(sec).overflowY, open: bar.classList.contains('more-open') };
      if (!out.sheet.open) out.errors.push('更多面板未展开');
      if (out.overflow > 0.5) out.errors.push(`更多面板打开后水平溢出 ${out.overflow}px`);
      // field label text present & select height
      const fields = Array.from(sec.querySelectorAll('.rb-field'));
      out.sheetFields = fields.map((f) => ({ label: (f.querySelector('span') || f).textContent.trim(), h: Math.round(f.getBoundingClientRect().height * 10) / 10, controlH: Math.round((f.querySelector('select,input') || f).getBoundingClientRect().height * 10) / 10 }));
      if (fields.some((f) => !(f.querySelector('span') && f.querySelector('span').textContent.trim()))) out.errors.push('更多面板存在无文字说明的设置项');
      // buttons vertical spacing
      const btns = Array.from(sec.querySelectorAll(':scope > .btn')).map((b) => b.getBoundingClientRect());
      const bgaps = [];
      for (let i = 1; i < btns.length; i++) bgaps.push(Math.round((btns[i].top - btns[i - 1].bottom) * 10) / 10);
      out.spacing.sheetBtnGaps = bgaps;
      if (bgaps.some((g) => g < 7.9)) out.errors.push('更多面板按钮间距 < 8px: ' + bgaps.join(','));
      // pressed visual state
      const bgm = document.querySelector('#rb-bgm');
      const beforeBg = getComputedStyle(bgm).backgroundColor, beforeBorder = getComputedStyle(bgm).borderColor;
      bgm.click(); await sleep(100);
      const afterBg = getComputedStyle(bgm).backgroundColor, afterBorder = getComputedStyle(bgm).borderColor;
      out.pressedState = { beforeBg, afterBg, beforeBorder, afterBorder, ariaPressed: bgm.getAttribute('aria-pressed') };
      if (afterBg === beforeBg || afterBorder === beforeBorder) out.errors.push('配乐按钮选中态无背景/描边变化');
      bgm.click(); await sleep(50);
      // dim default
      const dim = document.querySelector('#rb-dim');
      out.dimDefault = parseFloat(dim.value);
      if (!(out.dimDefault >= 0.35)) out.errors.push('暗场不透明度默认值 < 0.35: ' + out.dimDefault);
      // close sheet
      const closeBtn = document.querySelector('#rb-more-close');
      if (closeBtn) closeBtn.click(); else more.click();
      await sleep(120);
      if (bar.classList.contains('more-open')) out.errors.push('更多面板无法收起');
    }

    // typography / contrast / scroll containers
    const bodyEl = document.querySelector('#doc-body');
    const bcs = getComputedStyle(bodyEl);
    const fsPx = parseFloat(bcs.fontSize); const lhPx = parseFloat(bcs.lineHeight);
    out.typography = { bodyFontSize: bcs.fontSize, lineHeight: bcs.lineHeight, ratio: Math.round((lhPx / fsPx) * 100) / 100 };
    if (fsPx < 15.9) out.errors.push('正文移动端字号 < 16px: ' + bcs.fontSize);
    if (lhPx / fsPx < 1.69) out.errors.push('正文移动端行高比 < 1.7: ' + out.typography.ratio);
    const parseRgb = (c) => { const m = c.match(/rgba?\(([^)]+)\)/); if (!m) return null; const p = m[1].split(',').map((x) => parseFloat(x)); return [p[0], p[1], p[2]]; };
    const lum = (rgb) => { const f = (v) => { v /= 255; return v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4); }; return 0.2126 * f(rgb[0]) + 0.7152 * f(rgb[1]) + 0.0722 * f(rgb[2]); };
    const contrast = (fg, bg) => { const a = lum(fg), b = lum(bg); return (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05); };
    const bgC = parseRgb(getComputedStyle(document.body).backgroundColor), inkC = parseRgb(bcs.color), titleC = parseRgb(getComputedStyle(document.querySelector('.doc-title')).color);
    if (bgC && inkC && titleC) {
      out.contrast = { body: Math.round(contrast(inkC, bgC) * 100) / 100, title: Math.round(contrast(titleC, bgC) * 100) / 100 };
      if (out.contrast.body < 4.5 || out.contrast.title < 4.5) out.errors.push('标题/正文对比度 < 4.5: ' + JSON.stringify(out.contrast));
    }
    const pres = Array.from(document.querySelectorAll('#doc-body pre'));
    const tables = Array.from(document.querySelectorAll('#doc-body table'));
    const tws = Array.from(document.querySelectorAll('#doc-body .table-wrap'));
    out.scrollContainers = { pre: pres.length, preScrollable: pres.filter((p) => ['auto', 'scroll'].includes(getComputedStyle(p).overflowX)).length, tables: tables.length, tableWraps: tws.length, tableScrollable: tws.filter((t) => ['auto', 'scroll'].includes(getComputedStyle(t).overflowX)).length, tablesInWrap: tables.filter((t) => !!t.closest('.table-wrap')).length };

    // spotlight + occlusion + pause insight
    const spot = document.querySelector('#rb-spot');
    if (spot) { spot.value = 'spot'; spot.dispatchEvent(new Event('change', { bubbles: true })); await sleep(80); }
    play.click(); await sleep(500);
    const cur = document.querySelector('#doc-body .kb-current-block');
    const bar2 = document.querySelector('#reader-bar');
    if (cur) {
      const cr = cur.getBoundingClientRect(), br2 = bar2.getBoundingClientRect();
      const csm = getComputedStyle(cur).scrollMarginBottom;
      out.currentBlock = { top: Math.round(cr.top), bottom: Math.round(cr.bottom), barTop: Math.round(br2.top), occluded: cr.bottom > br2.top + 0.5, scrollMarginBottom: csm };
      if (!(parseFloat(csm) > 0)) out.errors.push('追光当前块缺 scroll-margin-bottom');
      if (out.currentBlock.occluded) out.errors.push('追光当前块被底部控制条遮挡');
    }
    const playTextAfterStart = play.textContent.trim();
    out.playTextAfterStart = playTextAfterStart;
    if (out.primaryTexts.play === playTextAfterStart && /朗读|暂停|继续/.test(playTextAfterStart)) {
      // still valid label
    }
    // try subjective pause -> pause insight if playing/paused state observable
    if (/暂停/.test(playTextAfterStart)) {
      play.click(); await sleep(350);
      const pi = document.querySelector('#pause-insight');
      if (pi && !pi.hidden) {
        check('pauseInsight', ['#pi-close', '#pi-continue', '#pi-close2', '.ktree a']);
        const pr2 = pi.getBoundingClientRect(), br3 = bar2.getBoundingClientRect();
        out.pauseInsight = { top: Math.round(pr2.top), bottom: Math.round(pr2.bottom), barTop: Math.round(br3.top), overlapsBar: pr2.bottom > br3.top + 0.5 };
        if (out.pauseInsight.overlapsBar) out.errors.push('暂停解读浮层覆盖底部控制条');
        if (out.overflow > 0.5) out.errors.push(`暂停解读浮层打开后水平溢出 ${out.overflow}px`);
      } else { out.notes.push('暂停后 pause-insight 未显示（可能无语音或已自动结束）'); }
    } else {
      out.notes.push('朗读未进入 playing 状态，跳过暂停解读实测: ' + playTextAfterStart);
    }
  } else if (mode === 'index') {
    check('indexCards', ['.level-card', '.catalog-list a', '.catalog-tools input']);
    checkGap('levelGrid', '.level-grid', 8);
    checkGap('catalogList', '.catalog-list', 8);
  } else if (mode === 'level') {
    check('levelLinks', ['.route-link', '.route-pager a', '.route-goals a']);
  }

  // final overflow re-check
  const finalOverflow = Math.max(document.documentElement.scrollWidth, document.body.scrollWidth) - innerWidth;
  out.finalOverflow = finalOverflow;
  if (finalOverflow > 0.5) out.errors.push(`测试结束后水平溢出 ${finalOverflow}px`);
  return out;
}

async function runViewport(browserPath, cdp, viewport, pageInfo, isMobile) {
  await cdp.send('Emulation.setDeviceMetricsOverride', {
    width: viewport.w, height: viewport.h, deviceScaleFactor: 1,
    mobile: isMobile, screenWidth: viewport.w, screenHeight: viewport.h
  });
  if (isMobile) await cdp.send('Emulation.setTouchEmulationEnabled', { enabled: true });
  const fileUrl = pathToFileURL(path.join(ROOT, pageInfo.rel)).href;
  await cdp.send('Page.navigate', { url: fileUrl });
  await waitReady(cdp);
  // clear localStorage and reload for deterministic defaults
  await evalValue(cdp, 'localStorage.clear()', false);
  await cdp.send('Page.reload');
  await waitReady(cdp);
  await sleep(350);

  const shot = path.join(OUTDIR, `${pageInfo.name}_${viewport.name}.png`);
  if (!NO_SHOTS) await screenshot(cdp, shot);

  const expr = `(${pageChecks.toString()})(${JSON.stringify(pageInfo.kind)})`;
  const res = await evalValue(cdp, expr);
  res.page = pageInfo.name; res.viewportName = viewport.name; res.screenshot = NO_SHOTS ? null : shot;
  if (!NO_SHOTS && pageInfo.kind === 'article' && isMobile) {
    await evalValue(cdp, `document.querySelector('#rb-more').click(); 'ok'`, false);
    await sleep(220);
    const shot2 = path.join(OUTDIR, `${pageInfo.name}_${viewport.name}_sheet.png`);
    await screenshot(cdp, shot2);
    res.screenshotSheet = shot2;
    await evalValue(cdp, `document.querySelector('#rb-more-close').click(); 'ok'`, false);
  }
  return res;
}

async function runDesktop(browserPath, cdp) {
  await cdp.send('Emulation.setDeviceMetricsOverride', { width: 1440, height: 900, deviceScaleFactor: 1, mobile: false, screenWidth: 1440, screenHeight: 900 });
  const fileUrl = pathToFileURL(path.join(ROOT, 'kb/F/F28.html')).href;
  await cdp.send('Page.navigate', { url: fileUrl });
  await waitReady(cdp);
  await evalValue(cdp, 'localStorage.clear()', false);
  await cdp.send('Page.reload');
  await waitReady(cdp);
  await sleep(300);
  const deskShot = path.join(OUTDIR, 'desktop-F28_1440x900.png');
  if (!NO_SHOTS) await screenshot(cdp, deskShot);
  const res = await evalValue(cdp, `(() => {
    const vis = (sel) => { const el = document.querySelector(sel); if (!el) return false; const cs = getComputedStyle(el), r = el.getBoundingClientRect(); return cs.display !== 'none' && cs.visibility !== 'hidden' && r.width > 1 && r.height > 1; };
    const overflow = Math.max(document.documentElement.scrollWidth, document.body.scrollWidth) - innerWidth;
    const bar = document.querySelector('#reader-bar').getBoundingClientRect();
    return {
      viewport: [innerWidth, innerHeight], overflow,
      sidebarVisible: vis('#sidebar'), searchVisible: vis('#search'), headerActionsVisible: vis('#header-actions'),
      menuHidden: !vis('#menu-btn'), rbMoreHidden: !vis('#rb-more'),
      searchToggleHidden: !vis('#search-toggle'), moreToggleHidden: !vis('#more-btn'),
      prevVisible: vis('#rb-prev'), playVisible: vis('#rb-play'), nextVisible: vis('#rb-next'),
      rateVisible: vis('#rb-rate'), modeVisible: vis('#rb-mode'), spotVisible: vis('#rb-spot'), dimVisible: vis('#rb-dim'),
      bgmVisible: vis('#rb-bgm'), moodVisible: vis('#rb-mood'), bgmVolVisible: vis('#rb-bgmvol'), bgmExportVisible: vis('#rb-bgm-export'), exitVisible: vis('#rb-exit'),
      barHeight: Math.round(bar.height * 10) / 10,
      layoutDisplay: getComputedStyle(document.querySelector('.layout')).display,
      sidebarPosition: getComputedStyle(document.querySelector('#sidebar')).position
    };
  })()`);
  res.errors = [];
  res.screenshot = NO_SHOTS ? null : deskShot;
  if (res.overflow > 0.5) res.errors.push('桌面端水平溢出 ' + res.overflow);
  ['sidebarVisible','searchVisible','headerActionsVisible','menuHidden','rbMoreHidden','searchToggleHidden','moreToggleHidden','prevVisible','playVisible','nextVisible','rateVisible','modeVisible','spotVisible','dimVisible','bgmVisible','moodVisible','bgmVolVisible','bgmExportVisible','exitVisible'].forEach((k) => { if (!res[k]) res.errors.push('桌面端回归: ' + k + ' = false'); });
  if (res.sidebarPosition !== 'static' && res.sidebarPosition !== 'sticky' && res.sidebarPosition !== 'relative') res.errors.push('桌面端侧栏应可见（当前 position=' + res.sidebarPosition + '）');
  if (res.barHeight > 120) res.errors.push('桌面端朗读条高度异常: ' + res.barHeight);
  return res;
}

(async () => {
  fs.mkdirSync(OUTDIR, { recursive: true });
  const browserPath = findBrowser();
  const port = await freePort();
  const profileDir = fs.mkdtempSync(path.join(os.tmpdir(), 'aicu-kb-mobile-prof-'));
  const child = spawn(browserPath, [
    '--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check',
    '--disable-background-networking', '--allow-file-access-from-files', '--hide-scrollbars',
    '--window-size=1440,900', `--remote-debugging-port=${port}`, `--user-data-dir=${profileDir}`, 'about:blank'
  ], { stdio: 'ignore' });
  let cdp;
  let exitCode = 0;
  try {
    cdp = await connectTarget(port);
    await cdp.send('Page.enable');
    await cdp.send('Runtime.enable');
    // 无头环境没有稳定 TTS：注入可控 speechSynthesis 桩，保证朗读/暂停/暂停解读层可确定性实测
    await cdp.send('Page.addScriptToEvaluateOnNewDocument', { source: `(function(){
      function FakeUtter(t){ this.text = t; this.onend = null; this.onerror = null; }
      var synth = {
        speaking: false, pending: false, paused: false,
        getVoices: function(){ return []; },
        speak: function(u){ synth.speaking = true; setTimeout(function(){ synth.speaking = false; if(u && typeof u.onend === 'function') u.onend(); }, 5000); },
        cancel: function(){ synth.speaking = false; },
        pause: function(){ synth.paused = true; },
        resume: function(){ synth.paused = false; }
      };
      try { Object.defineProperty(window, 'speechSynthesis', { value: synth, configurable: true }); } catch(e){ try { window.speechSynthesis = synth; } catch(e2){} }
      try { window.SpeechSynthesisUtterance = FakeUtter; } catch(e){}
    })();` });
    const pages = [
      { name: 'article-F28', rel: 'kb/F/F28.html', kind: 'article' },
      { name: 'index', rel: 'reader.html', kind: 'index' },
      { name: 'level-L0', rel: 'L0.html', kind: 'level' }
    ];
    const viewports = [{ name: '390x844', w: 390, h: 844 }, { name: '360x640', w: 360, h: 640 }];
    const report = { ok: true, engine: 'node-cdp', browser: browserPath, viewports: [], desktop: null, errors: [] };
    for (const vp of viewports) {
      const vr = { viewport: vp.name, pages: [] };
      for (const pg of pages) {
        const r = await runViewport(browserPath, cdp, vp, pg, true);
        vr.pages.push(r);
        if (r.errors.length) report.errors.push(`${vp.name} ${pg.name}: ` + r.errors.join(' | '));
        if (Math.abs(r.viewport[0] - vp.w) > 0.5 || Math.abs(r.viewport[1] - vp.h) > 0.5) report.errors.push(`${vp.name} ${pg.name}: 实际视口 ${r.viewport.join('x')} 与目标不符`);
      }
      report.viewports.push(vr);
    }
    report.desktop = await runDesktop(browserPath, cdp);
    if (report.desktop.errors.length) report.errors.push('desktop: ' + report.desktop.errors.join(' | '));
    report.ok = report.errors.length === 0;
    const reportPath = path.join(OUTDIR, 'report.json');
    fs.writeFileSync(reportPath, JSON.stringify(report, null, 2));
    console.log('OUTDIR=' + OUTDIR);
    for (const vp of report.viewports) {
      for (const pg of vp.pages) {
        const g = pg.groups; const counts = Object.keys(g).map((k) => `${k}:${g[k].length}`).join(' ');
        const minW = Math.min(...Object.values(g).flat().map((x) => x.w)); const minH = Math.min(...Object.values(g).flat().map((x) => x.h));
        console.log(`[${vp.viewport}] ${pg.page}: overflow=${pg.overflow}/${pg.finalOverflow}px controls=${Object.values(g).flat().length} min=${minW}x${minH}px headerH=${pg.headerHeight} errors=${pg.errors.length}`);
        if (pg.bar) console.log(`  bar: h=${pg.bar.h} play=${pg.bar.playW}x${pg.bar.playH} (half=${pg.bar.halfViewport}) next=${pg.bar.next.w}x${pg.bar.next.h} more=${pg.bar.more.w}x${pg.bar.more.h} | font=${pg.typography.bodyFontSize}/${pg.typography.lineHeight} | dim=${pg.dimDefault} | contrast=${JSON.stringify(pg.contrast)}`);
        if (pg.typography) console.log(`  text: ${pg.typography.bodyFontSize} lineHeight ${pg.typography.lineHeight} (ratio ${pg.typography.ratio}) | sheet=${pg.sheet ? pg.sheet.w + 'x' + pg.sheet.h : '-'} | pauseInsight=${pg.pauseInsight ? ('ok bottom=' + pg.pauseInsight.bottom + ' barTop=' + pg.pauseInsight.barTop) : (pg.notes && pg.notes.join(';') || '-')}`);
        if (pg.errors.length) console.log('  ERR ' + pg.errors.join(' | '));
        console.log(`  shot: ${pg.screenshot || '(no-shot)'}${pg.screenshotSheet ? ' ; ' + pg.screenshotSheet : ''}`);
      }
    }
    console.log(`[desktop 1440x900] overflow=${report.desktop.overflow} barH=${report.desktop.barHeight} errors=${report.desktop.errors.length} ${report.desktop.errors.join(' | ')} shot=${report.desktop.screenshot || '(no-shot)'}`);
    console.log(`REPORT=${reportPath}`);
    console.log(report.ok ? 'MOBILE CHECK OK' : 'MOBILE CHECK FAILED');
    if (!report.ok) exitCode = 1;
  } catch (e) {
    console.error('ERROR: ' + (e && e.stack || e));
    exitCode = 2;
  } finally {
    try { if (cdp) cdp.close(); } catch (e) {}
    try { child.kill(); } catch (e) {}
    await sleep(300);
    try { fs.rmSync(profileDir, { recursive: true, force: true }); } catch (e) {}
  }
  process.exit(exitCode);
})();
