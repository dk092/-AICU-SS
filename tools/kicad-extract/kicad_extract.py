#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# tools/kicad-extract/kicad_extract.py
#
# KiCad .kicad_sch → AICU-Ready 物理参数提取器（v2，2026-10-19 S11 升级）
#
# 定位：从硬件原理图里自动抽出 τ、threshold、reset_level 三个宪法参数，
# 以及完整元件清单。让 ss-sim 和 cert-suite 可以用同一份 JSON 直接跑通。
#
# 设计约束：
#   - 仅依赖 Python 3 标准库（re / json / sys / os）
#   - 不调用 KiCad 的 pcbnew / eeschema Python API（降低安装门槛）
#   - 双格式：旧版 (comp ...) + KiCad 20230121+ 新版 (symbol (lib_id ...)) 实例
#   - 提取策略：语义名（R_leak/C_mem/R_top/R_bottom）优先，大小启发式回退并标注
#
# v2 升级记录（S11，对 Tarski-Schematics 验证驱动）：
#   - 修复 group(1) IndexError（原版任何真实输入即崩）
#   - 修复单字母单位正则（10nF/7pF/4.7nF 此前全部漏检）
#   - 新增新版 KiCad 实例解析（跳过 #PWR/#FLG 电源符号）
#   - 新增语义名配对优先（防 R_top×C_reset 式错配）
#   - JSON 输出 methods/evidence 追踪；--divider-vcc 指定分压轨压
#
# 用法：
#   python kicad_extract.py hardware/ss-balance-v1/ss-balance-v1.kicad_sch
#   python kicad_extract.py input.kicad_sch -o aicu_params.json
#   python kicad_extract.py "Neuron/Current Neuron New.kicad_sch" --divider-vcc 5.0
#
# 硬件参考：hardware/ss-balance-v1/BOM.md
#   τ = R17(100kΩ) × C1(0.1μF) = 10 ms
#   threshold = VCC × R19 / (R18 + R19) = 3.3 × 51 / 84 ≈ 2.0 V
#   reset_level = 0.0 V (LM358 输出低电平)

import re
import json
import sys
import os


# ===== 值解析：把 "100k" / "0.1u" / "1M" 等字符串转成 float =====

_UNIT_MULT = {
    'p': 1e-12,
    'n': 1e-9,
    'u': 1e-6,
    'm': 1e-3,
    'k': 1e3,
    'M': 1e6,
    'G': 1e9,
}


def parse_value(value_str):
    """把 KiCad 元件值 "100k" / "0.1u" / "10nF" / "4.7nF" / "1M" 等解析成 (float, unit_char).
    支持单字母（100k）与双字母带单位（10nF / 7pF / 4.7uF）后缀。
    返回 (数值, 数量级字母) 或 None 表示无法解析。
    """
    if not value_str:
        return None
    s = value_str.strip()
    # 匹配数字部分（可能有小数点）+ 可选后缀（1-2 个字母，如 k / nF / uF / M）
    m = re.match(r'^([+-]?\d+\.?\d*)([a-zA-Z]{1,2})?$', s)
    if not m:
        return None
    num = float(m.group(1))
    suffix = m.group(2) or ''
    # 双字母后缀（nF/pF/uF/mF/kF/MF/GF）取首字母为数量级；单字母保持原义
    unit = suffix[0] if suffix else ''
    if len(suffix) == 2 and suffix[1] in 'Ff':
        unit = suffix[0]        # nF→n, pF→p, uF→u, mF→m, kF→k, MF→M
    return num, unit


def to_ohms(parsed):
    """(num, unit) → 欧姆（电阻值）"""
    if not parsed:
        return None
    num, unit = parsed
    mult = _UNIT_MULT.get(unit, 1.0)
    return num * mult


def to_farads(parsed):
    """(num, unit) → 法拉（电容值）"""
    if not parsed:
        return None
    num, unit = parsed
    mult = _UNIT_MULT.get(unit, 1.0)
    return num * mult


# ===== 元件类型判定 =====

