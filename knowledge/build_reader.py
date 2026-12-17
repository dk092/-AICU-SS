#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把 knowledge/ 下的 Markdown 预渲染为静态可抓取的多页阅读站 + 单文件索引页。

用法：
    cd knowledge && python build_reader.py

依赖：markdown（pip install markdown）。生成物不依赖网络与任何 JS 库。

产物（均为生成物，已写进仓库根 .gitignore，不入库）：
    reader.html            索引页（分级入口卡片 + 全量目录 + 本地筛选）
    L0.html … L4.html      五个分级阅读路线页（必读顺序 / 读完能回答什么 / 徽章 / 进度）
    kb/<字母>/<slug>.html  每篇教案独立静态页（正文预渲染，可被抓取/读屏/朗读）
    kb/<字母>/<slug>.md    每篇对应 Markdown 原文副本
    kb-index.json          机器可读索引（条目=生成的静态文章页数）
    llms.txt               LLM 抓取入口（分级路线 + 分区文章 .md 链接）
    sitemap.xml            全站页面清单

可选环境变量：
    KB_SITE_BASE=https://...  写进 canonical / sitemap / JSON-LD 的站点根 URL；
                              不设置时以相对路径输出（本地 file:// 也能用）。

改了任何 knowledge/**/*.md、_reader_template.html 或脚本后，用同样命令重建。
"""

import datetime
import html as html_mod
import json
import os
import posixpath
import re
import shutil
import sys
import urllib.parse

try:
    from markdown import Markdown
except ImportError:
    sys.exit("缺少依赖：请先执行 python -m pip install markdown")

ROOT = os.path.dirname(os.path.abspath(__file__))
TEMPLATE = os.path.join(ROOT, "_reader_template.html")
OUT = os.path.join(ROOT, "reader.html")
KB_DIR = os.path.join(ROOT, "kb")
INDEX_JSON = os.path.join(ROOT, "kb-index.json")
LLMS_TXT = os.path.join(ROOT, "llms.txt")
SITEMAP = os.path.join(ROOT, "sitemap.xml")
SITE_BASE = os.environ.get("KB_SITE_BASE", "").strip().rstrip("/")
TODAY = datetime.date.today().isoformat()
GEN_AT = datetime.datetime.now().isoformat(timespec="seconds")

CATEGORY_ORDER = {
    "A-数理基础": 1,
    "B-电子工程": 2,
    "C-神经科学": 3,
    "D-控制理论与系统": 4,
    "E-案例与实测数据": 5,
    "F-愿景与方法论": 6,
    "G-行业参考与竞品地图": 7,
    "H-架构与组织": 8,
    "I-项目专题": 9,
    "J-非遗剁面": 10,
    "K-游戏化": 11,
}

META_KEYS = {
    "学科": "discipline",
    "仓库/模块": "repo_module",
    "项目锚点": "anchors",
    "AICU-SS 锚点": "anchors",
    "先修": "prereq",
    "建议课时": "duration",
}

# ---------------------------------------------------------------------------
# 分级阅读路线（L0–L4）——显式课程表；文章级别徽章还可用 LEVEL_OVERRIDES 覆盖，
# 其余按分区默认规则推定。
# ---------------------------------------------------------------------------
LEVEL_ORDER = ["L0", "L1", "L2", "L3", "L4"]

ROUTES = [
    {
        "id": "L0", "name": "路人", "audience": "第一次听说 AICU-SS 的读者",
        "intro": "不要求任何代码基础。读完这一条线，你能用大白话说清 AICU-SS 想做什么、"
                 "“三层截断”是什么、以及为什么不让上层 AI 直接回写底层记录。",
        "can_answer": [
            "AICU-SS 想解决什么问题？它的三条物理红线是什么？",
            "物理层→判决层→认知层的三层截断各截掉了什么？",
            "为什么“原始采样到采信链”必须分开记账？",
        ],
        "items": [
            ("A:A01", "用一个 RC 充电电路理解“积分 + 阈值”的物理原型"),
            ("B:B01", "施密特滞回：判决阈值在硬件里的最小实现"),
            ("C:C01", "LIF 生物原型：阈值为什么不是拍脑袋定的"),
            ("D:D05", "事件驱动与 Spike：连续量在哪一刻被截成事件"),
            ("F:F01", "架构全貌：AI 具身愿景与路线"),
            ("F:F08", "三条物理红线：上层为什么不能回写底层"),
            ("F:F20", "把采样→判决→采信链完整串起来读一遍"),
        ],
    },
    {
        "id": "L1", "name": "使用者伙伴", "audience": "参与需求、场景与项目协作的伙伴",
        "intro": "不写固件也能参与。这条线覆盖产品边界、需求主体、采信与硬件不可让渡项，"
                 "让你判断一个需求该落在哪一层、哪些东西不能交给软件。",
        "can_answer": [
            "一个需求应该由谁提出、谁裁量、谁承担后果？",
            "哪些硬件能力属于“不可让渡项”？",
            "证据型产品如何形成三方采信链？",
            "前端交付和 AI 协作有哪些可复用的边界约定？",
        ],
        "items": [
            ("F:F01", "先看全貌：为什么做 AICU-SS"),
            ("F:F08", "三条物理红线：边界从哪来"),
            ("F:F16", "需求主体的三分法与硬件不可让渡项"),
            ("F:F18", "证据型产品的三方采信链与年检"),
            ("G:G04", "院前急救响应体系与资金通道：外部制度地图"),
            ("G:G08", "低速无人载具的开源栈与自研清单"),
            ("H:H02", "五仓分层与组织架构：仓库怎么分工"),
            ("H:H33", "专注力即观测维度的收窄：场景约束如何变成架构"),
            ("H:H35", "抄结构不抄宽松：前端起手模板的五层边界"),
        ],
    },
    {
        "id": "L2", "name": "开发者", "audience": "写代码、改固件、接总线的开发者",
        "intro": "这条线是动手开发的必读底子：物理原型、事件与协议、总线三张表、"
                 "端口抽象、规约链和测试纪律。读完能直接进任一子仓改代码。",
        "can_answer": [
            "一个传感器事件从采样到进总线要过哪几道契约？",
            "为什么 mock 固件不等于 mock 业务？",
            "测试输出为什么不能另写推演逻辑（活印章原则）？",
            "总线协议枚举、端口抽象与执行器合流怎么配合？",
        ],
        "items": [
            ("A:A01", "RC 与时间常数：所有积分判据的根"),
            ("B:B01", "施密特滞回：输入整形与阈值判决"),
            ("D:D05", "事件驱动仿真与 Spike"),
            ("D:D16", "协议级模拟器：mock 固件不是 mock 业务"),
            ("F:F21", "物理事实就地封印机制：先记账再加权"),
            ("F:F25", "活印章原则：测试输出不得另写推演逻辑"),
            ("H:H18", "AICU 总线三张表与协议枚举"),
            ("H:H19", "传输端口抽象与 send-recv 契约"),
            ("H:H20", "规约链三向闭环设计"),
            ("H:H35", "五层边界与配置表驱动的前端起手模板"),
            ("E:E11", "ESP32-C6 IO 物理事实与硬件规划"),
            ("I:TM-WIT01", "本地优先与端侧见证链（番茄灯专题）"),
        ],
    },
    {
        "id": "L3", "name": "维护者", "audience": "负责回归、发布、台账与故障排查的维护者",
        "intro": "这条线关注“系统坏了怎么查、版本怎么守、状态怎么续”。覆盖配置快照、"
                 "断连续跑、两套账、错误通道、静态校验与测试自证，是长期维护的检查表来源。",
        "can_answer": [
            "断线重连后靠什么对账？哪些状态必须永久存？",
            "配置快照、基线绑定与漂移门禁如何防止假一致？",
            "错误通道为什么必须双向？",
            "跨仓抄本、KAT 向量与静态校验如何自证？",
        ],
        "items": [
            ("H:H14", "配置快照与基线绑定"),
            ("H:H23", "执行不等于请求：断连续跑与重连对账"),
            ("H:H24", "原始数据层与档案分层：两套账与满载留痕"),
            ("H:H30", "错误通道为什么必须双向"),
            ("H:H32", "先记账后发送的两个缺口：自锁与洪峰"),
            ("E:E12", "L2-L3 静态校验器设计规范"),
            ("E:E13", "面包板的验证边界与三个验收实验"),
            ("I:FW-VENDOR01-", "母版抄本与漂移门禁（跨仓同步纪律）"),
            ("I:CN-SEC02", "哈希链锚点与防篡改日志"),
            ("I:SD-CERT01", "认证判据与测量不确定度"),
            ("I:WD-HASH01", "SHA-256 与链式哈希（watchdog 维护必读）"),
        ],
    },
    {
        "id": "L4", "name": "架构审阅", "audience": "做架构评审、拍板边界与组织级决策的人",
        "intro": "这条线不教具体接口，而是提供审阅架构时的判断框架：冻结什么、"
                 "哪些必须不动、分级为什么不是一个维度、一份状态如何多个呈现。",
        "can_answer": [
            "哪些东西必须不动，哪些可以一直加（可扩展性的边界）？",
            "为什么分级不是一个维度，抽象只该放在交界处？",
            "一份状态为什么不该靠迁移来接续？位置如何决定通断？",
            "公版与专属如何蜕皮分离？同量纲异源为何必须在入口解耦？",
        ],
        "items": [
            ("F:F01", "愿景与路线：先对齐要做什么"),
            ("F:F08", "三条物理红线"),
            ("F:F26", "公版与专属的蜕皮模型"),
            ("F:F27", "渠道维度解耦：同量纲异源的统一事件入口"),
            ("F:F28", "追光朗读与混合语音打断：无障碍阅读器的行业做法与取值"),
            ("H:H02", "五仓分层与组织架构"),
            ("H:H24", "原始数据层与档案分层"),
            ("H:H25", "监护类数据的三个主体分离"),
            ("H:H28", "可扩展性的边界：什么必须不动什么可以一直加"),
            ("H:H29", "从异常清单反推系统边界"),
            ("H:H31", "分级不是一个维度：抽象只该放在交界处"),
            ("H:H33", "专注力即观测维度的收窄"),
            ("H:H34", "无极与吸附是同一张表"),
            ("H:H26", "一份状态多个呈现：接续不该靠迁移"),
            ("H:H27", "位置决定通断：双控的目标状态语义"),
        ],
    },
]

# 文章级别默认推定（按分区字母），再并上课程表里出现的路线级别。
DEFAULT_LEVELS = {
    "A": ["L2"], "B": ["L2"], "C": ["L2"], "D": ["L2"], "E": ["L3"],
    "F": ["L0", "L4"], "G": ["L1", "L4"], "H": ["L2", "L3", "L4"],
    "I": ["L2", "L3"], "J": ["L0", "L1"], "K": ["L0", "L1"],
}
# 拿不准的个别文章用覆盖表钉死（key 为 "分区字母:编号"）。
LEVEL_OVERRIDES = {
    "F:F05": ["L0", "L2"],   # 学科交叉攀登路线：新人 + 开发者
    "F:F17": ["L1", "L4"],   # 单人全栈 AI 分工：伙伴 + 架构审阅
    "H:H35": ["L2"],         # 前端起手模板明确面向开发者
}


def relpath(path):
    return os.path.relpath(path, ROOT).replace(os.sep, "/")


def read_text(path):
    with open(path, "r", encoding="utf-8") as f:
        return f.read()


def collect_files():
    files = []
    for dirpath, dirnames, filenames in os.walk(ROOT):
        dirnames[:] = sorted(d for d in dirnames if not d.startswith(".") and d != "__pycache__" and d != "kb")
        for name in sorted(filenames):
            if not name.endswith(".md"):
                continue
            if name.startswith("_"):
                continue
            # 根 README 是目录导航，不是知识文章；它的链接指向 doc/，放进阅读器会断链
            if dirpath == ROOT and name.lower() == "readme.md":
                continue
            files.append(os.path.join(dirpath, name))
    return files


def parse_identity(path):
    """返回 (category, group, code, topic)。"""
    rel = relpath(path)
    parts = rel.split("/")
    stem = os.path.splitext(parts[-1])[0]
    category = parts[0] if len(parts) > 1 else "总览"
    group = category
    if category == "I-项目专题" and len(parts) > 2:
        repo_dir = parts[1]
        if "-" in repo_dir:
            code, name = repo_dir.split("-", 1)
            group = "%s（%s）" % (name, code)
        else:
            group = repo_dir

    if stem.upper() == "README":
        return category, group, "HOME", "知识体系总入口"

    m = re.match(r"^([A-K]\d{2})-(.+)$", stem)
    if m:
        return category, group, m.group(1), m.group(2)

    m = re.match(r"^([A-Z]{2})-([A-Z]{2,4}\d{2})-(.+)$", stem)
    if m:
        return category, group, m.group(1) + "-" + m.group(2), m.group(3)

    return category, group, stem[:12], stem


def parse_meta(text):
    meta = {}
    for line in text.splitlines()[:24]:
        line = line.strip()
        m = re.match(r"^\*\*(.+?)\*\*[：:]\s*(.+)$", line)
        if not m:
            continue
        key = META_KEYS.get(m.group(1).strip())
        if key:
            meta[key] = m.group(2).strip()
    rm = meta.get("repo_module", "")
    m = re.search(r"`([^`]+)`\s*/\s*`([^`]+)`", rm)
    if m:
        meta["repo"], meta["module"] = m.group(1), m.group(2)
    else:
        meta["repo"], meta["module"] = "", ""
    return meta


def extract_title(text, fallback):
    for line in text.splitlines():
        if line.startswith("# "):
            return line[2:].strip()
    return fallback


META_LINE = re.compile(r"^\*\*(学科|仓库/模块|项目锚点|AICU-SS 锚点|先修|建议课时)\*\*[：:]")


def strip_meta_lines(text):
    """头部元信息已由页面单独展示，正文里不再重复。"""
    out = []
    for line in text.splitlines():
        if META_LINE.match(line.strip()):
            continue
        out.append(line)
    return "\n".join(out)


def add_heading_ids(body):
    toc = []
    counter = [0]

    def repl(m):
        level = int(m.group(1))
        inner = m.group(2)
        counter[0] += 1
        hid = "h%d" % counter[0]
        text = re.sub(r"<[^>]+>", "", inner)
        text = html_mod.unescape(text).strip()
        if level in (2, 3) and text:
            toc.append({"id": hid, "level": level, "text": text})
        return '<h%d id="%s">%s</h%d>' % (level, hid, inner, level)

    body = re.sub(r"<h([1-6])(?:\s+id=\"[^\"]*\")?>(.*?)</h\1>", repl, body, flags=re.S)
    return body, toc


def wrap_tables(body):
    body = re.sub(r"<table>", '<div class="table-wrap"><table>', body)
    body = body.replace("</table>", "</table></div>")
    return body


def plain_text(body):
    text = re.sub(r"<(script|style)[^>]*>.*?</\1>", " ", body, flags=re.S | re.I)
    text = re.sub(r"<[^>]+>", " ", text)
    text = html_mod.unescape(text)
    return re.sub(r"\s+", " ", text).strip()


EN_TAG_RE = re.compile(r"(<[^>]+>)")
EN_WORD_RE = re.compile(
    r"(?<![A-Za-z0-9&])([A-Za-z][A-Za-z0-9]*(?:[-'][A-Za-z0-9]+)*(?:\s+[A-Za-z][A-Za-z0-9]*)*)(?![A-Za-z0-9;])"
)
EN_SKIP_TAGS = {"pre", "code", "script", "style", "kbd", "samp", "var"}


def wrap_english_terms(html):
    """把正文文本节点里的英文术语包成 <span lang=\"en\">；跳过代码/预格式化块。"""
    parts = EN_TAG_RE.split(html)
    out = []
    skip = 0
    for part in parts:
        if not part:
            continue
        if part.startswith("<"):
            m = re.match(r"</?\s*([a-zA-Z0-9]+)", part)
            tag = m.group(1).lower() if m else ""
            if tag in EN_SKIP_TAGS:
                if part.startswith("</"):
                    skip = max(0, skip - 1)
                elif not part.endswith("/>"):
                    skip += 1
            out.append(part)
            continue
        if skip:
            out.append(part)
            continue
        # 保护 HTML 实体不被拆坏
        pieces = re.split(r"(&[a-zA-Z#0-9]+;)", part)
        for piece in pieces:
            if not piece:
                continue
            if piece.startswith("&") and piece.endswith(";"):
                out.append(piece)
            else:
                out.append(EN_WORD_RE.sub(
                    lambda m: '<span lang="en" class="html-lang">%s</span>' % m.group(1), piece))
    return "".join(out)


