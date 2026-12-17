# Windows 实际烧录记录

日期：2026-11-12（America/Chicago）。用户明确授权烧录 FIXED_DUTY。没有通过软件启动 PWM。

- 工具：便携 xPack OpenOCD v0.12.0-7；使用 ST-LINK SWD。
- 设备：STLINK V3J16M9；目标 IDCODE `0x20036469`，STM32G47/G48xx，512 KiB Flash，双 bank，RDP level 0。
- 实测目标电压：约 3.30 V。
- 固件：`build/FIXED_DUTY/final_project.hex`，对应 BIN 大小 7292 字节。
- HEX SHA-256：`3e774db401c228dddfc607254da35b44bbab1f581306971304a49af606bcc322`。
- OpenOCD 结果：`Programming Finished`、`Verified OK`、`Resetting Target`，退出码 0。
- 烧录日志位于 Windows 导入压缩包内的 `build/FIXED_DUTY/flash_openocd.log`。

复位启动后，通过 SWD 短暂暂停 CPU，读取状态后恢复运行：

| 项目 | 读数 | 含义 |
|---|---|---|
| initialized | 1 | 初始化完成 |
| g_control_debug.mode | 1 | FIXED_DUTY |
| g_control_debug.state | 0 | CONTROL_IDLE |
| g_control_debug.fault | 0 | 无故障 |
| GPIOA_MODER | 0xab55f7ff | PA8–PA11 均为 GPIO output |
| GPIOA_ODR | 0 | PA8–PA11 输出低电平 |
| HRTIM_OENR | 0 | HRTIM 输出未使能 |

启动检查日志位于 Windows 导入压缩包内的 `build/FIXED_DUTY/boot_check_openocd.log`。状态变量地址从本次 ELF 的符号表取得，不能假定后续构建中保持不变。

现在按 B1 可启动默认固定 duty PWM，再按 B1 停止。PWM 波形、死区和实际电压闭环仍需用户在实验室验证。SINGLE_VOLTAGE_PI 和 DUAL_VOLTAGE_PI 本次没有烧录到板上。

原 Windows 验证直接调用 OpenOCD。macOS 的烧录命令见 [README](../README.md#通过-st-link-烧录)。
