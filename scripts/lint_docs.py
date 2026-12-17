#!/usr/bin/env python3
"""L2/L3 文档一致性检查器：只查不改，输出分类报告。

用法：
    python3 scripts/lint_docs.py            # 检查 REPOS 清单内仓
    python3 scripts/lint_docs.py --only aicu-ss
    python3 scripts/lint_docs.py --all      # 自动发现容器内所有带 README.md / doc/README.md 的仓

退出码：0 = 全部通过；1 = 有问题（供提交前钩子使用）

检查项
  INDEX_MISSING   实体文档存在但 doc/README.md 未提及
  INDEX_PHANTOM   索引提及但文件不存在（多为改名后漏更新）
  LINK_BROKEN     正文相对链接指向不存在的文件
  REF_MISSING     正文提到的脚本/文档路径不存在
  STATUS_CONFLICT 标注"已归档"但近期仍有提交
  MODEL_CONFLICT  同一器件的型号在不同文档里不一致
  NUMBER_HINT     同一语义的计数在不同位置取值不同（需人工研判）
  KNOWLEDGE_COUNT knowledge/ 台账篇数与实测篇数不一致
  KNOWLEDGE_GAP   knowledge/ 编号系列存在断号
  KNOWLEDGE_MISFILE 编号教案放在了非本字母分区目录
  KNOWLEDGE_H     H 系列编号篇数 / 最大编号 / 目录文件数（信息项，不计失败）

设计原则：宁可少报也不误报——不确定的进 NUMBER_HINT 交人判，
不直接判错。
"""
import argparse
import os
import re
import subprocess
import sys
from collections import defaultdict

# 仓目录相对容器根。新增仓在此登记；--all 则自动发现，不依赖此清单。
REPOS = [
    "aicu-ss",
    "aicu-app-cane",
    "aicu-app-tomato",
    "aicu-app-watchdog",
    "aicu-infra/bizflow",
    "aicu-infra/sseed",
    "aicu-ref/cane-demo",
]

# --all 发现时跳过的非仓目录
DISCOVERY_SKIP = {
    ".git", "node_modules", ".venv", "__pycache__",
    "AICU-SS-meta", "conversations",
}

# 历史快照目录：内容冻结，不追当前状态，也不要求被索引
ARCHIVE_DIR_MARKERS = ("_archive", "_reference", "doc-history", "archive")

# 仓级文件不算"文档"，索引不必列
NON_DOC_BASENAMES = {"README.md", "TASKS.md", "CLAUDE.md", "AGENTS.md"}

# 器件型号组：同组内出现多个不同型号即冲突
MODEL_GROUPS = {
    "温湿度传感器": [r"\bDHT\s?11\b", r"\bDHT\s?22\b"],
    "看门狗芯片": [r"\bTPS3813\w*", r"\bMAX6369\w*", r"\bTPS3430\w*"],
}

# 计数型语义：抓 "N 断言" / "N 场景" / "N 篇"
COUNT_PATTERNS = [
    re.compile(r"(\d+)\s*断言"),
    re.compile(r"(\d+)\s*场景"),
    re.compile(r"(\d+)\s*项断言"),
]

ARCHIVE_MARKERS = ["已归档", "📦 已归档"]
BADGE_RE = re.compile(r"(🔶|✅|⚪|📦)")


def discover_repos(root):
    """自动发现容器内候选仓：根层目录与一层前缀目录（aicu-infra/*、aicu-ref/*），
    含 README.md 或 doc/README.md 即视为仓。返回相对 root 的路径列表。"""
    found = []
    try:
        entries = sorted(os.listdir(root))
    except OSError:
        return found
    for entry in entries:
        p = os.path.join(root, entry)
        if not os.path.isdir(p) or entry in DISCOVERY_SKIP:
            continue
        if os.path.isfile(os.path.join(p, "README.md")) or os.path.isfile(
            os.path.join(p, "doc/README.md")
        ):
            found.append(entry)
            continue
        for sub in sorted(os.listdir(p)):
            sp = os.path.join(p, sub)
            if not os.path.isdir(sp) or sub in DISCOVERY_SKIP:
                continue
            if os.path.isfile(os.path.join(sp, "README.md")) or os.path.isfile(
                os.path.join(sp, "doc/README.md")
            ):
                found.append(f"{entry}/{sub}")
    return found


