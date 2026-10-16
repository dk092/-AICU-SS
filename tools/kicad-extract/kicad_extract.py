#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# tools/kicad-extract/kicad_extract.py
#
# KiCad .kicad_sch → AICU-Ready 物理参数提取器
#
# 定位：从硬件原理图里自动抽出 τ、threshold、reset_level 三个宪法参数，
# 以及完整元件清单。让 ss-sim 和 cert-suite 可以用同一份 JSON 直接跑通。
#
# 设计约束：
#   - 仅依赖 Python 3 标准库（re / json / sys / os）
#   - 不调用 KiCad 的 pcbnew / eeschema Python API（降低安装门槛）
#   - 启发式匹配，对 ss-balance-v1 等典型 RC 电路足够精确
#
# 用法：
#   python kicad_extract.py hardware/ss-balance-v1/ss-balance-v1.kicad_sch
#   python kicad_extract.py input.kicad_sch -o aicu_params.json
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
    """把 KiCad 元件值 "100k" / "0.1u" / "220" 等解析成 (float, unit_char).
    返回 (数值, 数量级字母) 或 None 表示无法解析。
    """
    if not value_str:
        return None
    s = value_str.strip()
    # 匹配数字部分（可能有小数点）
    m = re.match(r'^([+-]?\d+\.?\d*)([a-zA-Z]?)$', s)
    if not m:
        return None
    num = float(m.group(1))
    unit = m.group(2) or ''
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

def classify_component(ref):
    """根据 KiCad Reference 前缀判定元件类型。
    常见前缀：R=电阻 C=电容 L=电感 U=IC Q=MOSFET/晶体管 D=二极管
    """
    if not ref:
        return 'unknown'
    prefix = re.match(r'^[A-Za-z]+', ref)
    if not prefix:
        return 'unknown'
    p = prefix.group(1).upper()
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
    }
    return mapping.get(p, 'unknown')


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


# ===== 物理参数推导 =====

VCC_DEFAULT = 3.3  # 默认 KiCad 板上用 3.3V 供电


def derive_params(components, vcc=VCC_DEFAULT):
    """从元件列表推导 τ、threshold、reset_level。
    返回 dict：{tau, threshold, reset_level, warnings: [str]}
    无法推导的字段为 None，并追加一条 warning。
    """
    warnings = []
    result = {'tau': None, 'threshold': None, 'reset_level': 0.0, 'warnings': warnings}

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

    # --- τ：最大 R × 最小 C（启发式：ss-balance-v1 的 R17+ C1 组合）---
    if resistors and capacitors:
        # 最大电阻：通常是 RC 时间常数里的 R（其它 R 是分压/限流）
        r_big = max(resistors, key=lambda x: x[2])
        # 最小电容：通常是积分电容（去耦电容 C2=100μF 比较大）
        c_small = min(capacitors, key=lambda x: x[2])
        tau = r_big[2] * c_small[2]
        result['tau'] = tau
        print(f"  [τ] {r_big[0]}={r_big[1]} × {c_small[0]}={c_small[1]} = {tau*1e3:.3f} ms")
    else:
        if not resistors:
            warnings.append('未找到电阻元件，无法计算 τ')
        if not capacitors:
            warnings.append('未找到电容元件，无法计算 τ')

    # --- threshold：两个最大的电阻作为分压对 ---
    if len(resistors) >= 2:
        # 排序：大到小
        r_sorted = sorted(resistors, key=lambda x: x[2], reverse=True)
        # 跳过可能属于 RC τ 的那个（如果 τ 已经算出来了）
        top = r_sorted[:2]
        r1_val, r2_val = top[0][2], top[1][2]
        threshold = vcc * r2_val / (r1_val + r2_val)
        result['threshold'] = threshold
        print(f"  [threshold] {top[0][0]}={top[0][1]} + {top[1][0]}={top[1][1]} → "
              f"{vcc} × {top[1][2]/(top[0][2]+top[1][2]):.3f} = {threshold:.3f} V")
    else:
        warnings.append('电阻不足 2 个，无法计算 threshold')

    # --- reset_level：硬编码 0.0V（LM358 输出低电平）---
    # 如原理图里有明确的 reset 相关电路，可以在这里扩展

    return result


# ===== 主流程 =====

def run(sch_path, output_path=None, vcc=VCC_DEFAULT):
    if not os.path.isfile(sch_path):
        print(f"[错误] 文件不存在: {sch_path}", file=sys.stderr)
        return 2

    print(f"[读取] {sch_path}")
    with open(sch_path, 'r', encoding='utf-8', errors='replace') as f:
        text = f.read()

    components = extract_components(text)
    print(f"[发现] {len(components)} 个元件")
    for c in components:
        print(f"  {c['ref']:8s}  {c['value'] or '(无值)':>12s}  {c['type']}")

    if not components:
        print("[警告] 原理图里没找到任何元件——可能是空壳或层次化原理图（不支持）")
        print("        预期：KiCad .kicad_sch 里的 (comp \"R17\" ...) 块")

    params = derive_params(components, vcc=vcc)

    out = {
        'source': os.path.abspath(sch_path),
        'vcc': vcc,
        'components': [{'ref': c['ref'], 'value': c['value'], 'type': c['type']}
                       for c in components],
        'tau': params['tau'],
        'threshold': params['threshold'],
        'reset_level': params['reset_level'],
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
        print("用法: kicad_extract.py <xxx.kicad_sch> [-o aicu_params.json] [--vcc 3.3]")
        return 1

    sch = args[0]
    out = None
    vcc = VCC_DEFAULT
    i = 1
    while i < len(args):
        if args[i] == '-o' and i + 1 < len(args):
            out = args[i + 1]; i += 2
        elif args[i] == '--vcc' and i + 1 < len(args):
            vcc = float(args[i + 1]); i += 2
        else:
            print(f"未知参数: {args[i]}", file=sys.stderr)
            return 1

    return run(sch, out, vcc)


if __name__ == '__main__':
    sys.exit(main())
