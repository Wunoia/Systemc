// sc_bridge.h — QEMU(C) 与 SystemC(C++) 之间唯一的边界，纯 C 接口
#ifndef SC_BRIDGE_H
#define SC_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 生命周期：在 QEMU 设备 realize 时调用一次，内部启动 SystemC 独立线程 */
void     sc_bridge_init(void);

/* 寄存器通路：addr 是 MMIO 窗口内的偏移，不是绝对物理地址 */
uint32_t sc_bridge_read(uint64_t addr);
void     sc_bridge_write(uint64_t addr, uint32_t data);

/* 时间同步：把 SystemC 仿真时间向前推进 ns 纳秒（阻塞，直到推进完成） */
void     sc_advance_time(uint64_t ns);

/* 复位控制：released=0 拉低 rst_n，released=1 释放复位 */
void     sc_set_reset(int released);

/* 观测 SPI 的纯电平信号：bit0 irq, bit1 dma_req, bit2 cs_n, bit3 sck */
uint32_t sc_get_spi_signals(void);

/* 最近一次 TLM 事务的响应状态：0=OK 1=通用错误 2=地址错误 3=其他 */
uint32_t sc_bridge_last_status(void);

/* 中断：QEMU 轮询取出待注入的 (source, state)，返回 0 表示队列空 */
int      sc_bridge_check_irq(int* out_source, int* out_state);

/* 保留给旧代码的回调注册接口；L6 架构下实际走上面的轮询 */
void     sc_set_irq_callback(void (*cb)(int, bool));

#ifdef __cplusplus
}
#endif

#endif
