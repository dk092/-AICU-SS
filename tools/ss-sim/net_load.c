// tools/ss-sim/net_load.c — 权重文件加载器：实现
//
// 手写极简 JSON 解析器：只支持 FORMAT.md 定义的 v0.2 schema。
// 语法上只接受：对象 {...}、数组 [...]、字符串 "..."、数字、true/false/null。
// 不支持转义字符嵌套、Unicode、浮点科学计数法等极端场景——我们的权重文件里不会出现。
//
// 实现分三层：
//   1. 字符流 parser（char_source）：跳过空白，按字符前进
//   2. 简单值解析：parse_string / parse_number / parse_int
//   3. schema 驱动的装载：ss_net_load 顶层驱动
//
// 错误处理：任何失败 → 返回 -1 并释放已分配内存；调用方看到 -1 即可放弃 net。

#include "net_load.h"

#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- 极简 JSON 字符流 ----

typedef struct {
    const char *src;   // 源字符串（整段 JSON）
    size_t      pos;   // 当前位置
    size_t      len;   // 总长度
} char_source;

static void cs_init(char_source *cs, const char *src) {
    cs->src = src;
    cs->pos = 0;
    cs->len = src ? strlen(src) : 0;
}

static int cs_eof(const char_source *cs) {
    return cs->pos >= cs->len;
}

// 跳过空白（空格、换行、制表）。
static void cs_skip_ws(char_source *cs) {
    while (!cs_eof(cs) && (cs->src[cs->pos] == ' '  ||
                           cs->src[cs->pos] == '\n' ||
                           cs->src[cs->pos] == '\r' ||
                           cs->src[cs->pos] == '\t')) {
        cs->pos++;
    }
}

// 看一眼当前字符（不前进），EOF 返回 '\0'。
static char cs_peek(const char_source *cs) {
    if (cs_eof(cs)) return '\0';
    return cs->src[cs->pos];
}

// 前进一个字符，返回前进前的值；EOF 返回 '\0'。
static char cs_next(char_source *cs) {
    if (cs_eof(cs)) return '\0';
    return cs->src[cs->pos++];
}

// 期望下一个字符是 c；是则前进并返回 1，否则返回 0（不前进）。
static int cs_expect(char_source *cs, char c) {
    cs_skip_ws(cs);
    if (cs_peek(cs) == c) {
        cs->pos++;
        return 1;
    }
    return 0;
}

// ---- 简单值解析 ----

// 解析字符串（去掉引号）。返回 malloc 出来的 C 字符串，失败返回 NULL。
static char *parse_string(char_source *cs) {
    cs_skip_ws(cs);
    if (!cs_expect(cs, '"')) return NULL;

    size_t cap = 32, n = 0;
    char *buf = (char *)malloc(cap);
    if (!buf) return NULL;

    while (!cs_eof(cs)) {
        char c = cs_next(cs);
        if (c == '"') {
            buf[n] = '\0';
            return buf;
        }
        if (c == '\\') {
            // 只处理常见转义
            char esc = cs_next(cs);
            switch (esc) {
                case '"':  c = '"';  break;
                case '\\': c = '\\'; break;
                case '/':  c = '/';  break;
                case 'n':  c = '\n'; break;
                case 't':  c = '\t'; break;
                case 'r':  c = '\r'; break;
                default:   c = esc;  break;  // 未知转义：保留字符
            }
        }
        if (n + 1 >= cap) {
            cap *= 2;
            char *nb = (char *)realloc(buf, cap);
            if (!nb) { free(buf); return NULL; }
            buf = nb;
        }
        buf[n++] = c;
    }
    free(buf);
    return NULL;  // 未闭合的字符串
}

