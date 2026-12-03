/* main.c — 运行在 QEMU virt(Cortex-A15) 上的 SPI 裸机测试程序
 *
 * 这里的每一次 SPI 寄存器读写都是一次真正的 MMIO 访问：
 *   guest STR/LDR → QEMU MemoryRegionOps → sc_bridge_write/read
 *   → 独立 SystemC 线程 → SCBridgeMulti 地址解码 → spi_controller_top.tgt_socket
 */
typedef unsigned int      uint32_t;
typedef unsigned char     uint8_t;

#define BRIDGE_BASE  0x090C0000u
#define SPI_BASE     (BRIDGE_BASE + 0x3000u)

/* 窗口内的外设寄存器（偏移与 SystemC 侧 common.h 完全一致） */
#define SPI_CR1    (*(volatile uint32_t *)(SPI_BASE + 0x00u))
#define SPI_BRR    (*(volatile uint32_t *)(SPI_BASE + 0x04u))
#define SPI_WIDTH  (*(volatile uint32_t *)(SPI_BASE + 0x08u))
#define SPI_TXDR   (*(volatile uint32_t *)(SPI_BASE + 0x0Cu))
#define SPI_RXDR   (*(volatile uint32_t *)(SPI_BASE + 0x10u))
#define SPI_SR     (*(volatile uint32_t *)(SPI_BASE + 0x14u))
#define SPI_IER    (*(volatile uint32_t *)(SPI_BASE + 0x18u))
#define SPI_DMAER  (*(volatile uint32_t *)(SPI_BASE + 0x1Cu))
#define SPI_CSCR   (*(volatile uint32_t *)(SPI_BASE + 0x20u))

/* 桥接控制寄存器：不属于 SPI，属于桥本身 */
#define BR_SIG     (*(volatile uint32_t *)(BRIDGE_BASE + 0x3FF0u))
#define BR_STATUS  (*(volatile uint32_t *)(BRIDGE_BASE + 0x3FF4u))
#define BR_RESET   (*(volatile uint32_t *)(BRIDGE_BASE + 0x3FF8u))
#define BR_TIME    (*(volatile uint32_t *)(BRIDGE_BASE + 0x3FFCu))

/* SystemC 侧简化 UART，用来打印测试结果 */
#define UARTDR     (*(volatile uint32_t *)(BRIDGE_BASE + 0x00u))
#define UARTFR     (*(volatile uint32_t *)(BRIDGE_BASE + 0x04u))
#define UART_TXFF  (1u << 5)

/* SPI_SR 位定义 */
#define SR_TXE      (1u << 0)
#define SR_RXNE     (1u << 1)
#define SR_TC       (1u << 2)
#define SR_OVR      (1u << 3)
#define SR_TX_FULL  (1u << 5)
#define SR_RX_FULL  (1u << 6)

/* BR_SIG 位定义 */
#define SIG_IRQ     (1u << 0)
#define SIG_DMA     (1u << 1)
#define SIG_CS_HIGH (1u << 2)
#define SIG_SCK     (1u << 3)

static uint32_t g_fail = 0;

/* ---------------- 输出 ---------------- */
static void uart_putc(char c)
{
    while (UARTFR & UART_TXFF) { }
    UARTDR = (uint32_t)(unsigned char)c;
}

static void print(const char *s)
{
    while (*s) uart_putc(*s++);
}

static void print_hex(uint32_t v)
{
    static const char h[] = "0123456789ABCDEF";
    int i;
    print("0x");
    for (i = 7; i >= 0; --i) uart_putc(h[(v >> (i * 4)) & 0xFu]);
}

static void print_line(const char *s)
{
    print(s);
    print("\r\n");
}

#define CHECK(cond, msg)                        \
    do {                                        \
        if (cond) { print("  PASS: "); }        \
        else      { print("  FAIL: "); ++g_fail; } \
        print_line(msg);                        \
    } while (0)

/* ---------------- 桥接辅助 ---------------- */
/* 显式推进 SystemC 仿真时间。没有它，SPI 的 SCK 永远不会翻转。 */
static void advance_ns(uint32_t ns)
{
    BR_TIME = ns;
}

/* 读 SR 会清除 TC/OVR 事件（和 SystemC 基线测试行为一致） */
static int wait_tc(uint32_t max_us)
{
    uint32_t i;
    for (i = 0; i < max_us; ++i) {
        if (SPI_SR & SR_TC) return 1;
        advance_ns(1000);           /* 1 us */
    }
    return 0;
}