def read(path):
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        return f.read()


def is_archive(path):
    p = path.replace("\\", "/")
    return any(m in p for m in ARCHIVE_DIR_MARKERS)


def md_files(root, include_archive=False):
    out = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in {".git", "node_modules", ".venv"}]
        for fn in filenames:
            if not fn.endswith(".md"):
                continue
            full = os.path.join(dirpath, fn)
            if not include_archive and is_archive(full):
                continue
            out.append(full)
    return out


def index_entries(doc_readme):
    """提取 doc/README.md 里提到的每个 .md，返回 [(basename, raw, line)]。

    不依赖格式——反引号、markdown 链接、目录树 `└── xxx.md`、纯文本
    都认。是否算"本目录文档"由调用方结合该行上下文判断。
    """
    entries = []
    for line in read(doc_readme).splitlines():
        for m in re.finditer(r"([^\s`|()\[\]<>]+\.md)", line):
            raw = m.group(1).strip()
            entries.append((os.path.basename(raw), raw, line))
    return entries


# 该行在讲"别处的文件"（跨仓 / 已移出 / 归档 / 外置），不算本目录条目
FOREIGN_HINTS = ("aicu-", "_archive", "移至", "移出", "外部归档", "已降级", "同上", "e:\\code")


def check_index(repo_root):
    """INDEX_MISSING / INDEX_PHANTOM"""
    issues = []
    doc_dir = os.path.join(repo_root, "doc")
    idx = os.path.join(doc_dir, "README.md")
    if not os.path.isdir(doc_dir) or not os.path.isfile(idx):
        return issues
    entries = index_entries(idx)
    real_map = {}
    for full in md_files(doc_dir):
        b = os.path.basename(full)
        if b not in NON_DOC_BASENAMES:
            real_map[b] = os.path.relpath(full, doc_dir)

    all_mentioned = {name for name, _, _ in entries}

    # 索引里提到的目录（"目录级索引"：只列 导航/ 而不逐个列文件）
    mentioned_dirs = set()
    for line in read(idx).splitlines():
        for m in re.finditer(r"([\w\u4e00-\u9fa5-]+)/", line):
            mentioned_dirs.add(m.group(1))

    def covered_by_dir(relp):
        parts = relp.replace("\\", "/").split("/")[:-1]
        return any(x in mentioned_dirs for x in parts)

    # 指向 doc/ 之外的引用（跨仓、knowledge 编号迁移指针、已移出）不算本目录条目
    OUTSIDE = ("knowledge/", "specs/", "fw/", "html/", "impl/", "tests/", "scripts/")
    local_mentioned = {
        name
        for name, raw, line in entries
        if name.endswith(".md")
        and "*" not in name
        and "?" not in name
        and not any(h in line for h in FOREIGN_HINTS)
        and not any(raw.startswith(o) or f"/{o}" in raw for o in OUTSIDE)
    }
    local_mentioned -= NON_DOC_BASENAMES
    all_mentioned -= NON_DOC_BASENAMES

    def norm(n):
        return n[:-3] if n.endswith(".md") else n

    real_norms = {norm(n) for n in real_map}

    # 漏索引：实体文件在任何形式下都没被提到（目录级索引视为已覆盖）
    for name in sorted(set(real_map) - all_mentioned):
        if covered_by_dir(real_map[name]):
            continue
        issues.append(("INDEX_MISSING", os.path.relpath(idx, repo_root), name))
    # 幻影：声称是本目录文档但文件不在；允许"省略日期后缀"的前缀写法
    for name in sorted(local_mentioned - set(real_map)):
        n = norm(name)
        if any(rn.startswith(n) for rn in real_norms):
            continue
        issues.append(("INDEX_PHANTOM", os.path.relpath(idx, repo_root), name))
    return issues


