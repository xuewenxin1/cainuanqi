/******************************************************************************
  main.c - 引脚同七寸屏1：WiFi=UART2；线控=UART5 RS485(V6.0@4800)
******************************************************************************/

#include "t5los8051.h"
#include "sys.h"
#include "uart.h"
#include "control.h"
#include "rtc.h"
#include "wirecommunicate.h"
#include "mcu_api.h"
#include "wifi_dp.h"
#include "ErrorHistory.h"

int main(void)
{
	INIT_CPU();
	PORT_Init();
	T0_Init();
	T1_Init();
	T2_Init();
	WDT_ON();

	UART2_Init();	/* WiFi 9600（同七寸屏1） */
	UART5_Init();	/* 线控 RS485 4800（口同七寸屏1，波特率不同） */
	wifi_protocol_init();
	WifiDp_Init();

	init_rtc();
	System_Parm_Init();	/* 先读 NOR（含历史故障月日时分）再初始化 UI */
	Basefunction_Init();
	/* 开机固定摄氏度主页 0（温标 Flash 仍可记，上电先回℃，用户再切℉） */
	{
		u16 unit = 1;
		write_dgus_vp((u32)VP_UNIT, (u8 *)&unit, 1);
		Control_SetUnitLast(1);
		Page_Change_Handler(PAGE_HOME_C);
	}

	Page1Changed = 1;
	Page2Changed = 1;
	Page3Changed = 1;
	Page4Changed = 1;
	Page5Changed = 1;

	while(1)
	{
		WDT_RST();
		wifi_uart_service();	/* 只在主循环调，禁止在下发/动图回调里重入 */

		if(task_10ms_count >= 10)
		{
			task_10ms_count = 0;
			wifi_uart_service();
			Control_Function1();
			wifi_uart_service();
			Wifi_Resting_Pro();
			WireReceivedHandle();
			DecodeErrorHistory();
			WireCtrlSend();
			wifi_uart_service();
			WifiDp_Service();
			wifi_uart_service();
			if(!WifiDp_AppBusy())
				Save_Data_Handler();
			RTCUpdate();
		}
	}
}
