# 电赛小车底板与驱动程序

基于嘉立创天猛星 MSPM0G3507 核心板和 TB6612 双路电机驱动模块的两轮小车底板。板子尺寸为 **100 × 75 mm**，所有器件都在正面，背面印有引脚表。左右电机和编码器通过两个 PH2.0 六针插座连接，无需另接电机驱动板。

**固件只包含底层驱动和最小启动入口。** 上电后初始化板级外设和毫秒时基，将电机输出置零，然后等待中断。仓库不含整车自检、PID 控制、自动循迹、比赛任务、遥测和远程调参程序。

| 正面 · 模块与电源标识 | 背面 · 接线速查 |
| :---: | :---: |
| [![正面丝印预览](docs/Front.png)](docs/Front.png) | [![背面丝印预览](docs/Back.png)](docs/Back.png) |

## 快速开始

| 需要做什么 | 文件 |
| --- | --- |
| 查看或修改原理图和 PCB | [立创 EDA 专业版工程](Hardware/Car_TB6612_R1.epro2)，打开 Board2 下的 PCB2 |
| 查看制板数据 | [R1 Gerber 压缩包](Hardware/Gerber_Car_TB6612_R1.zip) |
| 接线和查引脚 | [接线说明](docs/wiring.md) · [焊盘网络表](Hardware/Pinout.csv) · [固件引脚核对表](Hardware/CCS_Pin_Check.csv) |
| 导入 CCS 和使用驱动 | [固件说明](Firmware/README.md) · [CCS 工程](Firmware/Car_TB6612_R1) · [最小入口](Firmware/Car_TB6612_R1/main.c) |
| 修改丝印 | [生成脚本](tools/rebuild.py) · [丝印位置表](Hardware/Silk.csv) |

**接线时请留意供电顺序。** H1 第 1 脚为 5V，第 2 脚为 3V3。FPC1 第 13 脚和循迹 I²C 接口使用 3.3 V。两路舵机使用 5 V，控制信号分别接 PA28、PA31。JY61P 和 JY901 在这块底板上使用相同的串口接法，模块 RX 接 PA10，TX 接 PA11。

## 设计来源与验证

原版 PCB 由作者手工设计，程序最初来自 [Torris-Yin](https://github.com/Torris-Yin) 的 [mspm0-modules](https://github.com/Torris-Yin/mspm0-modules)，作者在此基础上手工完成了小车程序的开发和硬件适配。比赛结束后，在准备开源时使用 AI 辅助整理，包括找回历史工程、优化丝印、核对引脚、剥离应用代码、调整驱动和编写文档。

R1 以实际打样的正装版为基础，保留 40 个安装位、607 段走线和 13 个过孔。对比原打样包，只有顶面和底面丝印文件发生变化。优化版固件已通过 CCS 完整构建，核对了 39 项引脚映射。预览图由板层数据生成。新版尚未完成立创 EDA 导入复查、完整 DRC 和实车联调，制板前请自行复核。

## 许可与致谢

原创硬件采用 [CERN-OHL-P-2.0](Hardware/LICENSE)，原创固件采用 [MIT](Firmware/LICENSE)。上游代码、字库和第三方器件库保留原有权利和许可，详见 [来源与授权范围](NOTICE.md)。