def classify_component(ref, lib_id=None):
    """根据 KiCad Reference 前缀（+ lib_id 符号名）判定元件类型。
    常见前缀：R=电阻 C=电容 L=电感 U=IC Q=MOSFET/晶体管 D=二极管
    """
    if not ref:
        return 'unknown'
    prefix = re.match(r'^[A-Za-z]+', ref)
    if not prefix:
        return 'unknown'
    p = prefix.group(0).upper()
    mapping = {
        'R': 'resistor',
        'C': 'capacitor',
        'L': 'inductor',
        'U': 'ic',
        'Q': 'transistor',
        'D': 'diode',
        'LED': 'led',
        'Y': 'crystal',
        'J': 'connector',
        # 新版 KiCad / 第三方库常见前缀
        'S': 'synapse',     # Tarski 等突触子符号（S1..Sn，值即权重电阻）
        'SW': 'switch',
        'H': 'mechanical',
        'A': 'module',
        'IC': 'ic',
    }
    t = mapping.get(p, 'unknown')
    # lib_id 符号名辅助判定（如 sub-modules:Neuron → neuron）
    if lib_id:
        sym = lib_id.split(':')[-1].lower()
        if 'neuron' in sym:
            t = 'neuron'
        elif 'synapse' in sym:
            t = 'synapse'
        elif 'comparator' in sym or 'opamp' in sym or 'op_amp' in sym:
            t = 'comparator'
        elif 'resistor' in sym or sym.startswith('r_'):
            t = 'resistor'
        elif 'capacitor' in sym or 'cap' in sym:
            t = 'capacitor'
    return t


# ===== 语义名识别（S11：对 Tarski 等语义化命名电路的精确提取）=====
#
# 启发式（最大 R × 最小 C）在语义化命名的电路上会选错元件对
# （如 Tarski: R_top 8.2M × C_reset 7pF ≠ τ）。语义名优先。

def _has_any(text, keys):
    t = (text or '').lower()
    return any(k in t for k in keys)


def find_semantic(components, r_keys, c_keys):
    """按语义键名找 (R, C) 配对。返回 ((r_ref, r_str, ohms), (c_ref, c_str, farads)) 或 None。"""
    r_hit = next((x for x in components
                  if x['type'] == 'resistor' and x['value']
                  and _has_any(x['ref'] + ' ' + str(x['value']), r_keys)), None)
    c_hit = next((x for x in components
                  if x['type'] == 'capacitor' and x['value']
                  and _has_any(x['ref'] + ' ' + str(x['value']), c_keys)), None)
    if r_hit and c_hit:
        rp = parse_value(r_hit['value'])
        cp = parse_value(c_hit['value'])
        ro, cf = to_ohms(rp), to_farads(cp)
        if ro and cf:
            return ((r_hit['ref'], r_hit['value'], ro), (c_hit['ref'], c_hit['value'], cf))
    return None


def find_semantic_pair(components, hi_keys, lo_keys):
    """按语义键名找分压电阻对 (R_top, R_bottom)。"""
    hi = next((x for x in components
               if x['type'] == 'resistor' and x['value']
               and _has_any(x['ref'] + ' ' + str(x['value']), hi_keys)
               and not _has_any(x['ref'] + ' ' + str(x['value']), lo_keys)), None)
    lo = next((x for x in components
               if x['type'] == 'resistor' and x['value']
               and _has_any(x['ref'] + ' ' + str(x['value']), lo_keys)), None)
    if hi and lo and hi['ref'] != lo['ref']:
        ro_h, ro_l = to_ohms(parse_value(hi['value'])), to_ohms(parse_value(lo['value']))
        if ro_h and ro_l:
            return ((hi['ref'], hi['value'], ro_h), (lo['ref'], lo['value'], ro_l))
    return None


# ===== .kicad_sch 解析 =====

# 匹配 S 表达式里的元件定义：(comp "R17" ...)
# 非贪婪地匹配内部的 (property "Value" "xxx") 和 (property "Reference" "xxx")
_COMP_RE = re.compile(r'\(comp\s+"([^"]+)"\s*(.*?)\)', re.DOTALL)
_PROP_RE = re.compile(r'\(property\s+"([^"]+)"\s+"([^"]+)"\s*\)')


