# 电赛小车底层驱动

将 Car_TB6612_R1 作为现有工程导入 CCS，执行 Clean 和 Build。验证环境使用 CCS 20.2.0、MSPM0 SDK 2.04.00.06、SysConfig 1.24.0 和 TI Arm Clang 4.0.3.LTS。使用其他 SDK 版本时请检查产品关联。建议将工程复制到路径简短的英文工作区构建。

[main.c](Car_TB6612_R1/main.c) 只调用 SYSCFG_DL_init、Motor_Stop、SysTick_Init，然后循环等待中断。它不主动启动传感器采样、通信发送或运动。改引脚时编辑 [SysConfig 源文件](Car_TB6612_R1/mspm0-modules.syscfg)，重新生成配置后对照 [引脚表](../Hardware/CCS_Pin_Check.csv)。

| 驱动 | 入口和用途 |
| --- | --- |
| [电机](Car_TB6612_R1/Drivers/Motor/Motor.h) | Motor_SetRawPwmTargets 直接写左右 PWM，范围为 −800 至 800。Motor_Stop 将两路置零。无速度控制器 |
| [编码器与中断](Car_TB6612_R1/Drivers/INTERRUPT/interrupt.c) | Speed_Init 启用编码器计数和 20 ms 定时采样。Current_Speed_Left、Current_Speed_Right 以 ticks/s 表示，保留物理方向 |
| [惯导](Car_TB6612_R1/Drivers/WIT/wit.h) | WIT_Init 启用 UART0 DMA 接收，解析传感器帧并更新 wit_data。JY61P 与 JY901 接法相同 |
| [灰度模块](Car_TB6612_R1/Drivers/TrackingModuleIIC/trackingiic.h) | trackSensorInit 和 trackSensorUpdate 读取原始位图。支持 12 路 I²C、8 路 I²C、8 路 GPIO，不计算转向量 |
| [舵机](Car_TB6612_R1/Drivers/Servo/servo.h) | Servo_Init 启动 PWM 并设置初始角度。Servo_SetAngle 和 Servo1_SetAngle 分别控制两路，接舵机前请核对行程 |
| [OLED](Car_TB6612_R1/Drivers/OLED_Hardware_I2C/oled_hardware_i2c.h) | 显示初始化和绘制接口，不包含整车界面 |
| [光电输入](Car_TB6612_R1/Drivers/PhotoelectricSpeed/photoelectric_speed.h) | 读取 PB12、PB13 并记录边沿数，不计算物体速度，不联动蜂鸣器 |
| [激光测距](Car_TB6612_R1/Drivers/Laser/vl53l1x.h) | VL53L1X_Init 初始化，VL53L1X_Task 轮询器件和更新测量值 |
| [通信](Car_TB6612_R1/Drivers/Communication) | UART0、UART1 目录保留定长帧 DMA 收发驱动，分别对应硬件 UART3、UART1。UART2 目录提供 H9 收发及 ZDT 设备协议接口 |

H9 的 PA24 支持 UART2 硬件接收，PB25 没有硬件 UART2 发送功能。软件发送依赖 1 ms SysTick，115200 波特率下每个字节屏蔽中断约 87 μs，可能漏计高速编码器边沿。该接口未做实测，双轮 TB6612 不依赖它。

原车程序由作者在 Torris-Yin 的模块工程基础上手工开发，开源期间由 AI 辅助整理为驱动工程。[许可和来源](../NOTICE.md)