def rewrite_links(body, article_rel, rel_to_page, rel_to_md, current_page_rel):
    """把指向知识库内其它 .md 的链接改成相对静态页的路径。"""
    article_dir = posixpath.dirname(article_rel)
    cur_dir = posixpath.dirname(current_page_rel)

    def repl(m):
        href = m.group(1)
        if href.startswith(("http://", "https://", "mailto:", "#", "data:")):
            return m.group(0)
        raw = href.split("#", 1)[0]
        frag = href.split("#", 1)[1] if "#" in href else ""
        if raw.lower().endswith(".md"):
            target = posixpath.normpath(posixpath.join(article_dir, urllib.parse.unquote(raw)))
            if target in rel_to_page:
                new_href = posixpath.relpath(rel_to_page[target], cur_dir)
                if frag:
                    new_href += "#" + frag
                return 'href="%s"' % html_mod.escape(new_href)
            if target in rel_to_md:
                new_href = posixpath.relpath(rel_to_md[target], cur_dir)
                return 'href="%s"' % html_mod.escape(new_href)
        return m.group(0)

    return re.sub(r'href="([^"]+)"', repl, body)


def make_slug(article_id, code, rel, used):
    c = (code or "").strip()
    if c.upper() == "HOME" or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]*", c):
        parts = rel[:-3].split("/")
        tail = parts[1:] if len(parts) > 1 else parts
        bits = []
        for p in tail:
            q = re.sub(r"[^A-Za-z0-9_-]+", "-", p).strip("-")
            if q:
                bits.append(q)
        base = "-".join(bits) or "index"
        base = base[:60].strip("-") or "index"
    else:
        base = re.sub(r"[^A-Za-z0-9_-]+", "-", c).strip("-")[:60] or "index"
    slug = base
    n = 2
    while slug in used:
        slug = "%s-%d" % (base, n)
        n += 1
    used.add(slug)
    return slug


