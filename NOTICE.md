# 来源与授权范围

Copyright © 2026 jasonren05

原版 PCB 设计与小车程序的手工开发由项目作者完成。程序以 [Torris-Yin](https://github.com/Torris-Yin) 的 [MSPM0 Modules](https://github.com/Torris-Yin/mspm0-modules) 为基础。AI 在开源整理阶段参与工程比对、丝印重排、驱动裁剪和适配、编译检查及文档制作。

- Hardware 目录下作者原创的硬件设计、布局、走线和丝印按 [CERN-OHL-P-2.0](Hardware/LICENSE) 发布。硬件源文件见 [项目主页](https://github.com/jasonren05/DianSai-XiaoChe-MSPM0G3507)。器件符号、封装、模型及第三方资料的权利归原作者所有。
- Firmware 目录中的作者原创代码以及 tools 中的丝印脚本采用 [MIT](Firmware/LICENSE)。此许可仅覆盖项目作者有权许可的部分。
- Torris-Yin 的上游仓库未见明确的统一许可证。项目沿用其模板和部分模块代码，包括 OLED 点阵字库。请勿将本项目的 MIT 许可视作上游授权。使用或再分发相关部分前请向上游确认许可范围。
- main.c 保留 Texas Instruments 的版权及许可声明。TI SDK、SysConfig 和编译器需另行安装。
- VL53L1X 寄存器配置源自 STMicroelectronics 的 VL53L1X Ultra Lite Driver，见驱动文件头及 [BSD-3-Clause 条款](Firmware/BSD-3-Clause.txt)。

Hardware/source 中保存的是供丝印脚本重建使用的历史设计输入。公开用的 EDA 副本已替换个人账号元数据。日常使用请以 Hardware 目录顶层的 R1 版本为准。