LINK_RE = re.compile(r"\[[^\]\n]*\]\(([^)\n]+)\)")


def check_links(repo_root):
    """LINK_BROKEN：正文相对链接"""
    issues = []
    for path in md_files(os.path.join(repo_root, "doc")) + [
        os.path.join(repo_root, "README.md")
    ]:
        if not os.path.isfile(path):
            continue
        text = read(path)
        base = os.path.dirname(path)
        for m in LINK_RE.finditer(text):
            target = m.group(1).strip()
            if target.startswith(("http://", "https://", "#", "mailto:")):
                continue
            target = target.split("#")[0].strip()
            if not target or target.endswith((".json", ".h", ".c", ".py", ".js", ".html")):
                # 非 md 目标也查，但允许它是"待建"——单独归 REF
                pass
            full = os.path.normpath(os.path.join(base, target))
            if not os.path.exists(full):
                issues.append(
                    ("LINK_BROKEN", os.path.relpath(path, repo_root), target)
                )
    return issues


# 正文里以反引号提到的路径（scripts/xxx、doc/xxx.md）
PATH_REF_RE = re.compile(r"`((?:scripts|doc|specs|fw|html|impl|tests)/[^`\s]+)`")


def check_refs(repo_root):
    """REF_MISSING：反引号提到的仓内路径是否存在"""
    issues = []
    for path in md_files(os.path.join(repo_root, "doc")) + [
        os.path.join(repo_root, "README.md")
    ]:
        if not os.path.isfile(path):
            continue
        # 元文档（检查记录 / 口径台账）必然引用失效路径作为证据，不参与本项
        if os.path.basename(path).startswith("00-"):
            continue
        for m in PATH_REF_RE.finditer(read(path)):
            target = m.group(1).strip()
            if any(ch in target for ch in "*?<>{}"):  # 通配/占位跳过
                continue
            # 剥离行号后缀 a.h:33 / a.h:23-28
            target = re.sub(r":\d+(-\d+)?$", "", target)
            full = os.path.normpath(os.path.join(repo_root, target))
            if not os.path.exists(full):
                issues.append(
                    ("REF_MISSING", os.path.relpath(path, repo_root), target)
                )
    return issues


def last_commit_date(repo_root):
    try:
        out = subprocess.run(
            ["git", "-C", repo_root, "log", "-1", "--format=%cs"],
            capture_output=True, text=True, timeout=20,
        )
        return out.stdout.strip() or None
    except Exception:
        return None


def check_status(repo_root, archive_cutoff="2026-12-10"):
    """STATUS_CONFLICT：声明已归档但仓库近期有提交"""
    issues = []
    readme = os.path.join(repo_root, "README.md")
    if not os.path.isfile(readme):
        return issues
    text = read(readme)
    head = "\n".join(text.splitlines()[:15])
    if any(m in head for m in ARCHIVE_MARKERS):
        d = last_commit_date(repo_root)
        if d and d >= archive_cutoff:
            issues.append(
                ("STATUS_CONFLICT", "README.md", f"标注已归档，但最近提交 {d}")
            )
    return issues


# 引用性描述：句子在"讲述某个矛盾/差异"而不是在断言事实，不算型号冲突
CITATION_HINTS = ("分叉", "并存", "需换", "示例", "例如", "曾", "改成", "修正",
                   "此前", "区分", "实物", "建模", "标签", "指仿真")


