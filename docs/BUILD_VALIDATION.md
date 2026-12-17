# 构建与验证记录

## macOS 迁移验证

2026-11-18 在 Apple Silicon 上使用 Arm GNU Toolchain 13.3.Rel1、CMake 4.4.1 和 Ninja 1.11.1 完成三个配置的全新构建。三个配置的 BIN 和 HEX 均与 Windows 导入版本逐字节一致。Apple Clang 主机 PI 测试、启动向量检查和 ELF 符号检查均通过。

```sh
./build.sh ALL
./tools/test.sh
/usr/bin/python3 tools/validate_ioc.py
```

当前 ELF 校验记录由 `./tools/test.sh` 写入 `build/verification.json`。macOS CubeMX 针脚导出检查通过，原 `.ioc` 的哈希保持一致。该版本仍报告下文记录的 RIF 诊断，结果见 `build/ioc_verification.json`。

## Windows 原始验证

验证日期：2026-11-12（America/Chicago）。目标芯片 STM32G474RET6，板型 NUCLEO-G474RE。下文记录编译和算法检查；后续已实际烧录 FIXED_DUTY 并验证启动关闭状态，记录见 `FLASH_VALIDATION.md`。尚未测量波形或验证实际功率级闭环稳定性。

## 工具与依赖

- xPack Arm GNU GCC 13.3.1，Cortex-M4F / FPv4-SP-D16 / hard-float。
- C11，`-O2 -g3 -Wall -Wextra -Werror`，链接垃圾回收，保留 map 和 stack-usage 文件。
- ST `stm32g4xx-hal-driver` v1.2.7、ST `cmsis-device-g4` v1.2.5、Arm CMSIS 5.9.0 Core headers。
- 下载地址与 SHA-256 固定在 `tools/bootstrap_download.py`，第三方源文件及其许可证保存在 Drivers 下。
- CubeMX 6.18.1 本地安装用于 `.ioc` 载入和引脚表导出；未执行完整代码再生成。原 `.ioc` 的 EWARM 目标保留，未进行 IAR 编译。

## 三个实际交叉编译结果

| 编译配置 | 结果 | Flash 镜像字节数 | 链接占用 RAM 字节数 |
|---|---|---:|---:|
| FIXED_DUTY | PASS | 7292 | 4952 |
| SINGLE_VOLTAGE_PI | PASS | 12184 | 5088 |
| DUAL_VOLTAGE_PI | PASS | 12284 | 5088 |

RAM 数字包含 4 KiB 预留栈和 512 字节预留堆；SRAM 使用范围为连续 96 KiB SRAM1+SRAM2，未使用独立的 32 KiB CCM。原 ELF SHA-256 保存在 Windows 导入压缩包内的 `build/verification.json`。

## 已执行的检查

1. 三种模式实际编译和链接，生成各自的 ELF、HEX、BIN、MAP；警告作为错误处理。
2. 检查二进制初始栈指针为 `0x20018000`，Reset_Handler 位于 Flash 且 Thumb 位正确。
3. 检查 `Control_Init`、`Control_Start`、`Control_Stop`、SysTick 入口确实存在于最终 ELF。
4. 固定 duty ELF 没有 ADC 初始化及 PI 符号；两个 PI ELF 含 ADC1_2 强中断处理函数，并核对其向量表条目。
5. 主机编译执行同一份 `voltage_pi.c`，覆盖单相/双相两套参数、软启动中点、上下限、长期饱和后积分保持、反向恢复、重新启动及 NaN/无穷配置拒绝。
6. 核对默认计数：PER=54400、半周期=27200、DTR=DTF=272，以及寄存器范围。
7. CubeMX 实际载入 `.ioc` 并导出 pinout，检查 PA8/9/10/11 低电平 GPIO 预留、PA0 analog、PC13 input。原日志可在 Windows 导入压缩包内的 `build/ioc_validation.log` 找到。

CubeMX 6.18.1-RC2 会报告其合成的 `VP_RIF_VS_RIF1` 不适用于当前 MCU。该引脚不在正式 `.ioc` 中。验证脚本只让 CubeMX 操作副本，核对源 `.ioc` 哈希不变；正式文件中 IP 数量修正为实际四个。该工具兼容性诊断不能视作完整再生成回归已通过。

原 Windows 主机 GCC 来自 Strawberry 安装。主机算法测试不模拟 HRTIM、ADC、门极驱动器或真实功率级，不能替代示波器、ADC 标定和闭环上机测试。HRTIM 生效边界与脉冲宽度已按寄存器机制实现，实际硬件时序仍由实验室测量确认。