def extract_components(sch_text):
    """从 .kicad_sch 文本里提取所有元件列表。
    返回 [{ref, value, type}]。找不到元件返回空列表。
    """
    components = []
    # KiCad 新版 2023+ 可能把 comp 拆成多行，逐段处理
    # 先把所有换行换成空格以便单行匹配（但保留 "..." 字符串内部的换行？不，KiCad 的值不会跨行）
    flat = sch_text.replace('\r', ' ').replace('\n', ' ')
    # 用正则找出每个 (comp "..." ...) 块
    # 注意：不能简单用 DOTALL 匹配整个 comp 块，因为内部嵌套 property 也有 ')'
    # 改为逐字符扫描，维护括号深度
    idx = 0
    while idx < len(flat):
        # 找 "(comp" 起始
        pos = flat.find('(comp', idx)
        if pos < 0:
            break
        # 从此处开始做括号匹配，找到 comp 块的完整范围
        depth = 0
        start = pos
        in_string = False
        i = pos
        while i < len(flat):
            c = flat[i]
            if c == '"':
                in_string = not in_string
            elif not in_string:
                if c == '(':
                    depth += 1
                elif c == ')':
                    depth -= 1
                    if depth == 0:
                        i += 1
                        break
            i += 1
        block = flat[start:i]

        # 提取 comp 的引用标识符（紧跟 (comp "..." 之后的字符串）
        m = re.match(r'\(comp\s+"([^"]+)"', block)
        ref = m.group(1) if m else None

        # 提取 property "Value" 和 "Reference"
        props = dict(_PROP_RE.findall(block))
        value = props.get('Value', None)
        if not value:
            value = props.get('value', None)
        reference_prop = props.get('Reference', None)

        ctype = classify_component(ref or reference_prop or '')

        components.append({
            'ref': ref or reference_prop or '?',
            'value': value,
            'type': ctype,
        })

        idx = i
    return components


# ===== 新版 KiCad（20230121+，eeschema/pcbnew 生成）实例解析 =====
#
# 新版格式元件是带 lib_id 的实例块：
#   (symbol (lib_id "sub-modules:Synapse") (at ...) ...
#     (property "Reference" "S1" ...) (property "Value" "10k" ...))
# 库符号定义区是 (symbol "Name" ...)（无 lib_id），扫描时天然区分。
# 电源符号 Reference 形如 "#PWR04" / "#FLG0101"，须跳过。

def _match_block(flat, start):
    """从 start（'(' 处）做括号配对，返回完整块字符串。"""
    depth = 0
    i = start
    in_string = False
    while i < len(flat):
        c = flat[i]
        if c == '"':
            in_string = not in_string
        elif not in_string:
            if c == '(':
                depth += 1
            elif c == ')':
                depth -= 1
                if depth == 0:
                    return flat[start:i + 1]
        i += 1
    return flat[start:]


_SYM_INST_RE = re.compile(r'\(symbol\s+\(lib_id')


def extract_components_modern(sch_text):
    """从新版 .kicad_sch 提取元件实例。返回 [{ref, value, type, lib_id}]。"""
    flat = sch_text.replace('\r', ' ').replace('\n', ' ')
    components = []
    idx = 0
    while True:
        m = _SYM_INST_RE.search(flat, idx)
        if not m:
            break
        block = _match_block(flat, m.start())
        lib = re.match(r'\(symbol\s+\(lib_id\s+"([^"]+)"', block)
        ref = re.search(r'\(property\s+"Reference"\s+"([^"]+)"', block)
        val = re.search(r'\(property\s+"Value"\s+"([^"]*)"', block)
        idx = m.start() + len(block)
        if not ref:
            continue
        r = ref.group(1)
        if r.startswith('#'):        # 电源/标志符号
            continue
        components.append({
            'ref': r,
            'value': val.group(1) if val else None,
            'type': classify_component(r, lib.group(1) if lib else None),
            'lib_id': lib.group(1) if lib else None,
        })
    return components


# ===== 物理参数推导 =====

VCC_DEFAULT = 3.3  # 默认 KiCad 板上用 3.3V 供电