def check_models(repo_root):
    """MODEL_CONFLICT：同组器件型号不一致（排除引用性描述）"""
    issues = []
    hits = defaultdict(set)  # group -> set(models found)
    where = defaultdict(set)
    files = md_files(os.path.join(repo_root, "doc")) + [
        os.path.join(repo_root, "README.md")
    ]
    for path in files:
        if not os.path.isfile(path):
            continue
        for lineno, line in enumerate(read(path).splitlines(), 1):
            if any(h in line for h in CITATION_HINTS):
                continue
            for group, pats in MODEL_GROUPS.items():
                for pat in pats:
                    for m in re.finditer(pat, line, re.I):
                        label = re.sub(r"\s+", "", m.group(0)).upper()
                        hits[group].add(label)
                        where[(group, label)].add(
                            f"{os.path.relpath(path, repo_root)}:{lineno}"
                        )
    for group, models in hits.items():
        if len(models) > 1:
            detail = "; ".join(
                f"{m} in {', '.join(sorted(where[(group, m)]))}" for m in sorted(models)
            )
            issues.append(("MODEL_CONFLICT", group, detail))
    return issues


def check_counts(repo_root):
    """NUMBER_HINT：同一文件内同语义计数出现多个值（高置信度信号）

    跨文件比会大量误报——不同文档说的是不同对象的断言数。
    只在同一文件内比对，才接近"自相矛盾"的定义。
    """
    issues = []
    files = md_files(os.path.join(repo_root, "doc")) + [
        os.path.join(repo_root, "README.md")
    ]
    for path in files:
        if not os.path.isfile(path):
            continue
        text = read(path)
        buckets = defaultdict(set)  # semantic -> {values}
        for pat in COUNT_PATTERNS:
            for m in pat.finditer(text):
                sem = re.sub(r"\d+", "", m.group(0)).strip()
                buckets[sem].add(m.group(1))
        for sem, vals in buckets.items():
            if len(vals) > 1:
                issues.append(
                    ("NUMBER_HINT", os.path.relpath(path, repo_root),
                     f"{sem}: " + " vs ".join(sorted(vals)))
                )
    return issues


NUM_FILE_RE = re.compile(r"^([A-K])(\d+)-")
PART_ROW_RE = re.compile(r"^\|\s*\*\*([A-K]-[^*]+)/\*\*\s*\|\s*(\d+)\s*\|")
TOTAL_RE = re.compile(r"（\s*(\d+)\s*篇")