// 解析浮点数。成功写 *out 并返回 1，失败返回 0（不前进）。
static int parse_number(char_source *cs, double *out) {
    cs_skip_ws(cs);
    size_t start = cs->pos;
    if (cs_peek(cs) == '-') cs->pos++;
    if (cs_eof(cs) || !isdigit((unsigned char)cs_peek(cs))) {
        cs->pos = start; return 0;
    }
    while (!cs_eof(cs) && isdigit((unsigned char)cs_peek(cs))) cs->pos++;
    if (cs_peek(cs) == '.') {
        cs->pos++;
        while (!cs_eof(cs) && isdigit((unsigned char)cs_peek(cs))) cs->pos++;
    }
    if (cs_peek(cs) == 'e' || cs_peek(cs) == 'E') {
        cs->pos++;
        if (cs_peek(cs) == '+' || cs_peek(cs) == '-') cs->pos++;
        while (!cs_eof(cs) && isdigit((unsigned char)cs_peek(cs))) cs->pos++;
    }
    if (cs->pos == start) return 0;
    char tmp[64];
    size_t len = cs->pos - start;
    if (len >= sizeof(tmp)) len = sizeof(tmp) - 1;
    memcpy(tmp, cs->src + start, len);
    tmp[len] = '\0';
    *out = atof(tmp);
    return 1;
}

// 解析布尔 / null。返回类型码：'t' / 'f' / 'n'，未匹配返回 0。
static int parse_literal(char_source *cs) {
    cs_skip_ws(cs);
    if (strncmp(cs->src + cs->pos, "true", 4) == 0) { cs->pos += 4; return 't'; }
    if (strncmp(cs->src + cs->pos, "false", 5) == 0) { cs->pos += 5; return 'f'; }
    if (strncmp(cs->src + cs->pos, "null", 4) == 0) { cs->pos += 4; return 'n'; }
    return 0;
}

// ---- 数组元素计数 ----

// 把 cs 停在数组 '[' 上，数出逗号分隔的元素个数（不做完整解析），
// 同时把 cs 前进到数组结束 ']' 之后。返回元素个数；出错返回 -1。
static int skip_array_and_count(char_source *cs) {
    cs_skip_ws(cs);
    if (!cs_expect(cs, '[')) return -1;
    int count = 0;
    cs_skip_ws(cs);
    if (cs_peek(cs) == ']') { cs->pos++; return 0; }  // 空数组
    for (;;) {
        // 跳过任意值（不解析内容，只跳过）
        cs_skip_ws(cs);
        char c = cs_peek(cs);
        if (c == '{') {
            // 跳对象：{ ... }
            if (!cs_expect(cs, '{')) return -1;
            int depth = 1;
            while (depth > 0 && !cs_eof(cs)) {
                char ch = cs_next(cs);
                if (ch == '{') depth++;
                else if (ch == '}') depth--;
                else if (ch == '"') {
                    while (!cs_eof(cs) && cs_next(cs) != '"') {
                        // 跳过引号内的转义
                        if (cs_peek(cs) == '\\') cs_next(cs);
                    }
                }
            }
        } else if (c == '[') {
            int sub = skip_array_and_count(cs);
            if (sub < 0) return -1;
        } else if (c == '"') {
            char *s = parse_string(cs);
            free(s);
            if (!s && !cs_eof(cs)) return -1;
        } else if (c == 't' || c == 'f' || c == 'n') {
            if (!parse_literal(cs)) return -1;
        } else {
            double dummy;
            if (!parse_number(cs, &dummy)) return -1;
        }
        count++;
        cs_skip_ws(cs);
        if (cs_peek(cs) == ',') { cs->pos++; continue; }
        if (cs_peek(cs) == ']') { cs->pos++; break; }
        return -1;
    }
    return count;
}

// ---- 对象字段解析辅助 ----