def canonical(rel):
    rel = rel.replace(os.sep, "/")
    if SITE_BASE:
        return SITE_BASE + "/" + urllib.parse.quote(rel, safe="/-._~")
    return rel


def canonical_raw(rel):
    if SITE_BASE:
        return SITE_BASE + "/" + rel
    return rel


def json_for_script(obj):
    s = json.dumps(obj, ensure_ascii=False, separators=(",", ":"))
    return s.replace("</", "<\\/")


def esc(s):
    return html_mod.escape(str(s if s is not None else ""), quote=True)


def description_of(summary, fallback=""):
    s = re.sub(r"\s+", " ", summary or fallback).strip()
    if len(s) > 130:
        s = s[:129] + "…"
    return s or "AICU-SS 知识库文章"


def load_articles():
    files = collect_files()
    rel_to_page = {}
    rel_to_md = {}
    used_slugs = {}
    raw = []
    for path in files:
        rel = relpath(path)
        category, group, code, topic = parse_identity(path)
        article_id = rel[:-3] if rel.endswith(".md") else rel
        if os.path.basename(path).upper() == "README.MD":
            article_id = "README" if rel == "README.md" else rel[:-3]
        letter = category[0] if category and category[0] in "ABCDEFGHIJK" else "X"
        slug = make_slug(article_id, code, rel, used_slugs.setdefault(letter, set()))
        page_rel = "kb/%s/%s.html" % (letter, slug)
        md_rel = "kb/%s/%s.md" % (letter, slug)
        rel_to_page[rel] = page_rel
        rel_to_md[rel] = md_rel
        raw.append({
            "path": path, "rel": rel, "id": article_id, "category": category,
            "letter": letter, "group": group, "code": code, "topic": topic,
            "slug": slug, "page_rel": page_rel, "md_rel": md_rel,
        })
    return raw, rel_to_page, rel_to_md


