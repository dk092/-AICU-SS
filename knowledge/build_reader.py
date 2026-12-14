#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把 knowledge/ 下的 Markdown 预渲染成一个自包含的阅读器 reader.html。

用法：
    cd knowledge && python build_reader.py

依赖：markdown（pip install markdown）。生成物不依赖网络与任何 JS 库。

注意：reader.html 是生成物，已写进仓库根 .gitignore，不入库。
    克隆/拉取后本地没有这个文件是正常的，跑一次本脚本即可生成；
    改了任何 knowledge/**/*.md 或 _reader_template.html 后，
    要用同样的命令重建，否则阅读器里看不到新文章。
"""

import datetime
import html as html_mod
import json
import os
import posixpath
import re
import sys
import urllib.parse

try:
    from markdown import Markdown
except ImportError:
    sys.exit("缺少依赖：请先执行 python -m pip install markdown")

ROOT = os.path.dirname(os.path.abspath(__file__))
TEMPLATE = os.path.join(ROOT, "_reader_template.html")
OUT = os.path.join(ROOT, "reader.html")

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


def relpath(path):
    return os.path.relpath(path, ROOT).replace(os.sep, "/")


def read_text(path):
    with open(path, "r", encoding="utf-8") as f:
        return f.read()


def collect_files():
    files = []
    for dirpath, dirnames, filenames in os.walk(ROOT):
        dirnames[:] = sorted(d for d in dirnames if not d.startswith(".") and d != "__pycache__")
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
    """头部元信息已由阅读器单独展示，正文里不再重复。"""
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


def rewrite_links(body, article_rel, id_by_rel):
    """把指向知识库内其它 .md 的链接改成本阅读器的内部跳转。"""
    article_dir = posixpath.dirname(article_rel)

    def repl(m):
        href = m.group(1)
        if href.startswith(("http://", "https://", "mailto:", "#", "data:")):
            return m.group(0)
        raw = href.split("#", 1)[0]
        if not raw.lower().endswith(".md"):
            return m.group(0)
        target = posixpath.normpath(posixpath.join(article_dir, urllib.parse.unquote(raw)))
        target_id = id_by_rel.get(target)
        if not target_id:
            return m.group(0)
        return 'href="#/%s" data-internal="%s"' % (urllib.parse.quote(target_id, safe=""), html_mod.escape(target_id))

    return re.sub(r'href="([^"]+)"', repl, body)


def build_payload():
    files = collect_files()
    id_by_rel = {}
    raw = []
    for path in files:
        rel = relpath(path)
        category, group, code, topic = parse_identity(path)
        article_id = rel[:-3] if rel.endswith(".md") else rel
        # README 的 id 用目录名，避免与子目录 README 冲突
        if os.path.basename(path).upper() == "README.MD":
            article_id = "README" if rel == "README.md" else rel[:-3]
        id_by_rel[rel] = article_id
        raw.append((path, rel, article_id, category, group, code, topic))

    articles = []
    for path, rel, article_id, category, group, code, topic in raw:
        text = read_text(path)
        meta = parse_meta(text)
        title = extract_title(text, topic)
        body_md = strip_meta_lines(text)
        md = Markdown(extensions=["extra", "toc", "sane_lists"], output_format="html5")
        body = md.convert(body_md)
        # 标题由阅读器单独渲染，正文去掉首个 h1，避免重复
        body = re.sub(r"^\s*<h1[^>]*>.*?</h1>\s*", "", body, count=1, flags=re.S)
        body, toc = add_heading_ids(body)
        body = wrap_tables(body)
        body = rewrite_links(body, rel, id_by_rel)
        plain = plain_text(body)
        articles.append({
            "id": article_id,
            "path": rel,
            "category": category,
            "group": group,
            "code": code,
            "title": title,
            "short_title": topic if len(topic) <= 24 else topic[:23] + "…",
            "meta": meta,
            "html": body,
            "toc": toc,
            "plain": plain,
            "chars": len(plain),
            "reading_min": max(1, round(len(plain) / 420)),
            "order": (CATEGORY_ORDER.get(category, 99), group, code, title),
        })

    articles.sort(key=lambda a: a["order"])
    for a in articles:
        a.pop("order", None)
    return {
        "generated_at": datetime.datetime.now().isoformat(timespec="seconds"),
        "article_count": len(articles),
        "articles": articles,
    }


def main():
    if not os.path.exists(TEMPLATE):
        sys.exit("找不到模板：%s" % TEMPLATE)
    payload = build_payload()
    data = json.dumps(payload, ensure_ascii=False, separators=(",", ":"))
    data = data.replace("</", "<\\/")
    template = read_text(TEMPLATE)
    out = template.replace("__KB_DATA__", data)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(out)
    size_mb = os.path.getsize(OUT) / 1024 / 1024
    print("已生成 %s" % OUT)
    print("文章 %d 篇，%.2f MB" % (payload["article_count"], size_mb))
    groups = {}
    for a in payload["articles"]:
        groups[a["group"]] = groups.get(a["group"], 0) + 1
    for g, n in groups.items():
        print("  %-32s %d" % (g, n))


if __name__ == "__main__":
    main()
