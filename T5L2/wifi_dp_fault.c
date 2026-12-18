/******************************************************************************
  wifi_dp_fault.c - dp109 故障对照表 E01~E66
******************************************************************************/

#include "wifi_dp_fault.h"

static const char code s_fault0[] = "无故障";
static const char code s_fault1[] = "E01:水流开关故障";
static const char code s_fault2[] = "E02:出水温度传感器T1故障";
static const char code s_fault3[] = "E03:冷媒气侧温度传感器T2故障";
static const char code s_fault4[] = "E04:冷媒液侧温度传感器T2B故障";
static const char code s_fault5[] = "E05:室外机故障";
static const char code s_fault6[] = "E06:水箱温度传感器故障";
static const char code s_fault7[] = "E07:换热进水温度传感器故障";
static const char code s_fault8[] = "E08:换热出水温度传感器故障";
static const char code s_fault9[] = "E09:线控器通信故障";
static const char code s_fault10[] = "E10:第二温区温度传感器故障";
static const char code s_fault11[] = "E11:外部热源出口温度传感器故障";
static const char code s_fault12[] = "E12:预留";
static const char code s_fault13[] = "E13:R290泄露故障";
static const char code s_fault14[] = "E14:预留";
static const char code s_fault15[] = "E15:预留";
static const char code s_fault16[] = "E16:模式冲突保护";
static const char code s_fault17[] = "E17:E方保护";
static const char code s_fault18[] = "E18:进出水温差过大保护";
static const char code s_fault19[] = "E19:水流不足保护";
static const char code s_fault20[] = "E20:进出水温差异常保护";
static const char code s_fault21[] = "E21:电加热故障";
static const char code s_fault22[] = "E22:预留";
static const char code s_fault23[] = "E23:预留";
static const char code s_fault24[] = "E24:预留";
static const char code s_fault25[] = "E25:预留";
static const char code s_fault26[] = "E26:冷凝器管温传感器故障";
static const char code s_fault27[] = "E27:排气温度传感器故障";
static const char code s_fault28[] = "E28:驱动通讯故障";
static const char code s_fault29[] = "E29:T2B温度过低保护";
static const char code s_fault30[] = "E30:IPM模块故障";
static const char code s_fault31[] = "E31:交流电压过压/欠压保护";
static const char code s_fault32[] = "E32:环境温度传感器故障";
static const char code s_fault33[] = "E33:电流过流保护";
static const char code s_fault34[] = "E34:驱动板故障";
static const char code s_fault35[] = "E35:排气温度过高故障";
static const char code s_fault36[] = "E36:Pb模块温度过高故障";
static const char code s_fault37[] = "E37:EEPROM故障";
static const char code s_fault38[] = "E38:高压保护";
static const char code s_fault39[] = "E39:低压保护";
static const char code s_fault40[] = "E40:直流风机故障";
static const char code s_fault41[] = "E41:冷凝器温度过高保护";
static const char code s_fault42[] = "E42:室内机与主机通讯故障";
static const char code s_fault43[] = "E43:室外风机故障";
static const char code s_fault44[] = "E44:模块温度过高";
static const char code s_fault45[] = "E45:内机台数减少";
static const char code s_fault46[] = "E46:过流保护故障";
static const char code s_fault47[] = "E47:排气温度过高保护";
static const char code s_fault48[] = "E48:回气温度传感器故障";
static const char code s_fault49[] = "E49:系统压力过低保护";
static const char code s_fault50[] = "E50:预留";
static const char code s_fault51[] = "E51:Fo故障";
static const char code s_fault52[] = "E52:压缩机启动失败";
static const char code s_fault53[] = "E53:压缩机软件过电流";
static const char code s_fault54[] = "E54:缺相保护";
static const char code s_fault55[] = "E55:电流采样故障";
static const char code s_fault56[] = "E56:模块温度过热停机";
static const char code s_fault57[] = "E57:压缩机失步";
static const char code s_fault58[] = "E58:直流母线过压";
static const char code s_fault59[] = "E59:直流母线欠压";
static const char code s_fault60[] = "E60:交流输入欠压";
static const char code s_fault61[] = "E61:PFC软件过流";
static const char code s_fault62[] = "E62:PFC硬件过流";
static const char code s_fault63[] = "E63:瞬间掉电";
static const char code s_fault64[] = "E64:驱动板EEPROM故障";
static const char code s_fault65[] = "E65:预留";
static const char code s_fault66[] = "E66:与主控板通讯异常";
static const char code s_fault_unk[] = "未知故障";

static char code * code s_fault_tab[] = {
	s_fault0,  s_fault1,  s_fault2,  s_fault3,  s_fault4,
	s_fault5,  s_fault6,  s_fault7,  s_fault8,  s_fault9,
	s_fault10, s_fault11, s_fault12, s_fault13, s_fault14,
	s_fault15, s_fault16, s_fault17, s_fault18, s_fault19,
	s_fault20, s_fault21, s_fault22, s_fault23, s_fault24,
	s_fault25, s_fault26, s_fault27, s_fault28, s_fault29,
	s_fault30, s_fault31, s_fault32, s_fault33, s_fault34,
	s_fault35, s_fault36, s_fault37, s_fault38, s_fault39,
	s_fault40, s_fault41, s_fault42, s_fault43, s_fault44,
	s_fault45, s_fault46, s_fault47, s_fault48, s_fault49,
	s_fault50, s_fault51, s_fault52, s_fault53, s_fault54,
	s_fault55, s_fault56, s_fault57, s_fault58, s_fault59,
	s_fault60, s_fault61, s_fault62, s_fault63, s_fault64,
	s_fault65, s_fault66
};

char code *WifiDp_FaultText(u8 fcode)
{
	if(fcode > WIFI_DP_FAULT_MAX)
		return s_fault_unk;
	return s_fault_tab[fcode];
}