def build_articles():
    raw, rel_to_page, rel_to_md = load_articles()
    # 课程表与覆盖表
    route_levels = {}
    route_items_by_key = {}
    for route in ROUTES:
        for key, why in route["items"]:
            route_levels.setdefault(key, set()).add(route["id"])
            route_items_by_key.setdefault(key, []).append((route["id"], why))

    articles = []
    for item in raw:
        path = item["path"]
        text = read_text(path)
        meta = parse_meta(text)
        title = extract_title(text, item["topic"])
        body_md = strip_meta_lines(text)
        md = Markdown(extensions=["extra", "toc", "sane_lists"], output_format="html5")
        body = md.convert(body_md)
        body = re.sub(r"^\s*<h1[^>]*>.*?</h1>\s*", "", body, count=1, flags=re.S)
        body, toc = add_heading_ids(body)
        body = wrap_tables(body)
        body = rewrite_links(body, item["rel"], rel_to_page, rel_to_md, item["page_rel"])
        body = wrap_english_terms(body)
        plain = plain_text(body)
        reading_min = max(1, round(len(plain) / 420))
        meta_duration = meta.get("duration", "")
        m = re.search(r"(\d+)", meta_duration)
        if m:
            reading_min = int(m.group(1))
        key = "%s:%s" % (item["letter"], item["code"])
        if key in LEVEL_OVERRIDES:
            levels = list(LEVEL_OVERRIDES[key])
        else:
            levels = list(DEFAULT_LEVELS.get(item["letter"], ["L2"]))
            for lv in route_levels.get(key, set()):
                if lv not in levels:
                    levels.append(lv)
            levels = [lv for lv in LEVEL_ORDER if lv in levels]
        short_title = item["topic"] if len(item["topic"]) <= 24 else item["topic"][:23] + "…"
        articles.append({
            "id": item["id"],
            "key": key,
            "path": item["rel"],
            "letter": item["letter"],
            "slug": item["slug"],
            "page_rel": item["page_rel"],
            "md_rel": item["md_rel"],
            "category": item["category"],
            "group": item["group"],
            "code": item["code"],
            "title": title,
            "short_title": short_title,
            "topic": item["topic"],
            "meta": meta,
            "toc": toc,
            "html": body,
            "plain": plain,
            "chars": len(plain),
            "reading_min": reading_min,
            "duration": meta_duration or ("%d 分钟" % reading_min),
            "levels": levels,
            "summary": description_of(plain[:260], title),
            "order": (CATEGORY_ORDER.get(item["category"], 99), item["group"], item["code"], title),
        })
    articles.sort(key=lambda a: a["order"])
    for a in articles:
        a.pop("order", None)
    # 解析路线（跳过不存在的文章 key，并在 stderr 提示）
    by_key = {}
    for a in articles:
        by_key.setdefault(a["key"], a)
    by_page = {a["page_rel"]: a for a in articles}
    for route in ROUTES:
        resolved = []
        for key, why in route["items"]:
            a = by_key.get(key)
            if not a:
                sys.stderr.write("WARN: route %s item %s not found, skipped\n" % (route["id"], key))
                continue
            resolved.append((a, why))
        route["resolved"] = resolved
    return articles, by_page


# ---------------------------------------------------------------------------
# HTML fragments
# ---------------------------------------------------------------------------
def build_level_links(root, current_level=None):
    out = []
    for r in ROUTES:
        cur = ' aria-current="page"' if current_level == r["id"] else ""
        out.append('<a href="%s%s.html"%s>%s %s</a>' % (root, r["id"], cur, r["id"], esc(r["name"])))
    return "".join(out)


def build_header_actions(root, kind):
    theme = ('<button class="btn ghost theme-btn" id="btn-theme" type="button" aria-label="切换深浅色主题" title="切换深浅色">深浅色</button>')
    if kind == "article":
        return (
            '<button class="btn" id="btn-ann" type="button" aria-label="打开批注面板">批注<span class="badge" id="ann-count">0</span></button>'
            '<button class="btn" id="btn-export" type="button" aria-label="导出批注 JSON">导出 JSON</button>'
            '<button class="btn ghost" id="btn-import" type="button" aria-label="导入批注 JSON">导入</button>'
            + theme +
            '<input type="file" id="file-import" accept="application/json,.json" hidden>'
        )
    return theme


def build_sidebar(articles, root, current_id=None):
    groups = {}
    order = []
    for a in articles:
        key = a["group"] or a["category"]
        if key not in groups:
            groups[key] = []
            order.append(key)
        groups[key].append(a)
    html = ['<nav class="sidebar-nav" aria-label="知识库文章目录">']
    for key in order:
        lst = groups[key]
        html.append('<details open><summary>%s <span style="opacity:.6">(%d)</span></summary><ul>' % (esc(key), len(lst)))
        for a in lst:
            href = root + a["page_rel"]
            cur = ' aria-current="page"' if current_id == a["id"] else ""
            html.append(
                '<li><a class="item" data-id="%s" data-code="%s" data-title="%s" href="%s"%s>'
                '<span class="code">%s</span>%s<span class="dot" aria-hidden="true"></span></a></li>'
                % (esc(a["id"]), esc(a["code"]), esc(a["title"]), esc(href), cur,
                   esc(a["code"]), esc(a["short_title"]))
            )
        html.append("</ul></details>")
    html.append("</nav>")
    return "".join(html)


def build_toc_aside(toc):
    if not toc:
        return ""
    links = []
    for h in toc:
        cls = "h%d" % h["level"]
        links.append('<li><a class="%s" href="#%s">%s</a></li>' % (cls, h["id"], esc(h["text"])))
    return ('<aside class="toc"><nav aria-label="本文目录"><div class="toc-title">本文目录</div>'
            '<ul>%s</ul></nav></aside>' % "".join(links))


def level_chips(levels):
    return "".join('<span class="chip lv">%s</span>' % esc(lv) for lv in levels)