int main(void)
{
    uint32_t sr, val, sig, i, tc_cnt, sts;

    print_line("========================================");
    print_line("[GUEST] SPI <-> QEMU <-> SystemC cosim");
    print_line("========================================");

    /* ---- 1. 复位与寄存器读写 ---- */
    print_line("[GUEST] T1: reset and register access");
    BR_RESET = 0;
    sr = SPI_SR;
    print("  SR during reset = "); print_hex(sr); print("\r\n");
    CHECK(sr == 0u, "SR = 0 during reset");
    sig = BR_SIG;
    CHECK((sig & (SIG_IRQ | SIG_DMA)) == 0u, "irq/dma = 0 during reset");
    BR_RESET = 1;
    sr = SPI_SR;
    CHECK((sr & SR_TXE) != 0u, "TX FIFO empty after reset");

    SPI_BRR   = 100u;
    SPI_WIDTH = 8u;
    SPI_IER   = 5u;
    SPI_DMAER = 3u;
    SPI_CSCR  = 2u;
    SPI_CR1   = 8u;
    CHECK(SPI_BRR   == 100u, "BRR readback");
    CHECK(SPI_WIDTH == 8u,   "WIDTH readback");
    CHECK(SPI_IER   == 5u,   "IER readback");
    CHECK(SPI_DMAER == 3u,   "DMAER readback");
    CHECK(SPI_CSCR  == 2u,   "CSCR readback");
    CHECK(SPI_CR1   == 8u,   "CR1 readback");

    /* ---- 2. 错误语义：未知寄存器 → TLM 地址错误 ---- */
    print_line("[GUEST] T2: TLM response status is visible");
    *(volatile uint32_t *)(SPI_BASE + 0x40u) = 1u;   /* SPI 窗口内但未定义 */
    sts = BR_STATUS;
    print("  last TLM status = "); print_hex(sts); print("\r\n");
    CHECK(sts == 2u, "unknown register -> ADDRESS_ERROR");
    SPI_BRR = 100u;
    sts = BR_STATUS;
    CHECK(sts == 0u, "valid register -> OK");

    SPI_IER   = 0u;
    SPI_DMAER = 0u;
    SPI_CSCR  = 0u;
    SPI_CR1   = 8u;

    /* ---- 3. 单帧环回 / FIFO / CS ---- */
    print_line("[GUEST] T3: single frame loopback, FIFO and CS");
    SPI_BRR   = 100u;
    SPI_WIDTH = 8u;
    SPI_CSCR  = 0u;
    SPI_CR1   = 8u;
    SPI_TXDR  = 0x5Au;
    sr = SPI_SR;
    CHECK((sr & SR_TXE) == 0u, "TXE = 0 after TXDR write");
    SPI_CR1 = 9u;
    sig = BR_SIG;
    CHECK((sig & SIG_CS_HIGH) == 0u, "CS asserted (low) during transfer");
    CHECK(wait_tc(60) != 0, "transfer complete");
    sr = SPI_SR;
    CHECK((sr & SR_RXNE) != 0u, "RXNE = 1 after reception");
    val = SPI_RXDR;
    print("  loopback = "); print_hex(val); print("\r\n");
    CHECK(val == 0x5Au, "loopback data = 0x5A");
    sr = SPI_SR;
    CHECK((sr & SR_RXNE) == 0u, "RXNE = 0 after RX read");
    SPI_CR1 = 8u;
    advance_ns(100);
    sig = BR_SIG;
    CHECK((sig & SIG_CS_HIGH) != 0u, "CS released after start cleared");

    /* ---- 4. CPOL=1 CPHA=1，16 bit ---- */
    print_line("[GUEST] T4: CPOL=1 CPHA=1, 16-bit frame");
    SPI_WIDTH = 16u;
    SPI_CR1   = 0x0Eu;
    SPI_TXDR  = 0xC3A5u;
    SPI_CR1   = 0x0Fu;
    sig = BR_SIG;
    CHECK((sig & SIG_CS_HIGH) == 0u, "CS asserted in mode 11");
    CHECK(wait_tc(60) != 0, "mode 11 transfer complete");
    sig = BR_SIG;
    CHECK((sig & SIG_SCK) != 0u, "SCK idle high with CPOL=1");
    val = SPI_RXDR;
    print("  loopback = "); print_hex(val); print("\r\n");
    CHECK(val == 0xC3A5u, "loopback data = 0xC3A5");
    SPI_CR1 = 0x0Eu;
    advance_ns(100);
    sig = BR_SIG;
    CHECK((sig & SIG_CS_HIGH) != 0u, "CS released in mode 11");

    /* ---- 5. TX FIFO ---- */
    print_line("[GUEST] T5: TX FIFO (4 frames)");
    SPI_CR1   = 8u;
    SPI_WIDTH = 8u;
    for (i = 0; i < 4u; ++i) SPI_TXDR = 0x11u * (i + 1u);
    sr = SPI_SR;
    CHECK((sr & SR_TX_FULL) == 0u, "TX FIFO not full after 4 frames");
    SPI_CR1 = 9u;
    tc_cnt = 0;
    for (i = 0; i < 200u && tc_cnt < 4u; ++i) {
        if (SPI_SR & SR_TC) ++tc_cnt;
        advance_ns(1000);
    }
    print("  TC events = "); print_hex(tc_cnt); print("\r\n");
    CHECK(tc_cnt == 4u, "4 frames transferred");
    for (i = 0; i < 4u; ++i) {
        val = SPI_RXDR;
        CHECK(val == 0x11u * (i + 1u), "TX FIFO loopback frame");
    }
    SPI_CR1 = 8u;

    /* ---- 6. RX FIFO 溢出 ---- */
    print_line("[GUEST] T6: RX FIFO overflow");
    for (i = 0; i < 8u; ++i) SPI_TXDR = i;
    sr = SPI_SR;
    CHECK((sr & SR_TX_FULL) != 0u, "TXFULL after 8 writes");
    SPI_CR1 = 9u;
    advance_ns(90000);
    sr = SPI_SR;
    CHECK((sr & SR_RX_FULL) != 0u, "RXFULL after 8 frames");
    SPI_TXDR = 0x88u;
    advance_ns(20000);
    sr = SPI_SR;
    CHECK((sr & SR_OVR) != 0u, "OVR after 9th frame");
    for (i = 0; i < 8u; ++i) {
        val = SPI_RXDR;
        CHECK(val == i, "RX FIFO contents preserved");
    }
    sr = SPI_SR;
    CHECK((sr & SR_OVR) == 0u, "OVR cleared after RX drained");
    SPI_CR1 = 8u;

    /* ---- 7. 中断与 DMA 请求 ---- */
    print_line("[GUEST] T7: IER(TC) interrupt and DMAER(TXE) request");
    SPI_IER   = 0u;
    SPI_DMAER = 1u;
    advance_ns(10);
    sig = BR_SIG;
    CHECK((sig & SIG_DMA) != 0u, "DMA request when TX FIFO empty");
    SPI_DMAER = 0u;
    advance_ns(10);
    sig = BR_SIG;
    CHECK((sig & SIG_DMA) == 0u, "DMA request withdrawn");

    SPI_IER  = 4u;
    SPI_TXDR = 0x77u;
    SPI_CR1  = 9u;
    {
        int seen = 0;
        for (i = 0; i < 200u && !seen; ++i) {
            if (BR_SIG & SIG_IRQ) seen = 1;
            else advance_ns(1000);
        }
        CHECK(seen != 0, "TC event asserts irq");
    }
    sr = SPI_SR;
    CHECK((sr & SR_TC) != 0u, "TC status bit set");
    advance_ns(10);
    sig = BR_SIG;
    CHECK((sig & SIG_IRQ) == 0u, "irq withdrawn after SR read");
    val = SPI_RXDR;
    CHECK(val == 0x77u, "TC case loopback data");
    SPI_CR1 = 8u;
    SPI_IER = 0u;

    /* ---- 8. 片选控制 ---- */
    print_line("[GUEST] T8: CSCR (CS_OFF / CS_POL)");
    SPI_CSCR  = 1u;
    SPI_TXDR  = 0x33u;
    SPI_CR1   = 9u;
    advance_ns(2000);
    sig = BR_SIG;
    CHECK((sig & SIG_CS_HIGH) != 0u, "CS inactive with CS_OFF");
    CHECK(wait_tc(60) != 0, "CS_OFF transfer complete");
    SPI_CR1 = 8u;

    SPI_CSCR  = 2u;
    SPI_TXDR  = 0x44u;
    SPI_CR1   = 9u;
    advance_ns(2000);
    sig = BR_SIG;
    CHECK((sig & SIG_CS_HIGH) != 0u, "CS high with CS_POL=1");
    CHECK(wait_tc(60) != 0, "CS_POL transfer complete");
    SPI_CR1 = 8u;
    advance_ns(100);
    sig = BR_SIG;
    CHECK((sig & SIG_CS_HIGH) == 0u, "CS idle low with CS_POL=1");
    SPI_CSCR = 0u;
    (void)SPI_RXDR;
    (void)SPI_RXDR;

    /* ---- 9. 4-bit 帧 ---- */
    print_line("[GUEST] T9: 4-bit frame transfer");
    SPI_WIDTH = 4u;
    SPI_CR1   = 8u;
    SPI_TXDR  = 0x0Bu;
    SPI_CR1   = 9u;
    CHECK(wait_tc(60) != 0, "4-bit transfer complete");
    val = SPI_RXDR;
    print("  loopback = "); print_hex(val); print("\r\n");
    CHECK(val == 0x0Bu, "4-bit loopback = 0xB");
    SPI_CR1 = 8u;

    /* ---- 10. 汇总 ---- */
    if (g_fail == 0u)
        print_line("[GUEST] RESULT: ALL TESTS PASSED");
    else {
        print("[GUEST] RESULT: "); print_hex(g_fail);
        print_line(" FAILURE(S)");
    }

    for (;;) { }
    return 0;
}