def derive_params(components, vcc=VCC_DEFAULT, divider_vcc=None):
    """从元件列表推导 τ、threshold、reset_level。

    策略（S11 升级）：**语义名优先，启发式回退**。
      τ：优先 (R_leak|leak|tau) × (C_mem|mem|membrane|tau) 语义配对；
          回退最大 R × 最小 C（ss-balance-v1 拓扑启发式）。
      threshold：优先 (R_top|upper|high) / (R_bottom|lower) 语义分压对；
          回退最大两电阻分压。分压轨压 divider_vcc 未指定时只输出分压比。
      reset_level：语义名 reset 相关电路（当前仍缺省 0.0，如实声明）。

    返回 dict：{tau, threshold, threshold_ratio, reset_level, methods, warnings}
    methods: {'tau': {'method': 'semantic'|'heuristic', 'evidence': str}, ...}
    """
    warnings = []
    methods = {}
    result = {'tau': None, 'threshold': None, 'threshold_ratio': None,
              'reset_level': 0.0, 'methods': methods, 'warnings': warnings}

    resistors = []   # [(ref, value_str, ohms)]
    capacitors = []  # [(ref, value_str, farads)]

    for c in components:
        if c['type'] == 'resistor' and c['value']:
            parsed = parse_value(c['value'])
            ohms = to_ohms(parsed)
            if ohms and ohms > 0:
                resistors.append((c['ref'], c['value'], ohms))
        elif c['type'] == 'capacitor' and c['value']:
            parsed = parse_value(c['value'])
            farads = to_farads(parsed)
            if farads and farads > 0:
                capacitors.append((c['ref'], c['value'], farads))

    # --- τ：语义配对优先 ---
    sem = find_semantic(components,
                        r_keys=('leak', 'tau', 'membrane_r', 'r_mem'),
                        c_keys=('mem', 'membrane', 'tau', 'c_mem'))
    if sem:
        (rr, rvs, ro), (cr, cvs, cf) = sem
        tau = ro * cf
        result['tau'] = tau
        methods['tau'] = {'method': 'semantic',
                          'evidence': f'{rr}={rvs} × {cr}={cvs} = {tau*1e3:.4f} ms'}
        print(f"  [τ] 语义配对 {rr}={rvs} × {cr}={cvs} = {tau*1e3:.4f} ms")
    elif resistors and capacitors:
        r_big = max(resistors, key=lambda x: x[2])
        c_small = min(capacitors, key=lambda x: x[2])
        tau = r_big[2] * c_small[2]
        result['tau'] = tau
        methods['tau'] = {'method': 'heuristic',
                          'evidence': f'最大R×最小C: {r_big[0]}={r_big[1]} × {c_small[0]}={c_small[1]} = {tau*1e3:.4f} ms'}
        print(f"  [τ] 启发式（最大R×最小C）{r_big[0]}={r_big[1]} × {c_small[0]}={c_small[1]} = {tau*1e3:.4f} ms")
        warnings.append('τ 由启发式推导（未找到 leak/mem 语义名），请人工确认元件配对')
    else:
        if not resistors:
            warnings.append('未找到电阻元件，无法计算 τ')
        if not capacitors:
            warnings.append('未找到电容元件，无法计算 τ')

    # --- threshold：语义分压对优先 ---
    pair = find_semantic_pair(components,
                              hi_keys=('top', 'upper', 'vth', 'thresh'),
                              lo_keys=('bottom', 'lower', 'divider'))
    if not pair and len(resistors) >= 2:
        r_sorted = sorted(resistors, key=lambda x: x[2], reverse=True)
        pair = ((r_sorted[0][0], r_sorted[0][1], r_sorted[0][2]),
                (r_sorted[1][0], r_sorted[1][1], r_sorted[1][2]))
        methods['threshold'] = {'method': 'heuristic',
                                'evidence': f'最大两电阻分压: {r_sorted[0][0]}={r_sorted[0][1]} / {r_sorted[1][0]}={r_sorted[1][1]}'}
        print(f"  [threshold] 启发式（最大两电阻）{r_sorted[0][0]}={r_sorted[0][1]} + {r_sorted[1][0]}={r_sorted[1][1]}")
        warnings.append('threshold 由启发式推导（未找到 top/bottom 语义名），请人工确认分压对')
    if pair:
        (hr, hvs, ho), (lr, lvs, lo) = pair
        ratio = lo / (ho + lo)
        result['threshold_ratio'] = ratio
        if 'threshold' not in methods:
            methods['threshold'] = {'method': 'semantic',
                                    'evidence': f'{hr}={hvs} / {lr}={lvs} → ratio={ratio:.4f}'}
            print(f"  [threshold] 语义分压对 {hr}={hvs} / {lr}={lvs} → ratio={ratio:.4f}")
        if divider_vcc:
            result['threshold'] = divider_vcc * ratio
            methods['threshold']['evidence'] += f'；×{divider_vcc}V = {result["threshold"]:.4f} V'
            print(f"  [threshold] = {divider_vcc} × {ratio:.4f} = {result['threshold']:.4f} V")
        else:
            warnings.append(f'分压轨压未指定（--divider-vcc），threshold 仅输出分压比 {ratio:.4f}')

    return result