// 把 cs 停在 '{' 上，返回下一个键名（malloc 字符串），失败返回 NULL。
// 对象字段耗尽（遇到 '}'）时返回 NULL 且**消费掉 '}'**——
// 调用方的元素循环依赖这一点：退出内层键循环后，cs 必须已越过 '}'，
// 否则外层数组循环会把 '}' 当作下一个元素导致解析失败。
static char *next_object_key(char_source *cs) {
    cs_skip_ws(cs);
    if (cs_peek(cs) == ',') { cs->pos++; cs_skip_ws(cs); }
    if (cs_peek(cs) == '}') { cs->pos++; return NULL; }
    char *key = parse_string(cs);
    if (!key) return NULL;
    cs_skip_ws(cs);
    if (!cs_expect(cs, ':')) { free(key); return NULL; }
    return key;
}

// 跳过任意值（与 skip_array_and_count 里的"跳过任意值"逻辑相同）。
static int skip_value(char_source *cs) {
    cs_skip_ws(cs);
    char c = cs_peek(cs);
    if (c == '{') {
        if (!cs_expect(cs, '{')) return -1;
        int depth = 1;
        while (depth > 0 && !cs_eof(cs)) {
            char ch = cs_next(cs);
            if (ch == '{') depth++;
            else if (ch == '}') depth--;
            else if (ch == '"') {
                while (!cs_eof(cs) && cs_next(cs) != '"') {
                    if (cs_peek(cs) == '\\') cs_next(cs);
                }
            }
        }
    } else if (c == '[') {
        return skip_array_and_count(cs) < 0 ? -1 : 0;
    } else if (c == '"') {
        char *s = parse_string(cs);
        free(s);
        if (!s) return -1;
    } else if (c == 't' || c == 'f' || c == 'n') {
        if (!parse_literal(cs)) return -1;
    } else {
        double dummy;
        if (!parse_number(cs, &dummy)) return -1;
    }
    return 0;
}

// ---- 顶层装载 ----

// 默认值（v0.1 兼容：如果 JSON 里没 aicu_cfg，就用这个默认模板）
#define DEFAULT_TAU         0.01f
#define DEFAULT_THRESHOLD   2.0f
#define DEFAULT_RESET       0.0f
#define DEFAULT_UNIT_CUR    100.0f

