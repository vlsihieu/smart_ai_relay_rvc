/* generated vector source file - do not edit */
#include "bsp_api.h"
/* Do not build these data structures if no interrupts are currently allocated because IAR will have build errors. */
#if VECTOR_DATA_IRQ_COUNT > 0
        BSP_DONT_REMOVE const fsp_vector_t g_vector_table[BSP_ICU_VECTOR_NUM_ENTRIES] BSP_PLACE_IN_SECTION(BSP_SECTION_APPLICATION_VECTORS) =
        {
                        [0] = spi_rxi_isr, /* SPI0 RXI (Receive buffer full) */
            [1] = spi_txi_isr, /* SPI0 TXI (Transmit buffer empty) */
            [2] = spi_tei_isr, /* SPI0 TEI (Transmission complete event) */
            [3] = spi_eri_isr, /* SPI0 ERI (Error) */
            [4] = sci_uart_rxi_isr, /* SCI6 RXI (Receive data full) */
            [5] = sci_uart_txi_isr, /* SCI6 TXI (Transmit data empty) */
            [6] = sci_uart_tei_isr, /* SCI6 TEI (Transmit end) */
            [7] = sci_uart_eri_isr, /* SCI6 ERI (Receive error) */
            [8] = sci_uart_rxi_isr, /* SCI7 RXI (Receive data full) */
            [9] = sci_uart_txi_isr, /* SCI7 TXI (Transmit data empty) */
            [10] = sci_uart_tei_isr, /* SCI7 TEI (Transmit end) */
            [11] = sci_uart_eri_isr, /* SCI7 ERI (Receive error) */
            [12] = usbfs_interrupt_handler, /* USBFS INT (USBFS interrupt) */
            [13] = usbfs_resume_handler, /* USBFS RESUME (USBFS resume interrupt) */
            [14] = usbfs_d0fifo_handler, /* USBFS FIFO 0 (DMA/DTC transfer request 0) */
            [15] = usbfs_d1fifo_handler, /* USBFS FIFO 1 (DMA/DTC transfer request 1) */
            [16] = usbhs_interrupt_handler, /* USBHS USB INT RESUME (USBHS interrupt) */
            [17] = usbhs_d0fifo_handler, /* USBHS FIFO 0 (DMA transfer request 0) */
            [18] = usbhs_d1fifo_handler, /* USBHS FIFO 1 (DMA transfer request 1) */
            [19] = iic_master_rxi_isr, /* IIC1 RXI (Receive data full) */
            [20] = iic_master_txi_isr, /* IIC1 TXI (Transmit data empty) */
            [21] = iic_master_tei_isr, /* IIC1 TEI (Transmit end) */
            [22] = iic_master_eri_isr, /* IIC1 ERI (Transfer error) */
            [23] = sci_uart_rxi_isr, /* SCI3 RXI (Receive data full) */
            [24] = sci_uart_txi_isr, /* SCI3 TXI (Transmit data empty) */
            [25] = sci_uart_tei_isr, /* SCI3 TEI (Transmit end) */
            [26] = sci_uart_eri_isr, /* SCI3 ERI (Receive error) */
        };
        #if BSP_FEATURE_ICU_HAS_IELSR
        const bsp_interrupt_event_t g_interrupt_event_link_select[BSP_ICU_VECTOR_NUM_ENTRIES] =
        {
            [0] = BSP_PRV_VECT_ENUM(EVENT_SPI0_RXI,GROUP0), /* SPI0 RXI (Receive buffer full) */
            [1] = BSP_PRV_VECT_ENUM(EVENT_SPI0_TXI,GROUP1), /* SPI0 TXI (Transmit buffer empty) */
            [2] = BSP_PRV_VECT_ENUM(EVENT_SPI0_TEI,GROUP2), /* SPI0 TEI (Transmission complete event) */
            [3] = BSP_PRV_VECT_ENUM(EVENT_SPI0_ERI,GROUP3), /* SPI0 ERI (Error) */
            [4] = BSP_PRV_VECT_ENUM(EVENT_SCI6_RXI,GROUP4), /* SCI6 RXI (Receive data full) */
            [5] = BSP_PRV_VECT_ENUM(EVENT_SCI6_TXI,GROUP5), /* SCI6 TXI (Transmit data empty) */
            [6] = BSP_PRV_VECT_ENUM(EVENT_SCI6_TEI,GROUP6), /* SCI6 TEI (Transmit end) */
            [7] = BSP_PRV_VECT_ENUM(EVENT_SCI6_ERI,GROUP7), /* SCI6 ERI (Receive error) */
            [8] = BSP_PRV_VECT_ENUM(EVENT_SCI7_RXI,GROUP0), /* SCI7 RXI (Receive data full) */
            [9] = BSP_PRV_VECT_ENUM(EVENT_SCI7_TXI,GROUP1), /* SCI7 TXI (Transmit data empty) */
            [10] = BSP_PRV_VECT_ENUM(EVENT_SCI7_TEI,GROUP2), /* SCI7 TEI (Transmit end) */
            [11] = BSP_PRV_VECT_ENUM(EVENT_SCI7_ERI,GROUP3), /* SCI7 ERI (Receive error) */
            [12] = BSP_PRV_VECT_ENUM(EVENT_USBFS_INT,GROUP4), /* USBFS INT (USBFS interrupt) */
            [13] = BSP_PRV_VECT_ENUM(EVENT_USBFS_RESUME,GROUP5), /* USBFS RESUME (USBFS resume interrupt) */
            [14] = BSP_PRV_VECT_ENUM(EVENT_USBFS_FIFO_0,GROUP6), /* USBFS FIFO 0 (DMA/DTC transfer request 0) */
            [15] = BSP_PRV_VECT_ENUM(EVENT_USBFS_FIFO_1,GROUP7), /* USBFS FIFO 1 (DMA/DTC transfer request 1) */
            [16] = BSP_PRV_VECT_ENUM(EVENT_USBHS_USB_INT_RESUME,GROUP0), /* USBHS USB INT RESUME (USBHS interrupt) */
            [17] = BSP_PRV_VECT_ENUM(EVENT_USBHS_FIFO_0,GROUP1), /* USBHS FIFO 0 (DMA transfer request 0) */
            [18] = BSP_PRV_VECT_ENUM(EVENT_USBHS_FIFO_1,GROUP2), /* USBHS FIFO 1 (DMA transfer request 1) */
            [19] = BSP_PRV_VECT_ENUM(EVENT_IIC1_RXI,GROUP3), /* IIC1 RXI (Receive data full) */
            [20] = BSP_PRV_VECT_ENUM(EVENT_IIC1_TXI,GROUP4), /* IIC1 TXI (Transmit data empty) */
            [21] = BSP_PRV_VECT_ENUM(EVENT_IIC1_TEI,GROUP5), /* IIC1 TEI (Transmit end) */
            [22] = BSP_PRV_VECT_ENUM(EVENT_IIC1_ERI,GROUP6), /* IIC1 ERI (Transfer error) */
            [23] = BSP_PRV_VECT_ENUM(EVENT_SCI3_RXI,GROUP7), /* SCI3 RXI (Receive data full) */
            [24] = BSP_PRV_VECT_ENUM(EVENT_SCI3_TXI,GROUP0), /* SCI3 TXI (Transmit data empty) */
            [25] = BSP_PRV_VECT_ENUM(EVENT_SCI3_TEI,GROUP1), /* SCI3 TEI (Transmit end) */
            [26] = BSP_PRV_VECT_ENUM(EVENT_SCI3_ERI,GROUP2), /* SCI3 ERI (Receive error) */
        };
        #endif
        #endif
