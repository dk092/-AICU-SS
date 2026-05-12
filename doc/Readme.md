5/12更新说明，v0.0.1

## 1. 高层摘要 (TL;DR)

- **影响范围:** 🟡 **中等** - 重构硬件抽象层(HAL)接口定义，新增项目文档和硬件设计文件框架
- **关键变更:**
  - ✅ 删除 `hal/aicu_hal.h`，迁移至 `specs/aicu_bal.h`
  - ✅ 扩展神经元配置结构体，支持双阈值机制（高/低阈值）
  - ✅ 新增硬件抽象接口：通道选择、膜电位读取、复位功能
  - 📁 新增10个项目结构文件（文档、固件、硬件设计）

***

## 2. 可视化概览 (代码与逻辑映射)

```mermaid
graph TD
    subgraph "删除的文件"
        A["hal/aicu_hal.h<br/>被删除"]
    end
    
    subgraph "新增的文件"
        B["specs/aicu_bal.h<br/>新HAL接口定义"]
        C["doc/Readme.md<br/>空文件"]
        D["doc/SchematicDiagram.md<br/>空文件"]
        E["firmware/CMakeLists.txt<br/>构建配置"]
        F["firmware/aicu_bal.c<br/>固件实现"]
        G["hardware/ss-balance-v1/*<br/>硬件设计文件"]
        H["specs/aicu_features.h<br/>特性定义"]
    end
    
    subgraph "数据结构变更"
        I["aic_neuron_cfg<br/>结构体扩展"]
    end
    
    subgraph "接口变更"
        J["aic_hal_init()<br/>初始化"]
        K["aic_hal_select_channel()<br/>新增"]
        L["aic_hal_read_membrane()<br/>新增"]
        M["aic_hal_check_spike()<br/>保留"]
        N["aic_hal_reset()<br/>新增"]
        O["aic_hal_feed_input()<br/>删除"]
    end
    
    A -->|迁移重构| B
    B --> I
    B --> J
    B --> K
    B --> L
    B --> M
    B --> N
    
    style A fill:#ffcdd2,color:#b71c1c
    style B fill:#c8e6c9,color:#1a5e20
    style I fill:#bbdefb,color:#0d47a1
    style J fill:#fff3e0,color:#e65100
    style K fill:#fff3e0,color:#e65100
    style L fill:#fff3e0,color:#e65100
    style M fill:#fff3e0,color:#e65100
    style N fill:#fff3e0,color:#e65100
```

***

## 3. 详细变更分析

### 3.1 硬件抽象层重构 (HAL Layer Refactoring)

#### 组件名称: `aicu_hal.h` → `aicu_bal.h`

**变更说明:**

- 将硬件抽象层接口定义从 `hal/` 目录迁移至 `specs/` 目录
- 文件名从 `aicu_hal.h` 变更为 `aicu_bal.h`（bal = balance，天平）
- 优化了接口设计，增加了多通道支持和更精细的控制能力

**数据结构变更表:**

| 字段名              | 原定义                  | 新定义                     | 变更说明                 |
| :--------------- | :------------------- | :---------------------- | :------------------- |
| `tau`            | `float tau;`         | `float tau;`            | RC时间常数（秒），保持不变       |
| `threshold`      | `float threshold;`   | ❌ 已删除                   | 单阈值机制                |
| `threshold_high` | -                    | `float threshold_high;` | ✅ 新增高阈值（V），对应"第一次称量" |
| `threshold_low`  | -                    | `float threshold_low;`  | ✅ 新增低阈值（V），对应"第二次称量" |
| `reset_level`    | `float reset_level;` | `float reset_level;`    | 复位电平（V），保持不变         |

**接口函数变更表:**

| 函数名                        | 状态       | 参数                                 | 返回值     | 说明       |
| :------------------------- | :------- | :--------------------------------- | :------ | :------- |
| `aic_hal_init()`           | ✅ 保留     | `const struct aic_neuron_cfg *cfg` | `void`  | 初始化神经元配置 |
| `aic_hal_feed_input()`     | ❌ 删除     | `float voltage`                    | `void`  | 原输入电压接口  |
| `aic_hal_select_channel()` | ✅ **新增** | `uint8_t channel`                  | `void`  | 选通0-7路通道 |
| `aic_hal_read_membrane()`  | ✅ **新增** | -                                  | `float` | 读取膜电位电压  |
| `aic_hal_check_spike()`    | ✅ 保留     | -                                  | `int`   | 检查是否触发脉冲 |
| `aic_hal_reset()`          | ✅ **新增** | -                                  | `void`  | 复位功能     |