def build_reader_bar():
    rate_opts = "".join('<option value="%.1f">%.1f×</option>' % (r, r) for r in (0.8, 1.0, 1.2, 1.4, 1.6))
    return (
        '<aside id="reader-bar" class="reader-bar" role="region" aria-label="朗读控制">'
        '<div class="rb-row">'
        '<button id="rb-prev" class="btn" type="button" aria-label="上一块" title="上一块 (←)">⏮ 上一块</button>'
        '<button id="rb-play" class="btn primary" type="button" aria-label="开始朗读" title="播放/暂停 (空格)">▶ 朗读</button>'
        '<button id="rb-next" class="btn" type="button" aria-label="下一块" title="下一块 (→)">⏭ 下一块</button>'
        '<span id="rb-progress" class="rb-prog" aria-hidden="true">0 / 0</span>'
        '<button id="rb-more" class="btn rb-more" type="button" aria-controls="rb-secondary" aria-expanded="false" aria-label="展开更多朗读设置">更多 ▾</button>'
        '<div id="rb-secondary" class="rb-secondary">'
        '<div class="rb-sheet-head"><b>朗读与配乐设置</b>'
        '<button id="rb-more-close" class="btn ghost" type="button" aria-label="收起更多朗读设置">收起</button></div>'
        '<button id="rb-prev-mobile" class="btn" type="button" aria-label="上一块">⏮ 上一块</button>'
        '<label class="rb-field" for="rb-rate"><span>语速</span>'
        '<select id="rb-rate" aria-label="语速">%s</select></label>'
        '<label class="rb-field" for="rb-mode"><span>朗读模式</span>'
        '<select id="rb-mode" aria-label="朗读模式">'
        '<option value="auto">自动连播·整节连读</option><option value="manual">手动领读</option></select></label>'
        '<label class="rb-field" for="rb-spot"><span>追光档位</span>'
        '<select id="rb-spot" aria-label="追光模式">'
        '<option value="off">关</option><option value="dim">暗场</option><option value="spot">追光</option></select></label>'
        '<label class="rb-field" for="rb-dim"><span>暗场不透明度</span>'
        '<input id="rb-dim" type="range" min="0.1" max="0.6" step="0.05" value="0.35" aria-label="暗场不透明度"></label>'
        '<button id="rb-bgm" class="btn" type="button" aria-label="开关背景音乐" aria-pressed="false" title="背景音乐：内置 MIDI 式指令本地合成，无外部素材">🎵 配乐 关</button>'
        '<label class="rb-field" for="rb-mood"><span>配乐情绪</span>'
        '<select id="rb-mood" aria-label="背景音乐情绪">'
        '<option value="calm">沉静</option><option value="focus">专注</option><option value="warm">温和</option></select></label>'
        '<label class="rb-field" for="rb-bgmvol"><span>配乐音量</span>'
        '<input id="rb-bgmvol" type="range" min="0" max="0.5" step="0.02" value="0.18" aria-label="背景音乐音量"></label>'
        '<button id="rb-bgm-export" class="btn" type="button" aria-label="导出背景音乐 MIDI 文件" title="导出当前情绪的 .mid 文件，可在本地播放器/DAW 调用">导出 MIDI</button>'
        '<button id="rb-voice" class="btn rb-voice" type="button" aria-label="开关语音打断" aria-pressed="false" hidden>🎙 语音 关</button>'
        '<button id="rb-exit" class="btn" type="button" aria-label="退出朗读" title="退出朗读 (Esc)">退出朗读</button>'
        '<p class="rb-sheet-status" id="rb-sheet-status" aria-live="polite"></p>'
        '</div>'
        '<span class="shortcut-help">空格 播放/暂停 · ←/→ 上下块 · Esc 退出 · 追光模式下暂停浮出知识点层级 · 配乐为本地合成（可导出 MIDI）</span>'
        '</div>'
        '<p class="rb-status" id="rb-status" aria-live="off">就绪</p>'
        '</aside>' % rate_opts
    )


def render_page(template, *, title, desc, canonical_url, ogtype, alternates, jsonld,
                kind, root, level_links, header_actions, layout_class, sidebar, main, toc,
                reader_bar, page_data):
    out = template
    repl = {
        "{{TITLE}}": esc(title),
        "{{DESC}}": esc(desc),
        "{{CANONICAL}}": esc(canonical_url),
        "{{OGTYPE}}": esc(ogtype),
        "{{ALTERNATES}}": alternates,
        "{{JSONLD}}": jsonld,
        "{{PAGE_KIND}}": esc(kind),
        "{{ROOT}}": esc(root),
        "{{LEVEL_LINKS}}": level_links,
        "{{HEADER_ACTIONS}}": header_actions,
        "{{LAYOUT_CLASS}}": layout_class,
        "{{SIDEBAR}}": sidebar,
        "{{MAIN}}": main,
        "{{TOC}}": toc,
        "{{READER_BAR}}": reader_bar,
        "{{PAGE_DATA}}": page_data,
    }
    for k, v in repl.items():
        out = out.replace(k, v)
    return out


def write_file(rel, text):
    path = os.path.join(ROOT, rel.replace("/", os.sep))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    return path


