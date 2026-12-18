#!/usr/bin/env node
/* 知识库静态阅读站结构自检：node knowledge/check_reader.js
 * 检查：kb-index 条数与文章静态页一一对应；每页 <article> 有正文、无 #kb-data 依赖；
 * title/meta description/canonical/JSON-LD 齐全；L0–L4 与所有站内相对链接可达。
 */
'use strict';
const fs = require('fs');
const path = require('path');

const ROOT = __dirname;
const errors = [];
const warns = [];
function err(msg) { errors.push(msg); }
function read(p) { return fs.readFileSync(p, 'utf8'); }
function exists(rel) { return fs.existsSync(path.join(ROOT, rel)); }
function checkMobileHtml(rel, html) {
  if (!/<meta name="viewport" content="width=device-width, initial-scale=1">/.test(html)) err(`缺 viewport meta: ${rel}`);
  for (const id of ['site-header', 'menu-btn', 'search-toggle', 'more-btn', 'search']) {
    if (html.indexOf(`id="${id}"`) < 0) err(`移动端顶栏缺 #${id}: ${rel}`);
  }
  for (const m of html.matchAll(/<(?:button|a)\b[^>]*>([\s\S]*?)<\/(?:button|a)>/g)) {
    if (m[1].includes('◐')) { err(`按钮/链接仍用不确定符号 ◐ 而非文字: ${rel}`); break; }
  }
  if (!html.includes('深浅色')) err(`缺明确主题文字“深浅色”: ${rel}`);
  if (!html.includes('@media(max-width:640px)')) err(`缺移动端适配断点 @media(max-width:640px): ${rel}`);
  if (!html.includes('--kb-dim:.35')) err(`暗场默认不透明度不是 0.35: ${rel}`);
  if (!html.includes('id="rb-scrim"')) err(`缺更多设置抽屉遮罩 #rb-scrim: ${rel}`);
}

const idx = JSON.parse(read(path.join(ROOT, 'kb-index.json')));
if (!Array.isArray(idx.articles)) { err('kb-index.json 缺 articles 数组'); process.exit(1); }
if (idx.count !== idx.articles.length || idx.article_count !== idx.articles.length) {
  err(`kb-index 计数不一致: count=${idx.count} article_count=${idx.article_count} len=${idx.articles.length}`);
}

