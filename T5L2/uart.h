#ifndef __UART_H__
#define __UART_H__

#include "sys.h"

/* 引脚分配与七寸屏1相同：
 *   UART2 = 涂鸦 WiFi 9600
 *   UART5 = RS485（P0.1=DE）
 * 波特率差异：线控 V6.0 用 4800；七寸屏1 Modbus 为 9600
 */
#define WIFI_BAUDRATE_9600		688U	/* UART2: 1024-FOSC/(64*9600) */
#define UART2_BAUD_4800_SREL	0x0160U	/* 保留：旧线控公式 */
#define UART5_BAUD_4800_DIV_H	0x15	/* FCLK/(8*4800)=5376 */
#define UART5_BAUD_4800_DIV_L	0x00
#define UART45_BAUD_9600_DIV_H	0x0A	/* FCLK/(8*9600)=2688，UART4 调试用 */
#define UART45_BAUD_9600_DIV_L	0x80

#define UART2_MAX_LEN	128
#define UART5_MAX_LEN	256

sbit RS485_TX_EN = P0^1;	/* 与七寸屏1相同 */

extern u16 uart2_rx_count;
extern u8 xdata Uart2_Rx[UART2_MAX_LEN];
extern u8 Uart2_TTL_Status;
extern u16 data Uart2RxCt;

extern u16 uart5_rx_count;
extern u8 xdata Uart5_Rx[UART5_MAX_LEN];
extern u8 Uart5_TTL_Status;
extern u16 data Uart5RxCt;

extern u8 modbus_res_finish;
extern u8 modbus_send_finish;
extern u16 modbus_error;
extern u16 modbus_rx_status;
extern u8 wifi_send_en;
extern unsigned char nUart0Sending;
extern unsigned char nUart5Sending;

/* UART2：WiFi（同七寸屏1） */
void UART2_Init(void);
void Uart2SendData(u8 byte);

/* UART4：调试口（同七寸屏1，可选） */
void UART4_Init(void);
void UART4_Sendbyte(u8 dat);

/* UART5：RS485 线控 V6.0 @4800 */
void UART5_Init(void);
void UART5_SendStr(u8 *pstr, u16 strlen);
void UART5_WaitTxIdle(void);

void uart_receive_input(u8 dat);

#endif