int ss_net_load(const char *json_path, struct ss_net *net) {
    if (!json_path || !net) return -1;
    memset(net, 0, sizeof(*net));

    // 1. 读文件
    FILE *f = fopen(json_path, "rb");
    if (!f) {
        fprintf(stderr, "[net_load] 无法打开文件: %s\n", json_path);
        return -1;
    }
    fseek(f, 0, SEEK_END);
    long fsize = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsize < 0) { fclose(f); return -1; }
    char *json = (char *)malloc((size_t)fsize + 1);
    if (!json) { fclose(f); return -1; }
    size_t got = fread(json, 1, (size_t)fsize, f);
    json[got] = '\0';
    fclose(f);

    char_source cs;
    cs_init(&cs, json);

    // 2. 顶层必须是对象
    cs_skip_ws(&cs);
    if (!cs_expect(&cs, '{')) {
        fprintf(stderr, "[net_load] 顶层不是 JSON 对象\n");
        free(json); return -1;
    }

    // 3. 预扫描：数出三个数组的元素个数
    int aicu_cfg_count = -1;   // -1 = 未出现
    int neuron_count   = -1;
    int synapse_count  = -1;

    {
        char_source cs_peek = cs;  // 拷贝，用于预扫描
        for (;;) {
            char *key = next_object_key(&cs_peek);
            if (!key) break;  // 到 '}'
            if (strcmp(key, "aicu_cfg") == 0) {
                aicu_cfg_count = skip_array_and_count(&cs_peek);
            } else if (strcmp(key, "neurons") == 0) {
                neuron_count = skip_array_and_count(&cs_peek);
            } else if (strcmp(key, "synapses") == 0) {
                synapse_count = skip_array_and_count(&cs_peek);
            } else {
                skip_value(&cs_peek);   // version 等其它字段直接跳过
            }
            free(key);
            if (aicu_cfg_count < -1 || neuron_count < -1 || synapse_count < -1) {
                break;  // 出错会被主循环发现
            }
        }
        // 注意：预扫描只是数元素个数，cs_peek 已走到文件末尾——主解析
        // 在第 7 步重新 cs_init 从头开始，这里不保留任何位置状态。
    }

    // 4. 神经元数 = neurons 数组长度（若没给就用 aicu_cfg 长度）
    int n_neurons = (neuron_count >= 0) ? neuron_count : aicu_cfg_count;
    if (n_neurons < 0) {
        fprintf(stderr, "[net_load] 缺少 neurons / aicu_cfg，无法确定网络大小\n");
        free(json); return -1;
    }
    if (aicu_cfg_count >= 0 && aicu_cfg_count != n_neurons) {
        fprintf(stderr, "[net_load] 警告：aicu_cfg 长度(%d) != neurons 长度(%d)\n",
                aicu_cfg_count, n_neurons);
    }
    int n_synapses = (synapse_count >= 0) ? synapse_count : 0;

    // 5. 分配内存
    net->neuron_count  = n_neurons;
    net->synapse_count = n_synapses;
    net->neuron_cfgs   = (struct aic_neuron_cfg *)calloc(n_neurons, sizeof(struct aic_neuron_cfg));
    net->synapses      = n_synapses > 0
                         ? (struct ss_syn_node *)calloc(n_synapses, sizeof(struct ss_syn_node))
                         : NULL;
    if (!net->neuron_cfgs) {
        fprintf(stderr, "[net_load] 内存分配失败\n");
        free(json); return -1;
    }

    // 6. 预填默认 aic_neuron_cfg（兼容 aicu_cfg 缺失场景）
    for (int i = 0; i < n_neurons; i++) {
        net->neuron_cfgs[i].tau         = DEFAULT_TAU;
        net->neuron_cfgs[i].threshold   = DEFAULT_THRESHOLD;
        net->neuron_cfgs[i].reset_level = DEFAULT_RESET;
    }

    // 7. 重新从头解析，实际填充字段
    cs_init(&cs, json);
    cs_skip_ws(&cs);
    cs_expect(&cs, '{');

    int filled_aicu_cfg = 0;
    int filled_neurons  = 0;

    for (;;) {
        char *key = next_object_key(&cs);
        if (!key) break;

        if (strcmp(key, "aicu_cfg") == 0) {
            // 数组
            cs_skip_ws(&cs);
            if (!cs_expect(&cs, '[')) { free(key); free(json); return -1; }
            int idx = 0;
            cs_skip_ws(&cs);
            if (cs_peek(&cs) == ']') { cs.pos++; }
            while (cs_peek(&cs) != ']' && !cs_eof(&cs)) {
                cs_skip_ws(&cs);
                if (!cs_expect(&cs, '{')) { free(key); free(json); return -1; }

                struct aic_neuron_cfg cfg;
                if (idx < n_neurons) {
                    cfg = net->neuron_cfgs[idx];   // 默认值起始
                } else {
                    // aicu_cfg 比 neurons 长（畸形文件）：用默认模板，
                    // 避免越界读；下面写入处也有 idx < n_neurons 保护
                    cfg.tau         = DEFAULT_TAU;
                    cfg.threshold   = DEFAULT_THRESHOLD;
                    cfg.reset_level = DEFAULT_RESET;
                    cfg.dt          = 0.001f;
                }
                for (;;) {
                    char *k2 = next_object_key(&cs);
                    if (!k2) break;
                    if (strcmp(k2, "tau") == 0) {
                        double v; parse_number(&cs, &v); cfg.tau = (float)v;
                    } else if (strcmp(k2, "threshold") == 0) {
                        double v; parse_number(&cs, &v); cfg.threshold = (float)v;
                    } else if (strcmp(k2, "reset_level") == 0) {
                        double v; parse_number(&cs, &v); cfg.reset_level = (float)v;
                    } else if (strcmp(k2, "dt") == 0) {
                        double v; parse_number(&cs, &v); cfg.dt = (float)v;
                    } else if (strcmp(k2, "id") == 0) {
                        double v; parse_number(&cs, &v);
                        if ((int)v != idx) {
                            fprintf(stderr, "[net_load] 警告：aicu_cfg[%d].id=%d 与索引不匹配\n", idx, (int)v);
                        }
                    } else {
                        skip_value(&cs);
                    }
                    free(k2);
                }
                // 校验 tau > 0
                if (cfg.tau <= 0.0f) {
                    fprintf(stderr, "[net_load] 错误：aicu_cfg[%d].tau=%g 必须 > 0\n", idx, cfg.tau);
                    free(key); free(json); return -1;
                }
                if (idx < n_neurons) net->neuron_cfgs[idx] = cfg;
                idx++;
                cs_skip_ws(&cs);
                if (cs_peek(&cs) == ',') { cs.pos++; continue; }
            }
            cs_skip_ws(&cs);
            cs_expect(&cs, ']');
            filled_aicu_cfg = 1;
        }
        else if (strcmp(key, "neurons") == 0) {
            // 神经元标签数组：只解析 id 字段，验证完整性（不填充运行时状态）
            cs_skip_ws(&cs);
            if (!cs_expect(&cs, '[')) { free(key); free(json); return -1; }
            int idx = 0;
            cs_skip_ws(&cs);
            if (cs_peek(&cs) == ']') { cs.pos++; }
            while (cs_peek(&cs) != ']' && !cs_eof(&cs)) {
                cs_skip_ws(&cs);
                if (cs_peek(&cs) == '{') {
                    // 跳到 '}'，跳过内部
                    int depth = 1; cs.pos++;
                    while (depth > 0 && !cs_eof(&cs)) {
                        char ch = cs_next(&cs);
                        if (ch == '{') depth++;
                        else if (ch == '}') depth--;
                        else if (ch == '"') {
                            while (!cs_eof(&cs) && cs_next(&cs) != '"')
                                if (cs_peek(&cs) == '\\') cs_next(&cs);
                        }
                    }
                } else {
                    skip_value(&cs);
                }
                idx++;
                cs_skip_ws(&cs);
                if (cs_peek(&cs) == ',') { cs.pos++; continue; }
            }
            cs_skip_ws(&cs);
            cs_expect(&cs, ']');
            filled_neurons = 1;
        }
        else if (strcmp(key, "synapses") == 0) {
            cs_skip_ws(&cs);
            if (!cs_expect(&cs, '[')) { free(key); free(json); return -1; }
            int idx = 0;
            cs_skip_ws(&cs);
            if (cs_peek(&cs) == ']') { cs.pos++; }
            while (cs_peek(&cs) != ']' && !cs_eof(&cs)) {
                cs_skip_ws(&cs);
                if (!cs_expect(&cs, '{')) { free(key); free(json); return -1; }

                struct ss_syn_node sn = { .pre_id = 0, .post_id = 0, .weight = 0, .unit_current = DEFAULT_UNIT_CUR };
                for (;;) {
                    char *k2 = next_object_key(&cs);
                    if (!k2) break;
                    if      (strcmp(k2, "pre")          == 0) { double v; parse_number(&cs, &v); sn.pre_id  = (int)v; }
                    else if (strcmp(k2, "post")         == 0) { double v; parse_number(&cs, &v); sn.post_id = (int)v; }
                    else if (strcmp(k2, "weight")       == 0) {
                        double v; parse_number(&cs, &v);
                        int w = (int)v;
                        if (w > AIC_SYN_WEIGHT_MAX) {
                            fprintf(stderr, "[net_load] 警告：syn[%d].weight=%d 超上限，钳制至 +%d\n",
                                    idx, w, AIC_SYN_WEIGHT_MAX);
                            w = AIC_SYN_WEIGHT_MAX;
                        }
                        if (w < AIC_SYN_WEIGHT_MIN) {
                            fprintf(stderr, "[net_load] 警告：syn[%d].weight=%d 超下限，钳制至 %d\n",
                                    idx, w, AIC_SYN_WEIGHT_MIN);
                            w = AIC_SYN_WEIGHT_MIN;
                        }
                        sn.weight = (int8_t)w;
                    }
                    else if (strcmp(k2, "unit_current") == 0) { double v; parse_number(&cs, &v); sn.unit_current = (float)v; }
                    else if (strcmp(k2, "delay") == 0) { double v; parse_number(&cs, &v); sn.delay = (float)v; }
                    else { skip_value(&cs); }
                    free(k2);
                }

                // 校验 pre/post id
                if (sn.pre_id < 0 || sn.pre_id >= n_neurons ||
                    sn.post_id < 0 || sn.post_id >= n_neurons) {
                    fprintf(stderr, "[net_load] 错误：syn[%d] pre=%d post=%d 神经元 id 越界 (共 %d 个)\n",
                            idx, sn.pre_id, sn.post_id, n_neurons);
                    free(key); free(json); return -1;
                }

                if (idx < n_synapses) net->synapses[idx] = sn;
                idx++;
                cs_skip_ws(&cs);
                if (cs_peek(&cs) == ',') { cs.pos++; continue; }
            }
            cs_skip_ws(&cs);
            cs_expect(&cs, ']');
        }
        else {
            skip_value(&cs);   // version 等未知字段
        }
        free(key);
    }

    free(json);

    if (!filled_neurons && !filled_aicu_cfg) {
        fprintf(stderr, "[net_load] 错误：JSON 里既没有 neurons 也没有 aicu_cfg\n");
        return -1;
    }

    // 8. 创建神经元运行时状态（动态分配 aic_ss_neuron_state — 类型内部定义，
    // 这里通过 malloc 分配足够大小的内存，实际初始化由调用方在 main.c 完成）
    // 注：aic_ss_neuron_state 的 sizeof 在 ss_neuron.c 内部定义，我们只做占位。
    // 为了保持接口干净，这里用一个固定大小的 byte buffer 占位，让调用方自己做转换。
    // 实际生产上可以把 aic_ss_neuron_state 移到共享头文件；此处做一个简化的
    // "由 net_load 分配内存但不初始化" 模式。
    //
    // 为了让 main.c 能跑，我们提供一个独立的 ss_net_init_neurons 辅助函数
    // （在本文件底部实现），调用 ss_neuron.c 里的 aic_ss_neuron_init_state。
    // 调用方只需要 #include "ss_neuron.c" 的内部头——但为了避免 include 循环，
    // 我们让 main.c 在拿到 net 后用 net->neuron_cfgs 自己循环调用 aic_ss_neuron_state
    // 的初始化。这是最干净的分层。

    return 0;
}

void ss_net_free(struct ss_net *net) {
    if (!net) return;
    free(net->neuron_cfgs);
    free(net->synapses);
    // net->neurons 若调用方分配了，调用方负责释放（这里置空避免误用）
    net->neuron_cfgs  = NULL;
    net->synapses     = NULL;
    net->neurons      = NULL;
    net->neuron_count  = 0;
    net->synapse_count = 0;
}

void ss_net_print(const struct ss_net *net) {
    if (!net) return;
    printf("[ss_net] neurons=%d  synapses=%d\n", net->neuron_count, net->synapse_count);
    for (int i = 0; i < net->neuron_count; i++) {
        printf("  neuron[%d]: tau=%.4fs  threshold=%.2fV  reset=%.2fV\n",
               i, net->neuron_cfgs[i].tau, net->neuron_cfgs[i].threshold, net->neuron_cfgs[i].reset_level);
    }
    for (int i = 0; i < net->synapse_count; i++) {
        const struct ss_syn_node *s = &net->synapses[i];
        printf("  synapse[%d]: pre=%d → post=%d  weight=%d  unit_current=%.6f  delay=%.4fs\n",
               i, s->pre_id, s->post_id, s->weight, s->unit_current, s->delay);
    }
}