// 1) 每篇文章页
// site_base：build_reader.py 设了 KB_SITE_BASE 时，kb-index 里的 url/md_url 是绝对地址；
// 先剥掉站点根，再按站内相对路径判定文件是否存在，否则带域名一上线自检就会全红。
const siteBase = String(idx.site_base || '').replace(/\/+$/, '');
const toRel = (u) => {
  let s = String(u || '');
  if (siteBase && s.startsWith(siteBase + '/')) s = s.slice(siteBase.length + 1);
  return s.replace(/^https?:\/\/[^/]+\//, '').replace(/^\.\//, '');
};

let totalHtmlBytes = 0, minArticle = 1e9, maxArticle = 0, maxPage = '';
for (const a of idx.articles) {
  const url = a.url || '';
  const rel = toRel(url);
  const mdRel = toRel(a.md_url);
  if (!exists(rel)) { err(`文章静态页缺失: ${rel}`); continue; }
  if (!exists(mdRel)) { err(`文章 .md 副本缺失: ${mdRel}`); }
  const html = read(path.join(ROOT, rel));
  const bytes = Buffer.byteLength(html, 'utf8');
  totalHtmlBytes += bytes;
  if (bytes < minArticle) minArticle = bytes;
  if (bytes > maxArticle) { maxArticle = bytes; maxPage = rel; }
  if (/<script[^>]*id=["']kb-data["']/.test(html)) err(`仍在依赖 #kb-data: ${rel}`);
  if (!/<article\b[^>]*id="article"[^>]*>[\s\S]*?<div class="body" id="doc-body">[\s\S]*?<\/article>/.test(html)) err(`article 结构缺失: ${rel}`);
  const m = html.match(/<div class="body" id="doc-body">([\s\S]*?)<\/div>\s*<footer class="doc-foot">/);
  if (!m || m[1].replace(/<[^>]+>/g, '').replace(/\s+/g, '').length < 100) err(`正文过短/缺失: ${rel}`);
  if (!/<title>[^<]+<\/title>/.test(html)) err(`缺 <title>: ${rel}`);
  if (!/<meta name="description" content="[^"]{10,}"/.test(html)) err(`缺 meta description: ${rel}`);
  if (!/<link rel="canonical" href="[^"]+"/.test(html)) err(`缺 canonical: ${rel}`);
  if (!/"@type":"Article"/.test(html)) err(`缺 JSON-LD Article: ${rel}`);
  for (const k of ['"headline"', '"timeRequired"', '"educationalLevel"', '"isPartOf"']) {
    if (html.indexOf(k) < 0) err(`JSON-LD 缺字段 ${k}: ${rel}`);
  }
  for (const id of ['btn-read', 'rb-prev', 'rb-play', 'rb-next', 'rb-rate', 'rb-mode', 'rb-spot', 'rb-dim', 'rb-exit', 'rb-bgm', 'rb-mood', 'rb-bgmvol', 'rb-bgm-export', 'rb-more', 'rb-secondary', 'rb-prev-mobile', 'rb-more-close', 'rb-sheet-status']) {
    if (html.indexOf(`id="${id}"`) < 0) err(`控制条缺按钮 #${id}: ${rel}`);
  }
  if (!/id="rb-dim"[^>]*value="0\.35"/.test(html)) err(`暗场不透明度默认值不是 0.35: ${rel}`);
  checkMobileHtml(rel, html);
  if (html.indexOf('id="pause-insight"') < 0) err(`缺暂停解读图层: ${rel}`);
  if (html.indexOf('class="skip-link"') < 0) err(`缺 skip link: ${rel}`);
  if (!/<nav\b[^>]*aria-label="知识库文章目录"/.test(html)) err(`缺侧栏 <nav>: ${rel}`);
}

// 2) 索引页 + 五张分级页
const pages = ['reader.html', 'L0.html', 'L1.html', 'L2.html', 'L3.html', 'L4.html'];
for (const rel of pages) {
  if (!exists(rel)) { err(`缺少页面: ${rel}`); continue; }
  const html = read(path.join(ROOT, rel));
  if (/<script[^>]*id=["']kb-data["']/.test(html)) err(`仍在依赖 #kb-data: ${rel}`);
  if (!/<title>[^<]+<\/title>/.test(html)) err(`缺 <title>: ${rel}`);
  if (!/<meta name="description" content="[^"]{10,}"/.test(html)) err(`缺 meta description: ${rel}`);
  if (!/<link rel="canonical" href="[^"]+"/.test(html)) err(`缺 canonical: ${rel}`);
  if (!/"@context":"https:\/\/schema.org"/.test(html)) err(`缺 JSON-LD: ${rel}`);
  if (rel !== 'reader.html' && !html.includes('class="route-list-list"')) err(`分级页缺路线表: ${rel}`);
  checkMobileHtml(rel, html);
  for (const l of ['L0', 'L1', 'L2', 'L3', 'L4']) {
    if (!html.includes(`${l}.html`)) err(`缺分级入口链接 ${l}: ${rel}`);
  }
}
for (const r of idx.routes || []) {
  const rel = `${r.id}.html`;
  if (!exists(rel)) { err(`路线页缺失: ${rel}`); continue; }
  const html = read(path.join(ROOT, rel));
  for (const it of r.items) {
    if (!html.includes(toRel(it.url))) err(`${rel} 缺路线条目链接: ${it.url}`);
  }
}

// 3) 机器入口
for (const f of ['kb-index.json', 'llms.txt', 'sitemap.xml']) {
  if (!exists(f)) err(`缺机器入口: ${f}`);
}
const llms = read(path.join(ROOT, 'llms.txt'));
if (!llms.startsWith('# ')) err('llms.txt 缺一级标题');
const sitemap = read(path.join(ROOT, 'sitemap.xml'));
const smCount = (sitemap.match(/<url>/g) || []).length;
if (smCount !== idx.articles.length + 6) err(`sitemap URL 数 ${smCount} != 文章数+6(${idx.articles.length + 6})`);

// 4) 全站相对链接/图片可达（跳过 http/mailto/#/javascript）
function checkLinks(rel, rawHtml) {
  // 去掉脚本/样式/外链标签（<link> 含 canonical 与 alternate，不是站内导航）
  const html = rawHtml
    .replace(/<script\b[\s\S]*?<\/script>/gi, '')
    .replace(/<style\b[\s\S]*?<\/style>/gi, '')
    .replace(/<link\b[^>]*>/gi, '');
  const re = /(?:href|src)="([^"]+)"/g;
  let m;
  const base = path.posix.dirname(rel);
  while ((m = re.exec(html))) {
    let href = m[1];
    if (!href || /^(https?:|mailto:|#|data:|javascript:)/.test(href)) continue;
    if (href.indexOf("' +") >= 0 || href.indexOf('%s') >= 0) continue;
    href = decodeURIComponent(href.split('#')[0]);
    if (!href) continue;
    const target = path.posix.normalize(path.posix.join(base, href));
    if (!exists(target)) {
      warns.push(`${rel} -> ${href} (解析为 ${target} 不存在)`);
    }
  }
}
for (const rel of pages) checkLinks(rel, read(path.join(ROOT, rel)));
for (const a of idx.articles) {
  const rel = toRel(a.url);
  if (exists(rel)) checkLinks(rel, read(path.join(ROOT, rel)));
}

console.log(`文章页: ${idx.articles.length} 篇；静态页合计: ${idx.articles.length + 6}；sitemap URL: ${smCount}`);
console.log(`文章页大小: 最小 ${(minArticle / 1024).toFixed(1)} KB / 最大 ${(maxArticle / 1024).toFixed(1)} KB (${maxPage})`);
console.log(`kb-index: count=${idx.count}`);
if (warns.length) {
  console.log(`站内链接告警 ${warns.length} 条：`);
  for (const w of warns.slice(0, 30)) console.log('  [WARN] ' + w);
}
if (errors.length) {
  console.log(`FAIL：${errors.length} 个错误`);
  for (const e of errors.slice(0, 40)) console.log('  [ERR] ' + e);
  process.exit(1);
}
console.log(`OK：结构自检通过（0 错误，${warns.length} 条链接告警）`);