# ---------------------------------------------------------------------------
# Page builders
# ---------------------------------------------------------------------------
def build_article_page(template, a, articles, by_page):
    idx = articles.index(a)
    prev_a = articles[idx - 1] if idx > 0 else None
    next_a = articles[idx + 1] if idx + 1 < len(articles) else None
    root = "../../"
    page_rel = a["page_rel"]
    title_full = a["title"] + " — AICU-SS 知识库"
    desc = description_of(a["summary"], a["title"])
    canon = canonical(page_rel)
    md_name = a["slug"] + ".md"
    alternates = '<link rel="alternate" type="text/markdown" href="%s">\n' % esc(md_name)
    jsonld = json_for_script({
        "@context": "https://schema.org",
        "@type": "Article",
        "headline": a["title"],
        "description": desc,
        "inLanguage": "zh-CN",
        "timeRequired": "PT%dM" % a["reading_min"],
        "educationalLevel": " / ".join(a["levels"]),
        "keywords": ", ".join([a["code"], a["category"]] + a["levels"]),
        "url": canon,
        "mainEntityOfPage": {"@type": "WebPage", "@id": canon},
        "isPartOf": {
            "@type": "CollectionPage",
            "name": "AICU-SS 知识库",
            "url": canonical_raw("reader.html"),
        },
    })
    meta = a["meta"]
    chips = level_chips(a["levels"]) + '<span class="chip">%s</span>' % esc(a["duration"])
    if meta.get("discipline"):
        chips += '<span class="chip">%s</span>' % esc(meta["discipline"])
    if meta.get("repo"):
        chips += '<span class="chip repo">%s</span>' % esc(meta["repo"])
    if meta.get("module"):
        chips += '<span class="chip">%s</span>' % esc(meta["module"])
    meta_html = ""
    if meta.get("anchors"):
        meta_html += "<div><b>项目锚点</b>：%s</div>" % esc(meta["anchors"])
    if meta.get("prereq"):
        meta_html += "<div><b>先修</b>：%s</div>" % esc(meta["prereq"])

    def nav_link(target, rel_text):
        if not target:
            return '<span class="muted">%s：无</span>' % rel_text
        href = posixpath.relpath(target["page_rel"], posixpath.dirname(page_rel))
        return '<a href="%s" rel="prev">%s：%s %s</a>' % (esc(href), rel_text, esc(target["code"]), esc(target["title"])) if rel_text == "上一篇" else '<a href="%s" rel="next">%s：%s %s</a>' % (esc(href), rel_text, esc(target["code"]), esc(target["title"]))

    main = (
        '<article id="article" aria-labelledby="page-title">'
        '<nav class="crumbs" aria-label="面包屑"><a href="%sreader.html">知识库</a><span aria-hidden="true">/</span>'
        '<a href="%sreader.html#cat-%s">%s</a><span aria-hidden="true">/</span><span aria-current="page">%s</span></nav>'
        '<h1 class="doc-title" id="page-title" tabindex="-1">%s</h1>'
        '<div class="chips">%s</div>'
        '%s'
        '<div class="doc-actions">'
        '<button id="btn-read" class="btn primary" type="button" aria-label="朗读本文">▶ 朗读本文</button>'
        '<a class="btn" href="%s" type="text/markdown">查看 Markdown 原文</a>'
        '<a class="btn" href="%sL0.html">分级路线 L0–L4</a>'
        '</div>'
        '<div id="resume-banner" class="banner" role="region" aria-label="继续上次阅读" hidden>'
        '<span id="resume-text"></span>'
        '<button id="resume-continue" class="btn primary" type="button">继续</button>'
        '<button id="resume-restart" class="btn" type="button">从头</button>'
        '</div>'
        '<div id="section-prompt" class="banner" role="region" aria-label="本节读完提示" hidden>'
        '<span>本节读完，继续下一节？</span>'
        '<button id="section-continue" class="btn primary" type="button">继续下一节</button>'
        '<button id="section-stop" class="btn" type="button">停在这里</button>'
        '</div>'
        '<div class="hint"><span>读屏/朗读：点“朗读本文”后按空格暂停或继续；←/→ 切换块；Esc 退出。'
        '追光模式下主观暂停会浮出本段重点与知识点层级树（上级/当前/下级/同级）。'
        '背景配乐由内置 MIDI 式指令在本地用 Web Audio 合成（无外部素材），切换“情绪”可换曲风，“导出 MIDI”得到 .mid 文件供本地调用。'
        '选中正文可添加本地批注并导出 JSON。</span></div>'
        '<div class="body" id="doc-body">%s</div>'
        '<footer class="doc-foot"><nav class="prev-next" aria-label="上一篇与下一篇">%s%s</nav>'
        '<p class="idx-links">本页为静态预渲染页；机器入口：<a href="%skb-index.json">kb-index.json</a> · '
        '<a href="%sllms.txt">llms.txt</a> · <a href="%ssitemap.xml">sitemap.xml</a></p></footer>'
        '</article>'
        % (
            root, root, esc(a["letter"]), esc(a["category"]), esc(a["code"]),
            esc(a["title"]), chips,
            ('<div class="doc-meta">%s</div>' % meta_html) if meta_html else "",
            esc(md_name), root,
            a["html"],
            nav_link(prev_a, "上一篇"), nav_link(next_a, "下一篇"),
            root, root, root,
        )
    )
    page_data = json_for_script({
        "kind": "article",
        "id": a["id"],
        "code": a["code"],
        "title": a["title"],
        "group": a["group"],
        "repo": meta.get("repo", ""),
        "module": meta.get("module", ""),
        "levels": a["levels"],
        "root": root,
        "slug": page_rel,
        "articleCount": len(articles),
    })
    return render_page(
        template,
        title=title_full, desc=desc, canonical_url=canon, ogtype="article",
        alternates=alternates, jsonld=jsonld, kind="article", root=root,
        level_links=build_level_links(root), header_actions=build_header_actions(root, "article"),
        layout_class="", sidebar=build_sidebar(articles, root, a["id"]),
        main=main, toc=build_toc_aside(a["toc"]), reader_bar=build_reader_bar(),
        page_data=page_data,
    )