**关键代码片段 (Source:** **`specs/aicu_bal.h`):**

```c
// ========== 天平寻宝神经元配置 ==========
struct aic_neuron_cfg {
    float tau;              // RC时间常数 (秒)
    float threshold_high;   // 高阈值 (V)，对应"第一次称量"
    float threshold_low;    // 低阈值 (V)，对应"第二次称量"
    float reset_level;      // 复位电平 (V)
};

// ========== 硬件抽象接口 ==========
void aic_hal_init(const struct aic_neuron_cfg *cfg);
void aic_hal_select_channel(uint8_t channel);  // 选通0-7路
float aic_hal_read_membrane(void);             // 读取膜电位电压
int aic_hal_check_spike(void);                 // 检查是否触发脉冲
void aic_hal_reset(void);                      // 复位
```

***

### 3.2 项目结构文件新增

#### 文档文件 (Documentation)

| 文件路径                      | 状态   | 说明          |
| :------------------------ | :--- | :---------- |
| `doc/Readme.md`           | ✅ 新增 | 项目主文档（当前为空） |
| `doc/SchematicDiagram.md` | ✅ 新增 | 原理图文档（当前为空） |

#### 固件文件 (Firmware)

| 文件路径                      | 状态   | 说明                |
| :------------------------ | :--- | :---------------- |
| `firmware/CMakeLists.txt` | ✅ 新增 | CMake构建配置文件（当前为空） |
| `firmware/aicu_bal.c`     | ✅ 新增 | 天平寻宝固件实现（当前为空）    |

#### 硬件设计文件 (Hardware Design)

| 文件路径                                             | 状态   | 说明                |
| :----------------------------------------------- | :--- | :---------------- |
| `hardware/ss-balance-v1/BOM.md`                  | ✅ 新增 | 物料清单（当前为空）        |
| `hardware/ss-balance-v1/schematic.md`            | ✅ 新增 | 原理图说明（当前为空）       |
| `hardware/ss-balance-v1/ss-balance-v1.kicad_pcb` | ✅ 新增 | KiCad PCB文件（当前为空） |
| `hardware/ss-balance-v1/ss-balance-v1.kicad_pro` | ✅ 新增 | KiCad项目文件（当前为空）   |
| `hardware/ss-balance-v1/ss-balance-v1.kicad_sch` | ✅ 新增 | KiCad原理图文件（当前为空）  |

#### 规格文件 (Specifications)

| 文件路径                    | 状态   | 说明           |
| :---------------------- | :--- | :----------- |
| `specs/aicu_features.h` | ✅ 新增 | 特性定义文件（当前为空） |

***

## 4. 影响与风险评估

### ⚠️ 破坏性变更 (Breaking Changes)

1. **文件路径变更**
   - **影响:** 所有引用 `hal/aicu_hal.h` 的代码需要更新为 `specs/aicu_bal.h`
   - **建议:** 全局搜索替换 `#include "hal/aicu_hal.h"` → `#include "specs/aicu_bal.h"`
2. **接口函数删除**
   - **影响:** `aic_hal_feed_input(float voltage)` 函数已被移除
   - **建议:** 检查是否有代码调用此函数，需要迁移到新的接口模式
3. **数据结构变更**
   - **影响:** `aic_neuron_cfg` 结构体的 `threshold` 字段已删除，新增 `threshold_high` 和 `threshold_low`
   - **建议:** 更新所有初始化该结构体的代码

### ✅ 测试建议

1. **编译测试**
   - 验证所有包含头文件的路径是否正确更新
   - 确认新的头文件能被正确解析
2. **接口兼容性测试**
   - 检查是否有遗留代码调用已删除的 `aic_hal_feed_input()` 函数
   - 验证新增的接口函数（`select_channel`, `read_membrane`, `reset`）是否有对应的实现
3. **配置结构体测试**
   - 确保所有初始化 `aic_neuron_cfg` 的代码都已更新为使用双阈值（`threshold_high` 和 `threshold_low`）

### 📝 后续工作建议

- 📄 填充新增的空文件内容（文档、固件实现、硬件设计）
- 🔧 实现新增的硬件抽象接口函数
- 🧪 编写单元测试验证新的双阈值机制
- 📚 更新项目文档以反映新的架构设计

***