def check_knowledge(repo_root):
    """knowledge/ 台账篇数 / 编号自检（仅 aicu-ss 有 knowledge/）。

    口径（与 knowledge/README.md 现行台账一致）：
      - 总篇数 = knowledge/ 下递归全部 .md（含各分区 README 索引、_ 前缀归档、
        根层 README 与扩写规范）；
      - 分区篇数 = 该分区目录递归全部 .md（含子索引 README）；
      - 编号系列 = 文件名以 A-K + 数字 + '-' 开头的教案。
    返回 (issues, notes)：issues 计入失败，notes 仅打印信息。
    """
    issues = []
    notes = []
    kdir = os.path.join(repo_root, "knowledge")
    if not os.path.isdir(kdir):
        return issues, notes
    readme = os.path.join(kdir, "README.md")
    if not os.path.isfile(readme):
        issues.append(("KNOWLEDGE_LEDGER", "knowledge/README.md", "台账缺失"))
        return issues, notes

    all_md = []
    for dp, dn, fn in os.walk(kdir):
        # kb/ 是 build_reader.py 生成的每篇 .md 原文副本（生成物，不入库），不计入源篇数
        dn[:] = [d for d in dn if d not in {".git", "node_modules", ".venv", "kb"}]
        for f in fn:
            if f.endswith(".md"):
                all_md.append(os.path.relpath(os.path.join(dp, f), kdir))
    total = len(all_md)

    text = read(readme)
    m = TOTAL_RE.search(text)
    declared_total = int(m.group(1)) if m else None
    if declared_total is not None and declared_total != total:
        issues.append((
            "KNOWLEDGE_COUNT", "knowledge/README.md",
            f"台账声明总篇数 {declared_total}，实测 {total}",
        ))
    elif declared_total is not None:
        notes.append(f"knowledge 总篇数台账 {declared_total} = 实测 {total}")

    declared_part = {}
    for line in text.splitlines():
        mm = PART_ROW_RE.match(line.strip())
        if mm:
            declared_part[mm.group(1)] = int(mm.group(2))

    actual_part = defaultdict(list)
    root_md = []
    for rel in all_md:
        parts = rel.replace("\\", "/").split("/")
        if len(parts) == 1:
            root_md.append(rel)
        else:
            actual_part[parts[0]].append(rel)

    for top, files in sorted(actual_part.items()):
        dec = declared_part.get(top)
        if dec is None:
            issues.append(("KNOWLEDGE_COUNT", f"knowledge/{top}", "台账表内无此分区行"))
        elif dec != len(files):
            issues.append((
                "KNOWLEDGE_COUNT", f"knowledge/{top}",
                f"台账 {dec}，实测 {len(files)}（口径：分区递归全部 .md，含子索引 README）",
            ))
        else:
            notes.append(f"knowledge/{top}: 台账 {dec} = 实测 {len(files)}")

    series = defaultdict(dict)
    for rel in all_md:
        mm = NUM_FILE_RE.match(os.path.basename(rel))
        if mm:
            series[mm.group(1)][int(mm.group(2))] = rel
            expect_dir = next((d for d in actual_part if d.startswith(mm.group(1) + "-")), None)
            if expect_dir and not rel.replace("\\", "/").startswith(expect_dir + "/"):
                issues.append((
                    "KNOWLEDGE_MISFILE", f"knowledge/{rel}",
                    f"{mm.group(1)} 编号文件位于 {expect_dir} 之外",
                ))

    for letter, nums in sorted(series.items()):
        gaps = [n for n in range(1, max(nums) + 1) if n not in nums]
        if gaps:
            issues.append((
                "KNOWLEDGE_GAP", f"series {letter}",
                f"缺编号 {gaps}；在册 {len(nums)} 篇，最大 {letter}{max(nums):02d}",
            ))

    if "H" in series:
        hnums = series["H"]
        h_files = actual_part.get("H-架构与组织", [])
        notes.append(
            f"H 系列：编号在册 {len(hnums)} 篇，最大 H{max(hnums):02d}，"
            f"H 目录文件 {len(h_files)} 个（差额为非 H 编号教案）"
        )
    notes.append(f"knowledge 根层 .md {len(root_md)} 个")
    return issues, notes


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", help="只查指定仓（相对容器根）")
    ap.add_argument("--all", action="store_true",
                    help="自动发现容器内所有候选仓，替代 REPOS 清单")
    ap.add_argument("--root", default=os.path.normpath(
        os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")))
    args = ap.parse_args()

    if args.only:
        repos = [args.only]
    elif args.all:
        repos = discover_repos(args.root)
    else:
        repos = REPOS
    total = 0
    for repo in repos:
        root = os.path.join(args.root, repo)
        if not os.path.isdir(root):
            print(f"[skip] {repo} 不存在")
            continue
        print(f"\n{'='*60}\n{repo}\n{'='*60}")
        issues = []
        issues += check_index(root)
        issues += check_links(root)
        issues += check_refs(root)
        issues += check_status(root)
        issues += check_models(root)
        issues += check_counts(root)
        k_issues, k_notes = check_knowledge(root)
        issues += k_issues

        for note in k_notes:
            print(f"  · {note}")

        if not issues:
            print("  ✅ 无问题")
            continue
        grouped = defaultdict(list)
        for kind, a, b in issues:
            grouped[kind].append((a, b))
        for kind in sorted(grouped):
            print(f"\n  [{kind}] {len(grouped[kind])} 项")
            for a, b in grouped[kind][:15]:
                print(f"    - {a} :: {b}")
            if len(grouped[kind]) > 15:
                print(f"    ... 另有 {len(grouped[kind])-15} 项")
        total += len(issues)

    print(f"\n{'='*60}\n合计 {total} 项待研判\n{'='*60}")
    return 0 if total == 0 else 1


if __name__ == "__main__":
    sys.exit(main())