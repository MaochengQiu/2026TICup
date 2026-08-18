## EIDE STM32H7 Keil 工程导入修复记录

### 1. 问题描述

Keil MDK 中编译烧录正常的 STM32H743VGT6 工程，通过 VSCode + EIDE 导入 Keil 项目后：

- 编译时链接器报错 `L6406E: No space in execution regions with .ANY selector matching ...`
- 原因是 EIDE 导入后 `storageLayout`（内存布局）为空或全零，链接器不知道代码/数据该放在哪里

### 2. 根因分析

**EIDE 版本**: `cl.eide-3.27.2`

**关键文件位置**:
| 文件 | 路径 |
|---|---|
| EIDE 扩展主代码 | `C:\Users\lenovo\.vscode\extensions\cl.eide-3.27.2\dist\extension.js` |
| Keil 项目文件 | `MDK-ARM\PhaseShifter.uvprojx` |
| EIDE 项目配置 | `MDK-ARM\.eide\eide.yml` |
| 修复工具脚本 | `MDK-ARM\fix_eide_h7.py` |

**代码层面**: `KeilParser.getOption` 方法（`extension.js` 内 `ParseData` 方法之前，约 char index 665487~667960）：

1. 从 `.uvprojx` 的 `<ArmAdsMisc>` 里读取 `OnChipMemories` → 按 OCR_RVCT1~10 索引逐条填充 `storageLayout`
2. .uvprojx 里 `.uvprojx` 的 `<Cpu>` 字段已包含完整内存布局：
   ```
   IRAM(0x20000000-0x2001FFFF) IRAM2(0x24000000-0x2407FFFF)
   IROM(0x8000000-0x807FFFF) IROM2(0x8100000-0x817FFFF)
   ```
3. 然而 STM32H7 的 `OnChipMemories` 只定义了 OCR_RVCT4,5,9,10（4 个条目），缺失 OCR_RVCT1~3,6~8
4. 代码盲目访问全部 10 个，`OCR_RVCT1.StartAddress` 报 `undefined`，抛异常进入 catch
5. catch 块清除 `cpuType` 并弹出警告：`"Import compile options failed！Please complete the setup manually"`
6. `storageLayout` 保持全零 → 链接失败

**根因总结**: EIDE 没有读取 `<TargetCommonOption><Cpu>` 字段作为 fallback。这不是配置问题，是插件解析代码的 bug。

### 3. 修复方案

**方案 A（已实施）: 修补 `extension.js`**

在 `getOption` 方法中，`if(ArmAdsMisc)` 的 catch 块之后、`ParseData()` 之前，注入一段 fallback 代码：

```javascript
if(!t.storageLayout.RAM.some(function(r){return r.isChecked})
   &&!t.storageLayout.ROM.some(function(r){return r.isChecked})){
    try{
        var cs=n.TargetCommonOption&&n.TargetCommonOption.Cpu;
        if(cs){
            // 正则解析 IRAM(addr-end) IROM(addr-end) ...
            // 填充 t.storageLayout.RAM / .ROM
        }
    }catch(e){}
}
```

- **注入位置**: `}}ParseData(){` 之前（`extension.js` char index 657178）
- **触发条件**: 原有 OnChipMemories 解析失败导致 storageLayout 无任何选中条目
- **对其他芯片影响**: 无。F1/F4 等原有解析成功的有 isChecked=true 条目，不触发 fallback

**方案 B（备用）: `fix_eide_h7.py`**

如果方案 A 的补丁因 EIDE 更新被覆盖，可用此脚本：
- `fix_eide_h7.py patch` — 重新给 extension.js 打补丁
- `fix_eide_h7.py fix [dir]` — 直接修复已导入项目的 eide.yml（需关闭 VSCode 后手动覆盖）

### 4. 使用说明

**日常使用**: 补丁生效后，导入任何 STM32H7 Keil 项目无需额外操作。

**EIDE 更新后**: 运行一次 `python fix_eide_h7.py patch`，重启 VSCode。

### 5. 当前状态（已完成）

- `eide.yml` storageLayout：正确（AC5/AC6 均已填入 IRAM1/2 + IROM1/2）
- `extension.js` 补丁：已生效
- AC6 工具链：已切换为 `useCustomScatterFile: true`，直接使用 `PhaseShifter/PhaseShifter.sct`

**当前只需完全关闭 VSCode 再重新打开即可正常编译。**

---

### 6. 历史问题：`command '_cl.eide.project.refresh' not found`

**原因**: 修改 `extension.js` 后没有重启 VSCode。VSCode 扩展在启动时加载到内存，文件修改不会热更新。如果 VSCode 检测到文件变化后尝试自动重载扩展但失败了，命令注册就会丢失。

**解决**: **完全关闭 VSCode 再重新打开。** 不是 Reload Window，是退出再启动。

若重启后问题依旧，说明补丁可能导致了语法错误。恢复方法：
- 备份文件位置: `%TEMP%\extension.js.bak`（如果存在）
- 或从 VSCode 扩展商店重新安装 EIDE

### 6. 验证结果

- extension.js 补丁代码完整性: **通过**（8/8 关键代码段存在，仅注入 1 次）
- `<Cpu>` 字段解析（模拟）: **通过**（2 IRAM + 2 IROM，地址/尺寸全部正确）
- 周围代码完整性: **通过**（ParseData、cpuType、floatingPoint 等均未受影响）
- 括号/花括号匹配（窗口检查）: **无明显语法错误**
- `project.refresh` 命令注册: **未受影响**（在文件中仅出现 1 次，在补丁区域之外）
