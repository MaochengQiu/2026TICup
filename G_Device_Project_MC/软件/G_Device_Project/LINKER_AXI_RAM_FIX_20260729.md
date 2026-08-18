\
# L6406E / L6407E RAM 链接错误修复

## 原错误

```
L6406E: No space in execution regions with .ANY selector
L6407E: Sections of aggregate size 0x47b24 bytes could not fit
```

工程包含约 293 KB 的 FFT、采样和显示缓冲区。uVision 自动生成的
scatter 文件没有正确提供 512 KB AXI SRAM 执行区域，因此 `.bss`、
`.data`、栈、堆以及 `.ram_d2` 无法放置。

## 当前内存布局

- Flash Bank1：`0x08000000`，大小 `0x00080000`
- AXI SRAM：`0x24000000`，大小 `0x00080000`
- Flash Bank2/IROM2：关闭

活动 scatter 文件：

```
MDK-ARM/G_Device_Project_AXI.sct
```

## 编译步骤

1. 关闭原来已经打开的工程。
2. 解压本修复包，重新打开 `MDK-ARM/G_Device_Project.uvprojx`。
3. 打开 `Options for Target -> Linker`，确认：
   - `Use Memory Layout from Target Dialog` 未勾选；
   - Scatter File 为 `.\G_Device_Project_AXI.sct`。
4. 执行 `Project -> Rebuild all target files`。
5. 编译成功后再 Download。