def build_index_page(template, articles):
    root = ""
    total = len(articles)
    cats = []
    for a in articles:
        if not cats or cats[-1][0] != a["category"]:
            cats.append((a["category"], []))
        cats[-1][1].append(a)
    stats = (
        '<div class="stats">'
        '<div class="stat"><b>%d</b><span>篇教案（静态页）</span></div>'
        '<div class="stat"><b>11</b><span>个分区（A–K）</span></div>'
        '<div class="stat"><b>5</b><span>级阅读路线（L0–L4）</span></div>'
        '<div class="stat"><b>%s</b><span>生成日期</span></div>'
        '</div>' % (total, esc(TODAY))
    )
    cards = []
    for r in ROUTES:
        cards.append(
            '<a class="level-card" href="%s.html"><b><span class="lv-tag">%s</span>%s</b>'
            '<span>%s</span><small>%d 篇必读 · %s</small></a>'
            % (r["id"], r["id"], esc(r["name"]), esc(r["audience"]), len(r["resolved"]), esc(r["can_answer"][0]))
        )
    catalog = []
    for cat, lst in cats:
        letter = cat[0] if cat else "X"
        items = []
        for a in lst:
            search = " ".join([
                a["title"], a["code"], a["category"], a["group"],
                a["meta"].get("discipline", ""), " ".join(a["levels"]), a["topic"],
            ])
            badges = "".join('<span>%s</span>' % esc(lv) for lv in a["levels"]) + '<span>%s′</span>' % a["reading_min"]
            items.append(
                '<li class="cat-item" data-search="%s"><a class="cat-link" data-id="%s" href="%s">'
                '<span class="code">%s</span><span class="ttl">%s</span>'
                '<span class="mini-badges">%s</span></a></li>'
                % (esc(search), esc(a["id"]), esc(a["page_rel"]), esc(a["code"]), esc(a["title"]), badges)
            )
        catalog.append(
            '<section class="cat-group" id="cat-%s" aria-labelledby="h-cat-%s">'
            '<h3 id="h-cat-%s">%s <span class="count">（%d 篇）</span></h3>'
            '<ul class="catalog-list">%s</ul></section>'
            % (esc(letter), esc(letter), esc(letter), esc(cat), len(lst), "".join(items))
        )
    main = (
        '<div class="page-wrap">'
        '<header class="hero"><h1 id="page-title" tabindex="-1">AICU-SS 知识库</h1>'
        '<p>三层截断教学体系 · 面向多水平读者的静态阅读站。每篇文章都有独立可抓取的静态 HTML、'
        'Markdown 原文与 <code>llms.txt</code> / <code>kb-index.json</code> 机器入口；'
        '支持读屏、浏览器 TTS、追光专注与语音打断（渐进增强）。</p>'
        '%s</header>'
        '<section aria-labelledby="h-levels"><h2 class="section-h" id="h-levels">分级阅读路线（L0–L4）</h2>'
        '<div class="level-grid">%s</div></section>'
        '<section aria-labelledby="h-catalog"><h2 class="section-h" id="h-catalog">全部文章</h2>'
        '<div class="catalog-tools">'
        '<label class="sr-only" for="catalog-search">筛选文章标题或编号</label>'
        '<input id="catalog-search" type="search" placeholder="筛选标题、编号、分区、级别…" autocomplete="off">'
        '<span id="catalog-count" role="status" aria-live="polite">共 %d 篇</span>'
        '</div>'
        '<div id="catalog">%s</div></section>'
        '<section aria-labelledby="h-machine"><h2 class="section-h" id="h-machine">机器可读入口</h2>'
        '<p class="idx-links"><a href="llms.txt">llms.txt</a> · <a href="kb-index.json">kb-index.json</a> · '
        '<a href="sitemap.xml">sitemap.xml</a> · <a href="L0.html">从 L0 开始读</a></p></section>'
        '</div>'
        % (stats, "".join(cards), total, "".join(catalog))
    )
    # sidebar on index: level links + category jump links
    side = ['<nav class="sidebar-nav" aria-label="知识库导航">',
            '<p class="side-h">分级阅读路线</p><ul class="side-levels">']
    for r in ROUTES:
        side.append('<li><a href="%s.html">%s %s · %s</a></li>' % (r["id"], r["id"], esc(r["name"]), esc(r["audience"])))
    side.append("</ul><p class=\"side-h\">分区目录</p><ul class=\"side-levels\">")
    for cat, lst in cats:
        side.append('<li><a href="#cat-%s">%s（%d）</a></li>' % (esc(cat[0]), esc(cat), len(lst)))
    side.append("</ul></nav>")
    jsonld = json_for_script({
        "@context": "https://schema.org",
        "@type": "CollectionPage",
        "name": "AICU-SS 知识库",
        "description": "AICU-SS 三层截断教学体系知识库：%d 篇静态预渲染教案，含 L0–L4 分级阅读路线。" % total,
        "inLanguage": "zh-CN",
        "url": canonical("reader.html"),
        "isPartOf": {"@type": "WebSite", "name": "AICU-SS 知识库", "url": canonical_raw("reader.html")},
    })
    page_data = json_for_script({"kind": "index", "root": "", "articleCount": total})
    return render_page(
        template,
        title="AICU-SS 知识库阅读器 — 索引（%d 篇）" % total,
        desc="AICU-SS 三层截断教学体系知识库索引：%d 篇教案，含 L0–L4 分级阅读路线与静态文章页。" % total,
        canonical_url=canonical("reader.html"), ogtype="website",
        alternates='<link rel="alternate" type="text/plain" href="llms.txt">\n'
                   '<link rel="alternate" type="application/json" href="kb-index.json">\n',
        jsonld=jsonld, kind="index", root="",
        level_links=build_level_links(""), header_actions=build_header_actions("", "index"),
        layout_class=" narrow", sidebar="".join(side), main=main, toc="", reader_bar="",
        page_data=page_data,
    )


def build_level_page(template, route, articles):
    root = ""
    rid = route["id"]
    path_rel = rid + ".html"
    canon = canonical(path_rel)
    idx = LEVEL_ORDER.index(rid)
    prev_r = ROUTES[idx - 1] if idx > 0 else None
    next_r = ROUTES[idx + 1] if idx + 1 < len(ROUTES) else None
    items = []
    for n, (a, why) in enumerate(route["resolved"], 1):
        items.append(
            '<li><div class="rl-head"><span class="rl-num" aria-hidden="true"></span>'
            '<a class="route-link" data-article="%s" href="%s">'
            '<span class="code">%s</span> %s</a>'
            '%s<span class="chip">约 %d 分钟</span>'
            '<span class="read-flag" hidden>已读</span></div>'
            '<p class="why">%s</p></li>'
            % (esc(a["id"]), esc(a["page_rel"]), esc(a["code"]), esc(a["title"]),
               level_chips(a["levels"]), a["reading_min"], esc(why))
        )
    goals = "".join("<li>%s</li>" % esc(g) for g in route["can_answer"])
    pager = []
    if prev_r:
        pager.append('<a href="%s.html" rel="prev">← %s %s</a>' % (prev_r["id"], prev_r["id"], esc(prev_r["name"])))
    pager.append('<a href="reader.html">返回索引</a>')
    if next_r:
        pager.append('<a href="%s.html" rel="next">%s %s →</a>' % (next_r["id"], next_r["id"], esc(next_r["name"])))
    main = (
        '<div class="page-wrap">'
        '<nav class="crumbs" aria-label="面包屑"><a href="reader.html">知识库</a><span aria-hidden="true">/</span>'
        '<span aria-current="page">%s %s</span></nav>'
        '<h1 class="doc-title" id="page-title" tabindex="-1">%s %s · 分级阅读路线</h1>'
        '<p class="route-intro"><span class="chip lv">%s</span> <b>面向</b>：%s</p>'
        '<p class="route-intro">%s</p>'
        '<section class="route-goals" aria-labelledby="h-goals"><b id="h-goals">读完能回答什么</b><ul>%s</ul></section>'
        '<p class="route-progress" id="route-progress" role="status">已读 0 / %d 篇（进度保存在本机浏览器）</p>'
        '<h2 class="section-h">必读顺序（共 %d 篇）</h2>'
        '<ol class="route-list-list">%s</ol>'
        '<nav class="route-pager" aria-label="路线翻页">%s</nav>'
        '</div>'
        % (rid, esc(route["name"]), rid, esc(route["name"]), rid,
           esc(route["audience"]), esc(route["intro"]), goals,
           len(route["resolved"]), len(route["resolved"]), "".join(items), " ".join(pager))
    )
    jsonld = json_for_script({
        "@context": "https://schema.org",
        "@type": "CollectionPage",
        "name": "%s %s · 分级阅读路线" % (rid, route["name"]),
        "description": route["intro"],
        "inLanguage": "zh-CN",
        "url": canon,
        "isPartOf": {"@type": "CollectionPage", "name": "AICU-SS 知识库", "url": canonical_raw("reader.html")},
        "mainEntity": {
            "@type": "ItemList",
            "order": "https://schema.org/ItemListOrderAscending",
            "numberOfItems": len(route["resolved"]),
            "itemListElement": [
                {"@type": "ListItem", "position": n, "name": a["title"], "url": canonical(a["page_rel"])}
                for n, (a, _) in enumerate(route["resolved"], 1)
            ],
        },
    })
    page_data = json_for_script({"kind": "level", "level": rid, "root": "", "articleCount": len(articles)})
    return render_page(
        template,
        title="%s %s · 分级阅读路线 — AICU-SS 知识库" % (rid, route["name"]),
        desc=route["intro"],
        canonical_url=canon, ogtype="website",
        alternates='<link rel="alternate" type="text/plain" href="llms.txt">\n',
        jsonld=jsonld, kind="level", root="",
        level_links=build_level_links("", rid), header_actions=build_header_actions("", "level"),
        layout_class=" narrow", sidebar=build_sidebar(articles, ""), main=main, toc="",
        reader_bar="", page_data=page_data,
    )


