// bridge_device.h — QEMU 侧 bridge-device 的公共声明
#ifndef HW_MISC_BRIDGE_DEVICE_H
#define HW_MISC_BRIDGE_DEVICE_H

#include "hw/sysbus.h"
#include "qom/object.h"
#include "qemu/timer.h"

#define TYPE_BRIDGE_DEVICE "bridge-device"
#define BRIDGE_DEVICE(obj) OBJECT_CHECK(BridgeDeviceState, (obj), TYPE_BRIDGE_DEVICE)

/* 三路中断接到 GIC 的输入编号（沿用 L6 已有的 10/11，新增 SPI 用 12） */
#define BRIDGE_TIMER_SPI  10
#define BRIDGE_GPIO_SPI   11
#define BRIDGE_SPI_SPI    12

/*
 * 桥接控制寄存器：位于 0x4000 窗口的最后 16 字节，不属于任何外设。
 * QEMU 设备直接截获，不转发给 SystemC 的地址解码器。
 * 这样"地址解码表"只管外设，"桥本身的控制"另有一个固定入口。
 */
#define BRIDGE_REG_SPI_SIG   0x3FF0u  /* 读：SPI 电平信号快照 */
#define BRIDGE_REG_STATUS    0x3FF4u  /* 读：最近一次 TLM 事务的响应状态 */
#define BRIDGE_REG_RESET     0x3FF8u  /* 写：0 拉低复位，1 释放复位 */
#define BRIDGE_REG_TIME_ADV  0x3FFCu  /* 写：推进 SystemC 时间 N 纳秒 */

typedef struct BridgeDeviceState {
    SysBusDevice parent_obj;

    MemoryRegion mmio;          /* 0x4000 字节的统一 MMIO 窗口 */

    qemu_irq irq[3];            /* [0]=Timer [1]=GPIO [2]=SPI */

    QEMUTimer *sync_timer;      /* 周期性把 SystemC 中断搬进 GIC */
} BridgeDeviceState;

#endif /* HW_MISC_BRIDGE_DEVICE_H */
