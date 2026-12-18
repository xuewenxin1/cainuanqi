/******************************************************************************
  uart.c - 引脚同七寸屏1：UART2=WiFi 9600；UART5=RS485 线控 V6.0 4800
******************************************************************************/

#include "uart.h"
#include "sys.h"
#include "mcu_api.h"

u8 uart2_busy = 0;
u16 uart2_rx_count = 0;
u8 xdata Uart2_Rx[UART2_MAX_LEN];
u8 Uart2_TTL_Status = 0;
u16 data Uart2RxCt = 0;

u16 uart5_rx_count = 0;
u8 xdata Uart5_Rx[UART5_MAX_LEN];
u8 Uart5_TTL_Status = 0;
u16 data Uart5RxCt = 0;

volatile unsigned char *pUart0SendAddr = NULL;
volatile unsigned short nUart0SendIndex = 0;
unsigned char nUart0Sending;

volatile unsigned char *pUart5SendAddr = NULL;
volatile unsigned short nUart5SendIndex = 0;
unsigned char nUart5Sending = 0;

u8 modbus_res_finish = 0;
u8 modbus_send_finish = 1;
u16 modbus_error = 1;
u8 wifi_send_en = 0;
u16 modbus_rx_status = 0;

static bit uart4_tx_busy = 0;

/*****************************************************************************
  UART2：涂鸦 WiFi 9600（引脚/口同七寸屏1）
*****************************************************************************/
void UART2_Init(void)
{
	MUX_SEL |= 0x40;
	P0MDOUT &= 0xCF;
	P0MDOUT |= 0x10;
	SCON0 = 0x50;
	ADCON = 0x80;
	PCON &= 0x7F;
	SREL0H = (u8)(WIFI_BAUDRATE_9600 >> 8);
	SREL0L = (u8)(WIFI_BAUDRATE_9600 & 0xFF);
	ES0 = 1;
	EA = 1;
}

/* 发送 1 字节（同七寸屏1：阻塞等 TI） */
void Uart2SendData(u8 byte)
{
	uart2_busy = 1;
	TI0 = 0;
	SBUF0 = byte;
	while(!TI0)
		WDT_RST();
	TI0 = 0;
	uart2_busy = 0;
}

void UART2_ISR_PC(void) interrupt 4
{
	u8 res;

	EA = 0;
	if(RI0)
	{
		RI0 = 0;
		res = SBUF0;
		uart_receive_input(res);	/* 涂鸦协议收字节 */
	}
	if(TI0 == 1)
	{
		if(!uart2_busy)
		{
			TI0 = 0;
			if(nUart0SendIndex > 0)
			{
				SBUF0 = *pUart0SendAddr;
				pUart0SendAddr++;
				nUart0SendIndex--;
				nUart0Sending = 1;
			}
			else
				nUart0Sending = 0;
		}
	}
	EA = 1;
}

/*****************************************************************************
  UART4：调试口 9600（同七寸屏1；WiFi 不走此口）
*****************************************************************************/
void UART4_Init(void)
{
	SCON2T = 0x80;
	SCON2R = 0x80;
	BODE2_DIV_H = UART45_BAUD_9600_DIV_H;
	BODE2_DIV_L = UART45_BAUD_9600_DIV_L;
	ES2R = 1;
	ES2T = 1;
	EA = 1;
}

void UART4_Sendbyte(u8 dat)
{
	while(uart4_tx_busy)
		;
	uart4_tx_busy = 1;
	SBUF2_TX = dat;
}

void UART4_TX_ISR_PC(void) interrupt 10
{
	SCON2T &= 0xFE;
	uart4_tx_busy = 0;
}

void UART4_RX_ISR_PC(void) interrupt 11
{
	(void)SBUF2_RX;
	SCON2R &= 0xFE;
	/* 调试口：不喂涂鸦协议 */
}

/*****************************************************************************
  UART5：RS485 线控（口同七寸屏1；波特率 4800 与七寸屏1 的 9600 Modbus 不同）
*****************************************************************************/
void UART5_Init(void)
{
	SCON3T = 0x80;
	SCON3R = 0x80;
	BODE3_DIV_H = UART5_BAUD_4800_DIV_H;
	BODE3_DIV_L = UART5_BAUD_4800_DIV_L;
	ES3T = 1;
	ES3R = 1;
	RS485_TX_EN = 0;
	uart5_rx_count = 0;
	Uart5_TTL_Status = 0;
	Uart5RxCt = 0;
	EA = 1;
}

void UART5_WaitTxIdle(void)
{
	while(nUart5Sending)
		;
}

void UART5_SendStr(u8 *pstr, u16 strlen)
{
	if((NULL == pstr) || (strlen < 1))
		return;

	UART5_WaitTxIdle();
	uart5_rx_count = 0;
	Uart5_TTL_Status = 0;
	pUart5SendAddr = pstr;
	nUart5SendIndex = strlen;
	RS485_TX_EN = 1;
	SBUF3_TX = *pUart5SendAddr;
	pUart5SendAddr++;
	nUart5SendIndex--;
	nUart5Sending = 1;
	ES3R = 0;
}

void UART5_TX_ISR_PC(void) interrupt 12
{
	SCON3T &= 0xFE;
	if(nUart5SendIndex > 0)
	{
		SBUF3_TX = *pUart5SendAddr;
		pUart5SendAddr++;
		nUart5SendIndex--;
	}
	else
	{
		nUart5Sending = 0;
		DelayUs(2200);	/* ~1 字符 @4800 后再关 DE */
		RS485_TX_EN = 0;
		if(SCON3R & 0x01)
		{
			(void)SBUF3_RX;
			SCON3R &= 0xFE;
		}
		ES3R = 1;
	}
}

void UART5_RX_ISR_PC(void) interrupt 13
{
	u8 res;

	EA = 0;
	if((SCON3R & 0x01) == 0x01)
	{
		res = SBUF3_RX;
		SCON3R &= 0xFE;
		if(uart5_rx_count < (UART5_MAX_LEN - 1))
		{
			Uart5_Rx[uart5_rx_count] = res;
			uart5_rx_count++;
		}
		Uart5RxCt = 5;
		Uart5_TTL_Status = 12;
	}
	EA = 1;
}