def build_kb_index(articles, routes):
    entries = []
    for a in articles:
        entries.append({
            "id": a["id"],
            "code": a["code"],
            "slug": a["slug"],
            "title": a["title"],
            "category": a["category"],
            "group": a["group"],
            "levels": a["levels"],
            "reading_min": a["reading_min"],
            "chars": a["chars"],
            "summary": a["summary"],
            "url": canonical(a["page_rel"]),
            "md_url": canonical(a["md_rel"]),
            "source_path": "knowledge/" + a["path"],
            "meta": {k: v for k, v in a["meta"].items() if v},
            "toc": a["toc"],
        })
    routes_out = []
    for r in ROUTES:
        routes_out.append({
            "id": r["id"], "name": r["name"], "audience": r["audience"],
            "intro": r["intro"], "can_answer": r["can_answer"],
            "items": [{"id": a["id"], "title": a["title"], "url": canonical(a["page_rel"]),
                       "levels": a["levels"], "reading_min": a["reading_min"], "why": why}
                      for a, why in r["resolved"]],
        })
    return {
        "schema": "aicu-kb-index/v2",
        "generated_at": GEN_AT,
        "site_base": SITE_BASE,
        "article_count": len(articles),
        "count": len(articles),
        "routes": routes_out,
        "articles": entries,
    }


def build_llms_txt(articles, kb_index):
    def link(rel, text):
        return "[%s](%s)" % (text, canonical_raw(rel))

    lines = [
        "# AICU-SS 知识库",
        "",
        "> AICU-SS 三层截断教学体系知识库：%d 篇教案（11 个分区 A–K），配套 L0–L4 分级阅读路线、"
        "每篇静态 HTML 阅读页与 Markdown 原文。生成日期 %s。" % (len(articles), TODAY),
        "",
        "## 分级阅读路线",
        "",
    ]
    for r in ROUTES:
        lines.append("- %s %s（%s）：%s" % (r["id"], r["name"], r["audience"],
                                            link("%s.html" % r["id"], "入口页")))
        for a, why in r["resolved"]:
            lines.append("  - %s" % link(a["md_rel"], "%s — %s" % (a["code"], a["title"])))
    lines += ["", "## 全部分区文章（Markdown 原文）", ""]
    cur_cat = None
    for a in articles:
        if a["category"] != cur_cat:
            cur_cat = a["category"]
            lines += ["### %s" % cur_cat, ""]
        lines.append("- %s（%s，%s）" % (link(a["md_rel"], "%s — %s" % (a["code"], a["title"])),
                                         "/".join(a["levels"]), a["duration"]))
    lines += [
        "", "## 索引与机器入口", "",
        "- %s：全量文章元数据（%d 条）" % (link("kb-index.json", "kb-index.json"), kb_index["count"]),
        "- %s：站点页面清单" % link("sitemap.xml", "sitemap.xml"),
        "- %s：人读索引页" % link("reader.html", "reader.html"),
        "",
    ]
    return "\n".join(lines)


def build_sitemap(page_rels):
    def url(rel):
        if SITE_BASE:
            return SITE_BASE + "/" + urllib.parse.quote(rel, safe="/-._~")
        return "./" + urllib.parse.quote(rel, safe="/-._~")
    lines = ['<?xml version="1.0" encoding="UTF-8"?>',
             '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">']
    for rel in page_rels:
        lines.append("  <url><loc>%s</loc><lastmod>%s</lastmod></url>" % (esc(url(rel)), TODAY))
    lines.append("</urlset>")
    return "\n".join(lines) + "\n"


def main():
    if not os.path.exists(TEMPLATE):
        sys.exit("找不到模板：%s" % TEMPLATE)
    template = read_text(TEMPLATE)
    articles, by_page = build_articles()

    # 清理旧生成物
    if os.path.isdir(KB_DIR):
        shutil.rmtree(KB_DIR)
    os.makedirs(KB_DIR, exist_ok=True)

    # 逐篇静态页 + md 原文副本
    for a in articles:
        html_out = build_article_page(template, a, articles, by_page)
        write_file(a["page_rel"], html_out)
        with open(os.path.join(ROOT, a["md_rel"].replace("/", os.sep)), "w", encoding="utf-8", newline="\n") as f:
            f.write(read_text(os.path.join(ROOT, a["path"].replace("/", os.sep))))

    # 索引页与分级页
    write_file("reader.html", build_index_page(template, articles))
    page_rels = ["reader.html"]
    for r in ROUTES:
        write_file(r["id"] + ".html", build_level_page(template, r, articles))
        page_rels.append(r["id"] + ".html")
    page_rels += [a["page_rel"] for a in articles]

    kb_index = build_kb_index(articles, ROUTES)
    write_file("kb-index.json", json.dumps(kb_index, ensure_ascii=False, indent=2) + "\n")
    write_file("llms.txt", build_llms_txt(articles, kb_index))
    write_file("sitemap.xml", build_sitemap(page_rels))

    # 统计输出
    sizes = []
    for rel in page_rels:
        p = os.path.join(ROOT, rel.replace("/", os.sep))
        sizes.append((os.path.getsize(p), rel))
    sizes.sort(reverse=True)
    total_bytes = sum(s for s, _ in sizes)
    print("已生成 %s" % OUT)
    print("文章 %d 篇 · 分级页 %d · 静态页合计 %d 页 · 总大小 %.2f MB" % (
        len(articles), len(ROUTES), len(page_rels), total_bytes / 1024 / 1024))
    print("单页大小：最大 %.1f KB（%s）· 平均 %.1f KB" % (
        sizes[0][0] / 1024, sizes[0][1], (total_bytes / len(sizes)) / 1024))
    print("机器入口：kb-index.json（%d 条）· llms.txt · sitemap.xml（%d 个 URL）" % (
        kb_index["count"], len(page_rels)))
    if SITE_BASE:
        print("canonical 站点根：%s" % SITE_BASE)
    groups = {}
    for a in articles:
        groups[a["group"]] = groups.get(a["group"], 0) + 1
    for g, n in groups.items():
        print("  %-32s %d" % (g, n))


if __name__ == "__main__":
    main()