# ===== 主流程 =====

def run(sch_path, output_path=None, vcc=VCC_DEFAULT, divider_vcc=None):
    if not os.path.isfile(sch_path):
        print(f"[错误] 文件不存在: {sch_path}", file=sys.stderr)
        return 2

    print(f"[读取] {sch_path}")
    with open(sch_path, 'r', encoding='utf-8', errors='replace') as f:
        text = f.read()

    # 双格式解析：旧版 (comp ...) 与新版 (symbol (lib_id ...)) 实例
    components = extract_components(text)
    modern = extract_components_modern(text)
    if len(modern) > len(components):
        components = modern
        fmt = 'kicad-20230121+ (symbol/lib_id)'
    elif components:
        fmt = 'legacy (comp)'
    else:
        fmt = '未识别'
    print(f"[格式] {fmt}")
    print(f"[发现] {len(components)} 个元件")
    for c in components:
        print(f"  {c['ref']:12s}  {c['value'] or '(无值)':>12s}  {c['type']}")

    if not components:
        print("[警告] 原理图里没找到任何元件——可能是空壳、纯库定义、或无法识别的格式")
        print("        预期：旧版 (comp \"R17\" ...) 或新版 (symbol (lib_id ...) (property \"Reference\" ...))")

    params = derive_params(components, vcc=vcc, divider_vcc=divider_vcc)

    out = {
        'source': os.path.abspath(sch_path),
        'format': fmt,
        'vcc': vcc,
        'components': [{'ref': c['ref'], 'value': c['value'], 'type': c['type']}
                       for c in components],
        'tau': params['tau'],
        'threshold': params['threshold'],
        'threshold_ratio': params['threshold_ratio'],
        'reset_level': params['reset_level'],
        'methods': params['methods'],
        'warnings': params['warnings'],
    }

    text_out = json.dumps(out, indent=2, ensure_ascii=False)
    print("\n===== aicu_params.json =====")
    print(text_out)

    if output_path:
        with open(output_path, 'w', encoding='utf-8') as f:
            f.write(text_out)
        print(f"\n[写入] {output_path}")
    else:
        # 默认输出到同目录下 aicu_params.json
        default_out = os.path.join(os.path.dirname(os.path.abspath(sch_path)), 'aicu_params.json')
        with open(default_out, 'w', encoding='utf-8') as f:
            f.write(text_out)
        print(f"\n[写入] {default_out}")

    if params['warnings']:
        print("\n[警告]", file=sys.stderr)
        for w in params['warnings']:
            print(f"  · {w}", file=sys.stderr)

    return 0


def main():
    args = sys.argv[1:]
    if not args:
        print("用法: kicad_extract.py <xxx.kicad_sch> [-o aicu_params.json] [--vcc 3.3] [--divider-vcc 5.0]")
        print("  --divider-vcc <V>  指定 threshold 分压供电轨电压（未指定则只输出分压比）")
        return 1

    sch = args[0]
    out = None
    vcc = VCC_DEFAULT
    divider_vcc = None
    i = 1
    while i < len(args):
        if args[i] == '-o' and i + 1 < len(args):
            out = args[i + 1]; i += 2
        elif args[i] == '--vcc' and i + 1 < len(args):
            vcc = float(args[i + 1]); i += 2
        elif args[i] == '--divider-vcc' and i + 1 < len(args):
            divider_vcc = float(args[i + 1]); i += 2
        else:
            print(f"未知参数: {args[i]}", file=sys.stderr)
            return 1

    return run(sch, out, vcc, divider_vcc)


if __name__ == '__main__':
    sys.exit(main())
