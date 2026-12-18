/******************************************************************************
  wirecommunicate.c - 线控器通讯 V6.0（UART5 RS485 4800，同七寸屏1 硬件通路）
  主机每 200ms 发一帧；1~2 页轮发，3~5 页有变化才发；从机 5 页循环回。
  帧长 26：起始 + 22 数据 + 页码 + 校验 + 结束
******************************************************************************/

#include "wirecommunicate.h"
#include "uart.h"
#include "control.h"
#include "rtc.h"
#include "wifi_dp.h"
#include "mcu_api.h"
#include "wifi.h"

UnionWireSendDATA1 WireSendDATA1 = {0};
UnionWireSendDATA2 WireSendDATA2 = {0};
UnionWireSendDATA3 WireSendDATA3 = {0};
UnionWireSendDATA4 WireSendDATA4 = {0};
UnionWireSendDATA5 WireSendDATA5 = {0};

UnionWireReceiveDATA1 WireReceivedData1 = {0};
UnionWireReceiveDATA2 WireReceivedData2 = {0};
UnionWireReceiveDATA3 WireReceivedData3 = {0};
UnionWireReceiveDATA4 WireReceivedData4 = {0};
UnionWireReceiveDATA5 WireReceivedData5 = {0};

bit Page1Changed = 1;
bit Page2Changed = 1;
bit Page3Changed = 1;
bit Page4Changed = 1;
bit Page5Changed = 1;
bit Send200msFlag = 0;
u8 RuningMode = 0;

static u8 DF3cnt = 0;
static u8 Ster3cnt = 0;
static u8 PowerHoldCnt = 0;
static u8 PumpCtrlHoldCnt = 0;	/* 防止回包冲掉 2205 */
static u8 ModeHoldCnt = 0;		/* 改模式防回包 */
static u8 Page3HoldCnt = 0;		/* 定时页改参后防回包冲掉 */
static u8 Page4HoldCnt = 0;		/* 参数页改参防回包 */
static u8 s_page3_sent[22];
static u8 s_page3_sent_ok = 0;
static u8 s_anim_wm = 0xFF;		/* 上次已同步动图的线控模式；关机清掉 */

/* 模式选择页 230A / 首页 3065·3066 同一套：1制热 2制冷 3热水 4制热+热水 5制冷+热水 */
/*
 * 设置页 230A：1热 2冷 3生活热水 4制热+热水 5制冷+热水
 * 主页 3065/3066：1冷 2热 3生活热水 4制冷+热水 5制热+热水
 * 线控：01制冷 02制热 08热水 09制冷+热水 0A制热+热水
 */
u8 Mode_SelToWire(u8 sel)
{
	switch(sel)
	{
		case 1: return 0x02;	/* 制热 */
		case 2: return 0x01;	/* 制冷 */
		case 3: return 0x08;	/* 生活热水 */
		case 4: return 0x0A;	/* 制热+生活热水 */
		case 5: return 0x09;	/* 制冷+生活热水 */
		default: return 0x02;
	}
}

u8 Mode_WireToSel(u8 wire)
{
	switch(wire)
	{
		case 0x02: return 1;
		case 0x01: return 2;
		case 0x08: return 3;
		case 0x0A: return 4;
		case 0x09: return 5;
		default:   return 1;
	}
}

u8 Mode_WireToHome(u8 wire)
{
	switch(wire)
	{
		case 0x01: return 1;	/* 冷 */
		case 0x02: return 2;	/* 热 */
		case 0x08: return 3;	/* 生活热水 */
		case 0x09: return 4;	/* 制冷+生活热水 */
		case 0x0A: return 5;	/* 制热+生活热水 */
		default:   return 2;
	}
}

u8 Mode_HomeToWire(u8 home)
{
	switch(home)
	{
		case 1: return 0x01;
		case 2: return 0x02;
		case 3: return 0x08;
		case 4: return 0x09;
		case 5: return 0x0A;
		default: return 0x02;
	}
}

void Wire_PowerCmd(u8 on)
{
	if(on)
		WireSendDATA1.WireSend1.PowerOn |= Bit0;
	else
		WireSendDATA1.WireSend1.PowerOn &= (u8)(~Bit0);
	PowerHoldCnt = 15;	/* 约 3s（每 200ms 减 1），避免回包冲掉 */
	Page1Changed = 1;
}

void Wire_PumpCtrlHold(void)
{
	PumpCtrlHoldCnt = 20;
	Page1Changed = 1;
}

void Wire_NoteAnimMode(u8 wire_mode)
{
	if(wire_mode)
		s_anim_wm = wire_mode;
}

void Wire_ModeHold(void)
{
	ModeHoldCnt = 100;	/* ~20s，模式选择不被回包冲掉 */
	Page1Changed = 1;
}

/* 定时/设置编辑页：留在本页一律不回写（页码以 TouchConfig 为准） */
static bit Page3UiBusy(void)
{
	u16 p = GetPageID();

	if(p == PAGE_MUTE_TIMER_C)
		return 1;
	if(p == PAGE_DHW_TIMER_C || p == PAGE_STER_TIMER_C)
		return 1;
	if(p == PAGE_SETTING_C || p == PAGE_SETTING_F)
		return 1;
	if(p == PAGE_DHW_TIMER_F || p == PAGE_STER_TIMER_F)
		return 1;
	if(p == PAGE_STER_ON || p == PAGE_STER_OFF || p == PAGE_STER_ON_F)
		return 1;
	return 0;
}

static bit Page4UiBusy(void)
{
	u16 p = GetPageID();

	/* TouchConfig：摄氏参数 33~45/47~49，华氏 58~64 */
	if(p == PAGE_PARAM_C || p == PAGE_PARAM_F)
		return 1;
	if(p >= 34 && p <= 45)
		return 1;
	if(p >= 47 && p <= 49)
		return 1;
	if(p >= 59 && p <= 64)
		return 1;
	return 0;
}

/* 设定温度编辑页：禁止回包冲掉加减 */
static bit SetTempUiBusy(void)
{
	u16 p = GetPageID();

	if(p == PAGE_SET_DHW || p == PAGE_SET_DHW_F)
		return 1;
	if(p == PAGE_SET_ZONE1 || p == PAGE_SET_ZONE1_F)
		return 1;
	if(p == PAGE_SET_ZONE1_HEAT_C || p == PAGE_SET_ZONE1_HEAT_F)
		return 1;
	if(p == PAGE_SET_ZONE2 || p == PAGE_SET_ZONE2_F)
		return 1;
	return 0;
}

static bit s_was_p3_busy = 0;
static bit s_was_p4_busy = 0;

static u16 VpR(u16 addr)
{
	u16 v = 0;
	read_dgus_vp((u32)addr, (u8 *)&v, 1);
	return v;
}

static void VpW(u16 addr, u16 v)
{
	write_dgus_vp((u32)addr, (u8 *)&v, 1);
}

static void VpWS(u16 addr, s16 v)
{
	write_dgus_vp((u32)addr, (u8 *)&v, 1);
}

static s16 CtoF_Abs(s16 c)
{
	return (s16)((c * 9) / 5 + 32);
}

/* 0.1℃ → 0.1℉（状态查询一位小数） */
static s16 CtoF_Abs10(s16 c10)
{
	return (s16)((c10 * 9) / 5 + 320);
}

static s16 CtoF_Delta(s16 c)
{
	return (s16)((c * 9) / 5);
}

static void VpW_AbsF(u16 addr_c, u16 addr_f, s16 c)
{
	VpW(addr_c, (u16)c);
	/* 设定类：华氏编辑中不回写 F，避免线控旧包拧回 */
	if(VpR(VP_UNIT) != 2)
		VpW(addr_f, (u16)CtoF_Abs(c));
}

static void VpWS_AbsF(u16 addr_c, u16 addr_f, s16 c)
{
	VpWS(addr_c, c);
	if(VpR(VP_UNIT) != 2)
		VpWS(addr_f, CtoF_Abs(c));
}

/* 运行温度（主页/状态）：℃/℉ 都要刷，否则华氏页停在旧值（常见 32℉=0℃） */
static void VpWS_RunTemp(u16 addr_c, u16 addr_f, s16 c)
{
	VpWS(addr_c, c);
	VpWS(addr_f, CtoF_Abs(c));
}

/* 主页当前温一位小数：VP 存 0.1℃ / 0.1℉ */
static void VpWS_RunTemp10(u16 addr_c, u16 addr_f, s16 c10)
{
	VpWS(addr_c, c10);
	VpWS(addr_f, CtoF_Abs10(c10));
}

static void VpWS_DeltaF(u16 addr_c, u16 addr_f, s16 c)
{
	VpWS(addr_c, c);
	if(VpR(VP_UNIT) != 2)
		VpWS(addr_f, CtoF_Delta(c));
}

/* 状态查询：地址 = 2070 + idx*2；华氏镜像 2170 起同样步进 */
static void StatusW(u8 idx, u16 v)
{
	u16 off = (u16)idx * VP_STATUS_STRIDE;
	u16 a = (u16)(VP_STATUS_BASE + off);
	u16 af = (u16)(VP_STATUS_F_BASE + off);

	if(a <= VP_STATUS_END)
		VpW(a, v);
	if(af <= VP_STATUS_F_END)
		VpW(af, v);
}

/* 状态查询温度：屏按一位小数，VP 存 0.1℃ / 0.1℉ */
static void StatusWTemp10(u8 idx, s16 c10)
{
	u16 off = (u16)idx * VP_STATUS_STRIDE;
	u16 a = (u16)(VP_STATUS_BASE + off);
	u16 af = (u16)(VP_STATUS_F_BASE + off);

	if(a <= VP_STATUS_END)
		VpWS(a, c10);
	if(af <= VP_STATUS_F_END)
		VpWS(af, CtoF_Abs10(c10));
}

static void StatusWAbs(u8 idx, s16 c)
{
	StatusWTemp10(idx, (s16)(c * 10));
}

u8 CheckSumPrc(u8 *ucBuff, u8 ucStartIndex, u8 ucStopIndex)
{
	u8 ucSum = 0;
	u8 ucIndex;

	for(ucIndex = ucStartIndex; ucIndex < ucStopIndex; ucIndex++)
		ucSum += ucBuff[ucIndex];
	ucSum ^= 0xFF;
	ucSum += 1;
	return ucSum;
}

void Wire_MarkPageChanged(u8 page)
{
	if(page == 1) Page1Changed = 1;
	else if(page == 2) Page2Changed = 1;
	else if(page == 3)
	{
		Page3Changed = 1;
		/* 短 hold 挡本机回声；长留编辑页靠 Page3UiBusy，离开后允许回写 */
		if(Page3HoldCnt < 15)
			Page3HoldCnt = 15;
	}
	else if(page == 4)
	{
		Page4Changed = 1;
		/* ~8s 挡回包旧值，参数页改完最易被拧回 */
		if(Page4HoldCnt < 40)
			Page4HoldCnt = 40;
	}
	else if(page == 5)
	{
		Page5Changed = 1;
		if(Page4HoldCnt < 40)
			Page4HoldCnt = 40;
	}
}

/* 定时编辑中：只挡回包，不置 Page3Changed（避免未保存就下发） */
void Wire_Page3EditHold(void)
{
	if(Page3HoldCnt < 50)
		Page3HoldCnt = 50;	/* ~10s，覆盖数据录入过程 */
}

/* 气候曲线等：编辑 2204 时挡回包，未点保存不下发 */
void Wire_Page4EditHold(void)
{
	if(Page4HoldCnt < 50)
		Page4HoldCnt = 50;
}

/* 星期 VP[0]=周一 … [6]=周日 → 协议 bit0=日 … bit6=六 */
static u8 WeekVpToBits(u16 base)
{
	u8 bits = 0;
	u8 i;
	/* VP: 0周一=bit1 … 5周六=bit6，6周日=bit0 */
	for(i = 0; i < 6; i++)
	{
		if(VpR((u16)(base + i)))
			bits |= (u8)(1 << (i + 1));
	}
	if(VpR((u16)(base + 6)))
		bits |= Bit0;
	return bits;
}

static void WeekBitsToVp(u8 bits, u16 base)
{
	u8 i;
	for(i = 0; i < 6; i++)
		VpW((u16)(base + i), (bits & (u8)(1 << (i + 1))) ? 1 : 0);
	VpW((u16)(base + 6), (bits & Bit0) ? 1 : 0);
}

void Wire_SyncSendFromUi(void)
{
	u16 v;
	u8 ctrl = 0;
	u8 fs = 0;
	u8 pump;

	/* ---- 页1：PowerOn bit0 由回包维持；bit1=排气 ---- */
	if(VpR(VP_PURGE_SW) || VpR(VP_PURGE_ICON))
		WireSendDATA1.WireSend1.PowerOn |= Bit1;
	else
		WireSendDATA1.WireSend1.PowerOn &= (u8)(~Bit1);

	/* 3052：0制热用 30A2；1制冷用 2022 */
	if(VpR(VP_ZONE1_MODE))
		WireSendDATA1.WireSend1.SetZone1Temp = TempCorrect2((s16)VpR(VP_SET_ZONE1));
	else
		WireSendDATA1.WireSend1.SetZone1Temp = TempCorrect2((s16)VpR(VP_SET_ZONE1_HEAT));
	WireSendDATA1.WireSend1.SetDHWTemp = TempCorrect2((s16)VpR(VP_SET_DHW));
	/* 开机时 3065 为首页图标码→线控；关机保留上次 SetMode 供再开 */
	if(WireSendDATA1.WireSend1.PowerOn & Bit0)
	{
		u8 home = (u8)VpR(VP_SET_MODE);
		if(home)
			WireSendDATA1.WireSend1.SetMode = Mode_HomeToWire(home);
	}

	WireSendDATA1.WireSend1.DHWStartDelta = TempCorrect((s16)VpR(VP_DHW_START_DT));
	WireSendDATA1.WireSend1.HeatStartDelta = TempCorrect((s16)VpR(VP_HEAT_START_DT));
	WireSendDATA1.WireSend1.CoolStartDelta = TempCorrect((s16)VpR(VP_COOL_START_DT));
	WireSendDATA1.WireSend1.HeatDHWSwitchDelta = TempCorrect((s16)VpR(VP_HEAT_DHW_SW_DT));
	WireSendDATA1.WireSend1.CoolDHWSwitchDelta = TempCorrect((s16)VpR(VP_COOL_DHW_SW_DT));
	WireSendDATA1.WireSend1.DHWPriority = (u8)VpR(VP_DHW_PRIORITY);
	WireSendDATA1.WireSend1.SetForcePumpLevel = (u8)VpR(VP_FORCE_PUMP);
	WireSendDATA1.WireSend1.SetTestModeNum = (u8)VpR(VP_TEST_MODE);
	{
		u16 pdt = VpR(VP_PUMP_DT);
		if(pdt < 35)
			pdt = 35;
		else if(pdt > 80)
			pdt = 80;
		/* 0.1℃：encode = 2T+60 → pdt/5+60 */
		WireSendDATA1.WireSend1.SetPumpDeltaTemp = (u8)((pdt / 5) + 60);
	}

	/* Pages1Ctrl：B0主水路电辅热 B1杀菌脉冲 B2水箱电辅热 B4:3经济离家 B6:5水泵强制 B7除霜脉冲 */
	ctrl = WireSendDATA1.WireSend1.Pages1Ctrl;
	ctrl &= (u8)~(Bit0 | Bit1 | Bit2 | Bit3 | Bit4 | Bit5 | Bit6 | Bit7);
	if(VpR(VP_MAIN_EH_SW))
		ctrl |= Bit0;
	if(VpR(VP_TANK_EH_SW))
		ctrl |= Bit2;
	if(VpR(VP_ECO_SW))
		ctrl |= Bit3;
	if(VpR(VP_AWAY_SW))
		ctrl = (u8)((ctrl & (u8)~(Bit3 | Bit4)) | Bit4);
	/* 水泵控制类型：0无强制 1强制开 2强制关 → B10.6:5 = 00/11/10 */
	pump = (u8)VpR(VP_PUMP_CTRL);
	if(pump == 1)
		ctrl |= (u8)(Bit5 | Bit6);	/* 强制开 */
	else if(pump == 2)
		ctrl |= Bit6;			/* 强制关 */
	if(Ster3cnt)
		ctrl |= Bit1;
	if(DF3cnt)
		ctrl |= Bit7;
	WireSendDATA1.WireSend1.Pages1Ctrl = ctrl;

	WireSendDATA5.WireSend5.SetZone2Temp = TempCorrect2((s16)VpR(VP_SET_ZONE2));

	/* ---- 通讯第2页：仅星期/时/分（预留字节保持 0） ---- */
	{
		u16 y = 0, mo = 0, d = 0, h = 0, mi = 0;
		read_dgus_vp((u32)VP_DISP_YEAR, (u8 *)&y, 1);
		read_dgus_vp((u32)VP_DISP_MONTH, (u8 *)&mo, 1);
		read_dgus_vp((u32)VP_DISP_DAY, (u8 *)&d, 1);
		read_dgus_vp((u32)VP_DISP_HOUR, (u8 *)&h, 1);
		read_dgus_vp((u32)VP_DISP_MIN, (u8 *)&mi, 1);
		if(y >= 2000)
			y = (u16)(y - 2000);
		WireSendDATA2.WireSend2.Hour = (u8)h;
		WireSendDATA2.WireSend2.Min = (u8)mi;
		WireSendDATA2.WireSend2.Week = rtc_get_week((u8)y, (u8)mo, (u8)d);
	}

	/*
	 * 页3 定时：编辑页未点「保存并生效」时不把草稿灌进发送缓冲。
	 * Page3Changed 仅在保存时置位，此时允许从 VP 取已确认值。
	 */
	if(!Page3UiBusy() || Page3Changed)
	{
		WireSendDATA3.WireSend3.DHWWeek = WeekVpToBits(VP_DHW_REP0);
		WireSendDATA3.WireSend3.DHWOnHour = (u8)VpR(VP_DHW_ON_H);
		WireSendDATA3.WireSend3.DHWOnMin = (u8)VpR(VP_DHW_ON_M);
		WireSendDATA3.WireSend3.DHWOffHour = (u8)VpR(VP_DHW_OFF_H);
		WireSendDATA3.WireSend3.DHWOffMin = (u8)VpR(VP_DHW_OFF_M);
		WireSendDATA3.WireSend3.SterWeek = WeekVpToBits(VP_STER_REP0);
		WireSendDATA3.WireSend3.SterOnHour = (u8)VpR(VP_STER_ON_H);
		WireSendDATA3.WireSend3.SterOnMin = (u8)VpR(VP_STER_ON_M);
		{
			u16 ster_t = VpR(VP_STER_TGT_C);
			if(ster_t == 0)
				ster_t = VpR(VP_STER_SET_TEMP);
			WireSendDATA3.WireSend3.SterT9 = TempCorrect2((s16)ster_t);
		}
		if(VpR(VP_MUTE_SW) || VpR(VP_MUTE_SW2))
		{
			WireSendDATA3.WireSend3.MuteOnHour = (u8)VpR(VP_MUTE_ON_H);
			WireSendDATA3.WireSend3.MuteOnMin = (u8)VpR(VP_MUTE_ON_M);
			WireSendDATA3.WireSend3.MuteOffHour = (u8)VpR(VP_MUTE_OFF_H);
			WireSendDATA3.WireSend3.MuteOffMin = (u8)VpR(VP_MUTE_OFF_M);
		}
		else
		{
			WireSendDATA3.WireSend3.MuteOnHour = 0xFF;
			WireSendDATA3.WireSend3.MuteOnMin = 0;
			WireSendDATA3.WireSend3.MuteOffHour = 0;
			WireSendDATA3.WireSend3.MuteOffMin = 0;
		}
	}

	WireSendDATA3.WireSend3.DI1 = (u8)VpR(VP_DI1);
	WireSendDATA3.WireSend3.DI2 = (u8)VpR(VP_DI2);
	WireSendDATA3.WireSend3.DI3 = (u8)VpR(VP_DI3);
	WireSendDATA3.WireSend3.DI4 = (u8)VpR(VP_DI4);
	WireSendDATA3.WireSend3.DO1 = (u8)VpR(VP_DO1);
	WireSendDATA3.WireSend3.DO2 = (u8)VpR(VP_DO2);
	WireSendDATA3.WireSend3.DO3 = (u8)VpR(VP_DO3);

	/* FunctionSet：B1第二温区 B5~7辅热功能(0~7) */
	fs = WireSendDATA3.WireSend3.FunctionSet;
	fs &= (u8)~(Bit1 | Bit2 | Bit5 | Bit6 | Bit7);
	if(VpR(VP_ZONE2_SEL))
		fs |= Bit1;
	v = VpR(VP_AUX_HEAT) & 0x07;
	fs |= (u8)(v << 5);
	WireSendDATA3.WireSend3.FunctionSet = fs;

	/* ---- 页4 曲线/经济 ---- */
	if(VpR(VP_AWAY_SW))
		WireSendDATA4.WireSend4.EcoAway = 2;
	else if(VpR(VP_ECO_SW))
		WireSendDATA4.WireSend4.EcoAway = 1;
	else
		WireSendDATA4.WireSend4.EcoAway = 0;

	WireSendDATA4.WireSend4.HeatCurves = (u8)VpR(VP_CLIMATE_CURVE);
	WireSendDATA4.WireSend4.CoolCurves = (u8)VpR(VP_COOL_CURVE_SEL);
	WireSendDATA4.WireSend4.HeatCurvesPara1 = TempCorrect((s16)VpR(VP_HEAT_CURVE1));
	WireSendDATA4.WireSend4.HeatCurvesPara2 = TempCorrect((s16)VpR(VP_HEAT_CURVE2));
	WireSendDATA4.WireSend4.HeatCurvesPara3 = TempCorrect((s16)VpR(VP_HEAT_CURVE3));
	WireSendDATA4.WireSend4.HeatCurvesPara4 = TempCorrect((s16)VpR(VP_HEAT_CURVE4));
	WireSendDATA4.WireSend4.CoolCurvesPara1 = TempCorrect((s16)VpR(VP_COOL_CURVE1));
	WireSendDATA4.WireSend4.CoolCurvesPara2 = TempCorrect((s16)VpR(VP_COOL_CURVE2));
	WireSendDATA4.WireSend4.CoolCurvesPara3 = TempCorrect((s16)VpR(VP_COOL_CURVE3));
	WireSendDATA4.WireSend4.CoolCurvesPara4 = TempCorrect((s16)VpR(VP_COOL_CURVE4));
	WireSendDATA4.WireSend4.HeatCurvesAdj = TempCorrect((s16)VpR(VP_HEAT_CURVE_ADJ));
	WireSendDATA4.WireSend4.CoolCurvesAdj = TempCorrect((s16)VpR(VP_COOL_CURVE_ADJ));
	WireSendDATA4.WireSend4.EcoCoolAdj = TempCorrect((s16)VpR(VP_ECO_COOL_ADJ));
	WireSendDATA4.WireSend4.AwayCoolAdj = TempCorrect((s16)VpR(VP_AWAY_COOL_ADJ));
	WireSendDATA4.WireSend4.EcoHeatAdj = TempCorrect((s16)VpR(VP_ECO_HEAT_ADJ));
	WireSendDATA4.WireSend4.AwayHeatAdj = TempCorrect((s16)VpR(VP_AWAY_HEAT_ADJ));
	WireSendDATA4.WireSend4.EcoDHWAdj = TempCorrect((s16)VpR(VP_ECO_DHW_ADJ));
	WireSendDATA4.WireSend4.ExHeatTemp = TempCorrect((s16)VpR(VP_HEAT_MIN_T4));
	WireSendDATA4.WireSend4.ExHeatT4S = TempCorrect((s16)VpR(VP_EXHEAT_T4));
	WireSendDATA4.WireSend4.ExHeatTime0 = (u8)VpR(VP_EXHEAT_TIME);
	WireSendDATA4.WireSend4.ExHeatDeltaT = TempCorrect((s16)VpR(VP_EXHEAT_DT));

	/* 页3：VP 变更（含无 0F00 的数据录入）自动置位下发 */
	{
		u8 i;
		u8 diff = 0;

		if(!s_page3_sent_ok)
		{
			for(i = 0; i < 22; i++)
				s_page3_sent[i] = WireSendDATA3.buffer[i];
			s_page3_sent_ok = 1;
		}
		else
		{
			for(i = 0; i < 22; i++)
			{
				if(WireSendDATA3.buffer[i] != s_page3_sent[i])
				{
					diff = 1;
					break;
				}
			}
			/* 定时编辑页内不要因 DI 等字段差异自动下发（会把草稿 Sync 进缓冲） */
			if(diff && !Page3UiBusy())
			{
				Page3Changed = 1;
				if(Page3HoldCnt < 15)
					Page3HoldCnt = 15;
			}
		}
	}
}

void WireCtrlSend(void)
{
	static u8 SendIndex = 0;
	u8 SendBuffer[26];
	u8 i;

	if(!Send200msFlag)
		return;
	Send200msFlag = 0;

	/* 页3离开后清边沿；页4边沿留给 ApplyRecv 吞掉首帧旧回包后再清 */
	if(!Page3UiBusy())
		s_was_p3_busy = 0;

	Wire_SyncSendFromUi();

	/* Hold 按 200ms 节拍递减，避免只在页1发送时才减导致拖太久 */
	if(PowerHoldCnt)
	{
		PowerHoldCnt--;
		Page1Changed = 1;
	}
	if(PumpCtrlHoldCnt)
		PumpCtrlHoldCnt--;
	if(ModeHoldCnt)
	{
		ModeHoldCnt--;
		Page1Changed = 1;
	}
	if(Page3HoldCnt)
		Page3HoldCnt--;
	if(Page4HoldCnt)
		Page4HoldCnt--;

	switch(SendIndex)
	{
		case 0: /* 第1页：始终发；有变化用 A5 */
			if(Page1Changed)
			{
				SendBuffer[0] = 0xA5;
				Page1Changed = 0;
			}
			else
				SendBuffer[0] = 0x5A;
			for(i = 1; i < 23; i++)
				SendBuffer[i] = WireSendDATA1.buffer[i - 1];
			SendBuffer[23] = 0x00;
			SendBuffer[24] = CheckSumPrc(SendBuffer, 0, 24);
			SendBuffer[25] = 0xAA;
			UART5_SendStr(SendBuffer, 26);
			UART5_WaitTxIdle();

			if(DF3cnt != 0 && DF3cnt < 3)
			{
				DF3cnt++;
				Page1Changed = 1;
			}
			if(Ster3cnt != 0 && Ster3cnt < 3)
				Ster3cnt++;
			if(DF3cnt >= 3)
			{
				WireSendDATA1.WireSend1.Pages1Ctrl &= (u8)(~Bit7);
				DF3cnt = 0;
			}
			if(Ster3cnt >= 4)
			{
				WireSendDATA1.WireSend1.Pages1Ctrl &= (u8)(~Bit1);
				Ster3cnt = 0;
			}
			SendIndex++;
		break;

		case 1: /* 第2页：时钟，轮发 */
			SendBuffer[0] = 0xF5;
			for(i = 1; i < 23; i++)
				SendBuffer[i] = WireSendDATA2.buffer[i - 1];
			SendBuffer[23] = 0x01;
			SendBuffer[24] = CheckSumPrc(SendBuffer, 0, 24);
			SendBuffer[25] = 0x55;
			UART5_SendStr(SendBuffer, 26);
			UART5_WaitTxIdle();
			Page2Changed = 0;
			SendIndex++;
		break;

		case 2: /* 第3页：有变化才发 */
			if(Page3Changed)
			{
				Page3Changed = 0;
				SendBuffer[0] = 0xF5;
				for(i = 1; i < 23; i++)
					SendBuffer[i] = WireSendDATA3.buffer[i - 1];
				SendBuffer[23] = 0x02;
				SendBuffer[24] = CheckSumPrc(SendBuffer, 0, 24);
				SendBuffer[25] = 0x55;
				UART5_SendStr(SendBuffer, 26);
				UART5_WaitTxIdle();
				for(i = 0; i < 22; i++)
					s_page3_sent[i] = WireSendDATA3.buffer[i];
				s_page3_sent_ok = 1;
				if(Page3HoldCnt < 15)
					Page3HoldCnt = 15;
			}
			SendIndex++;
		break;

		case 3:
			/* 改参后 hold 期内反复发页4，避免机侧仍回旧值把屏拧回 */
			if(Page4Changed || Page4HoldCnt)
			{
				if(Page4Changed && Page4HoldCnt < 40)
					Page4HoldCnt = 40;
				Page4Changed = 0;
				SendBuffer[0] = 0xF5;
				for(i = 1; i < 23; i++)
					SendBuffer[i] = WireSendDATA4.buffer[i - 1];
				SendBuffer[23] = 0x03;
				SendBuffer[24] = CheckSumPrc(SendBuffer, 0, 24);
				SendBuffer[25] = 0x55;
				UART5_SendStr(SendBuffer, 26);
				UART5_WaitTxIdle();
			}
			SendIndex++;
		break;

		case 4:
			if(Page5Changed)
			{
				Page5Changed = 0;
				for(i = 0; i < 26; i++)
					SendBuffer[i] = 0;
				SendBuffer[0] = 0xF5;
				SendBuffer[3] = WireSendDATA5.WireSend5.SetZone2Temp;
				SendBuffer[23] = 0x04;
				SendBuffer[24] = CheckSumPrc(SendBuffer, 0, 24);
				SendBuffer[25] = 0x55;
				UART5_SendStr(SendBuffer, 26);
				UART5_WaitTxIdle();
			}
			SendIndex = 0;
		break;

		default:
			SendIndex = 0;
		break;
	}
}

/* 主页小图标刷新：对应 VP 开=1 关=0 */
static void HomeIcons_Update(void)
{
	u8 st, out1, out2;
	u8 wifi_st;
	u16 err;

	out1 = WireReceivedData1.WireReceive1.OutputStatus1;
	out2 = WireReceivedData2.WireReceive2.OutputStatus2;
	st = WireReceivedData1.WireReceive1.Status;
	err = WireReceivedData1.WireReceive1.ErrorCode;
	RuningMode = WireReceivedData1.WireReceive1.ModeRun;

	/* 故障码另址 3068/2017，不占 2005 */
	VpW(VP_FAULT_CODE, err ? (u16)(200 + err) : 0);
	VpW(VP_FAULT_CODE_OLD, err);

	/* 2005 WiFi */
	wifi_st = mcu_get_wifi_work_state();
	VpW(VP_ICO_WIFI, (wifi_st == WIFI_CONNECTED || wifi_st == WIFI_CONN_CLOUD) ? 1 : 0);

	/* 2006/2007 经济、离家 */
	VpW(VP_ECO_ICON, VpR(VP_ECO_SW) ? 1 : 0);
	VpW(VP_AWAY_ICON, VpR(VP_AWAY_SW) ? 1 : 0);

	/* 2008 排气 */
	VpW(VP_PURGE_ICON, (WireSendDATA1.WireSend1.PowerOn & Bit1) ? 1 : 0);

	/* 2009 生活热水定时 */
	VpW(VP_ICO_DHW_TIMER, VpR(VP_DHW_TIMER_EN) ? 1 : 0);

	/* 200A 静音：Status.B4=0 有静音 */
	VpW(VP_ICO_MUTE, (st & Bit4) ? 0 : 1);

	/* 200B 防冻：B2 防冻加热 / B7 防冻运行 */
	VpW(VP_ICO_ANTIFREEZE, ((st & Bit2) || (st & Bit7)) ? 1 : 0);

	/* 200C/200D 水箱/主水路电辅热 */
	VpW(VP_ICO_TANK_EH, (out1 & Bit6) ? 1 : 0);
	VpW(VP_ICO_MAIN_EH, (out1 & Bit7) ? 1 : 0);
	VpW(VP_TANK_EH_SW, (out1 & Bit6) ? 1 : 0);
	VpW(VP_MAIN_EH_SW, (out1 & Bit7) ? 1 : 0);
	VpW(VP_TANK_EH_SW_F, (out1 & Bit6) ? 1 : 0);
	VpW(VP_MAIN_EH_SW_F, (out1 & Bit7) ? 1 : 0);

	/* 200E 外部热源 */
	VpW(VP_ICO_EXHEAT, (out2 & Bit4) ? 1 : 0);

	/* 200F 除霜（Status.B0） */
	VpW(VP_ICO_DEFROST, (st & Bit0) ? 1 : 0);
	VpW(VP_DEFROST_SW, (st & Bit0) ? 1 : 0);

	/* 2016 杀菌运行 */
	VpW(VP_ICO_STER, (st & Bit1) ? 1 : 0);
}

static void ApplyRecvPage1(void)
{
	u16 u16temp;
	s16 t;
	u8 power;
	u8 hold;

	hold = (Page1Changed || PowerHoldCnt || ModeHoldCnt) ? 1 : 0;

	if(hold)
	{
		/* 本机正在下发开关机/模式：以发送缓冲为准，仍刷新动图/温度 */
		power = (WireSendDATA1.WireSend1.PowerOn & Bit0) ? 1 : 0;
	}
	else
	{
		power = (WireReceivedData1.WireReceive1.PowerOnFunctions & Bit0) ? 1 : 0;
		WireSendDATA1.WireSend1.PowerOn =
			(u8)((WireSendDATA1.WireSend1.PowerOn & (u8)(~Bit0)) | (power ? Bit0 : 0));
		VpW(VP_POWER_BTN, power);
		VpW(VP_POWER_BTN_OLD, power);
	}

	u16temp = WireReceivedData1.WireReceive1.ModeSet;
	/* 关机时勿用回包改 SetMode，否则再开丢制冷/热（回包常变 0x02） */
	if(u16temp != 0x00 && !hold && !ModeHoldCnt &&
		(WireSendDATA1.WireSend1.PowerOn & Bit0))
		WireSendDATA1.WireSend1.SetMode = (u8)u16temp;

	/* 主页热水/一区当前温：0.1℃；环境温仍整数℃ */
	t = TempAntiCor10(WireReceivedData1.WireReceive1.T1Temp);
	VpWS_RunTemp10(VP_HOME_Z1_TEMP, VP_HOME_Z1_TEMP_F, t);
	t = TempAntiCor10(WireReceivedData1.WireReceive1.T7Temp);
	VpWS_RunTemp10(VP_HOME_DHW_TEMP, VP_HOME_DHW_TEMP_F, t);
	t = TempAntiCor(WireReceivedData1.WireReceive1.T4Temp);
	VpWS_RunTemp(VP_HOME_AMB_TEMP, VP_HOME_AMB_TEMP_F, t);
	VpWS(VP_HOME_AMB_TEMP_OLD, t);

	/* 305A~C / 3065~66 / 动图：随开关机；关机显示 0=关机，勿把 0 当成制冷 */
	u16temp = WireReceivedData1.WireReceive1.ModeRun;

	if(!power || !(WireSendDATA1.WireSend1.PowerOn & Bit0))
	{
		Control_RememberSetMode(WireSendDATA1.WireSend1.SetMode);
		HomeAnim_StopAll();
		s_anim_wm = 0xFF;	/* 再开必须按当前模式重装起止 */
		VpW(VP_SET_MODE_ICON, 0);
		VpW(VP_RUN_MODE_ICON, 0);
		VpW(VP_AMB_TEMP_ICON, 0);
		VpW(VP_SET_MODE, 0);
		VpW(VP_RUN_MODE, 0);
	}
	else
	{
		u8 a_dhw, a_z1, a_z2;
		u8 setm, runm, src;
		u8 home_set, home_run;

		setm = WireSendDATA1.WireSend1.SetMode;
		/* hold 中只用本机设定，避免回包旧模式盖掉刚选的 */
		if(setm == 0 && !ModeHoldCnt)
			setm = WireReceivedData1.WireReceive1.ModeSet;
		if(setm == 0)
			setm = Control_RecallSetMode();
		if(setm == 0)
			setm = 0x02;
		WireSendDATA1.WireSend1.SetMode = setm;
		runm = (u8)u16temp;
		/* 主页 3065/3066：1冷2热…；设置 230A：1热2冷…（两套映射） */
		home_set = Mode_WireToHome(setm);
		home_run = home_set;
		VpW(VP_SET_MODE, home_set);
		VpW(VP_RUN_MODE, home_run);
		/* 模式 hold / 停留模式页50：勿冲掉 230A */
		if(!ModeHoldCnt && GetPageID() != PAGE_MODE_SEL_UI)
			VpW(VP_MODE_SEL, Mode_WireToSel(setm));
		VpW(VP_ZONE1_MODE, ((setm == 0x01) || (setm == 0x09)) ? 1 : 0);

		/* 热水：设定或运行任一带 0x08 就播；一区冷/热位任一有就播 */
		src = (u8)(runm | setm);
		a_dhw = (src & 0x08) ? 1 : 0;
		a_z1 = (src & 0x03) ? 1 : 0;
		a_z2 = a_z1;
		/*
		 * 开机态一律按当前模式维护一区起止：
		 * 模式变了/刚开机 → SyncPowered；未变 → 检查 SP 是否被翻页盖回制热9。
		 */
		if(s_anim_wm != setm)
		{
			s_anim_wm = setm;
			HomeAnim_SyncPowered(setm);
		}
		else
		{
			HomeAnim_UpdateZone1Icons();
			HomeAnim_SetTriplet(a_dhw, a_z1, a_z2);
		}
		VpW(VP_SET_MODE_ICON, 1);
		VpW(VP_RUN_MODE_ICON, 1);
		VpW(VP_AMB_TEMP_ICON, 1);
	}

	/* 设定页编辑中：不回写设定温度，避免加减被冲掉 */
	if(!SetTempUiBusy() && !hold)
	{
		u16temp = (u16)TempAntiCor2(WireReceivedData1.WireReceive1.Zone1TempSet);
		/*
		 * 一区冷/热分开存：线控只有一个 Zone1TempSet，
		 * 只写当前模式对应 VP，不动另一路（2022 冷 / 30A2 热）。
		 */
		if(VpR(VP_ZONE1_MODE))
		{
			VpW(VP_SET_ZONE1, u16temp);
			if(VpR(VP_UNIT) != 2)
				VpW(VP_SET_ZONE1_F, (u16)CtoF_Abs((s16)u16temp));
		}
		else
		{
			VpW(VP_SET_ZONE1_HEAT, u16temp);
			if(VpR(VP_UNIT) != 2)
				VpW(VP_SET_ZONE1_HEAT_F, (u16)CtoF_Abs((s16)u16temp));
		}
		VpW(VP_HOME_SET_Z1, u16temp);
		if(VpR(VP_UNIT) != 2)
			VpW(VP_HOME_SET_Z1_F, (u16)CtoF_Abs((s16)u16temp));
		WireSendDATA1.WireSend1.SetZone1Temp = WireReceivedData1.WireReceive1.Zone1TempSet;

		u16temp = (u16)TempAntiCor2(WireReceivedData1.WireReceive1.DHWSetTemp);
		VpW(VP_SET_DHW, u16temp);
		if(VpR(VP_UNIT) != 2)
			VpW(VP_SET_DHW_F, (u16)CtoF_Abs((s16)u16temp));
		WireSendDATA1.WireSend1.SetDHWTemp = WireReceivedData1.WireReceive1.DHWSetTemp;
	}

	HomeIcons_Update();

	/* 电辅热/定时当前水温：水箱T7、主水路Tin */
	t = TempAntiCor(WireReceivedData1.WireReceive1.T7Temp);
	VpWS_RunTemp(VP_TANK_EH_TEMP, VP_TANK_EH_TEMP_F, t);
	VpWS_RunTemp(VP_DHW_TIMER_CUR, VP_DHW_TIMER_CUR_F, t);
	VpWS_RunTemp(VP_STER_TIMER_CUR, VP_STER_TIMER_CUR_F, t);
	VpWS(VP_STER_CUR_TEMP, t);
	VpWS(VP_STER_CUR_TEMP_F, CtoF_Abs(t));	/* 20C0 */
	t = TempAntiCor(WireReceivedData1.WireReceive1.TinTemp);
	VpWS_RunTemp(VP_MAIN_EH_TEMP, VP_MAIN_EH_TEMP_F, t);

	/* 状态查询：按设计表序号写入 2070+(n-1) */
	StatusW(ST_HP, WireReceivedData1.WireReceive1.CapacityHP);
	StatusW(ST_POWER_NEED, WireReceivedData1.WireReceive1.PowerNeed);
	StatusW(ST_CAP_DEMAND, WireReceivedData1.WireReceive1.CapacityDemand);
	StatusWTemp10(ST_T1, TempAntiCor10(WireReceivedData1.WireReceive1.T1Temp));
	StatusWTemp10(ST_T7, TempAntiCor10(WireReceivedData1.WireReceive1.T7Temp));
	StatusWTemp10(ST_T4, TempAntiCor10(WireReceivedData1.WireReceive1.T4Temp));
	StatusWTemp10(ST_TIN, TempAntiCor10(WireReceivedData1.WireReceive1.TinTemp));
	StatusWTemp10(ST_TOUT, TempAntiCor10(WireReceivedData1.WireReceive1.ToutTemp));
	StatusWTemp10(ST_T1B, TempAntiCor10(WireReceivedData1.WireReceive1.T1BTemp));
	StatusWTemp10(ST_T2B, TempAntiCor10(WireReceivedData1.WireReceive1.T2BTemp));
	/* T2 板换盘管入口 — 设计表无单独栏，并入盘管相关；出口用 T2B */
	StatusW(ST_PUMP_SPD, WireReceivedData1.WireReceive1.PumpLevel);

	/* 强制水泵档位/测试模式可回读；2205 水泵控制类型以本地设置为准，避免冲掉 */
	if(!Page1Changed && !PowerHoldCnt)
	{
		if(!PumpCtrlHoldCnt)
		{
			/* 仅在机侧强制运行标志变化时，不强行清掉用户的「强制关」等选择 */
			VpW(VP_FORCE_PUMP, WireReceivedData1.WireReceive1.PumpLevel);
			VpW(VP_FORCE_PUMP_F, WireReceivedData1.WireReceive1.PumpLevel);
		}
		VpW(VP_TEST_MODE, WireReceivedData1.WireReceive1.TestModeReturn);
	}

	/* 仅变化置位，避免每次页1回包都全量刷 App */
	{
		u8 wm, app_mode, z1m;
		s16 around, wcur, fcur;
		u16 wset, fset, fail;

		wm = WireSendDATA1.WireSend1.SetMode;
		if(wm == 0)
			wm = WireReceivedData1.WireReceive1.ModeSet;
		if(wm == 0)
			wm = 0x02;
		app_mode = WifiDp_WireModeToApp(wm);
		z1m = ((wm == 0x01) || (wm == 0x09)) ? DP_ZONE_COOL : DP_ZONE_HEAT;
		around = TempAntiCor(WireReceivedData1.WireReceive1.T4Temp);
		wcur = TempAntiCor10(WireReceivedData1.WireReceive1.T7Temp);	/* 0.1℃，与 2018 一致 */
		fcur = TempAntiCor10(WireReceivedData1.WireReceive1.T1Temp);	/* 0.1℃，与 201A 一致 */
		wset = (u16)TempAntiCor2(WireReceivedData1.WireReceive1.DHWSetTemp);
		fset = (u16)TempAntiCor2(WireReceivedData1.WireReceive1.Zone1TempSet);
		fail = WireReceivedData1.WireReceive1.ErrorCode;

		if(power != WifiDpCache.switch_on)
			WifiDpFlag.sw = 1;
		if(app_mode != WifiDpCache.mode)
			WifiDpFlag.mode = 1;
		if(around != WifiDpCache.around_temp)
			WifiDpFlag.around = 1;
		if(wcur != WifiDpCache.water_cur)
			WifiDpFlag.water_cur = 1;
		if(fcur != WifiDpCache.first_cur)
			WifiDpFlag.first_cur = 1;
		if(wset != WifiDpCache.water_set)
			WifiDpFlag.water_set = 1;
		if(fset != WifiDpCache.first_set)
			WifiDpFlag.first_set = 1;
		if(fail != WifiDpCache.failure)
			WifiDpFlag.failure = 1;
		if(z1m != WifiDpCache.first_mode)
		{
			WifiDpFlag.first_mode = 1;
			WifiDpFlag.second_mode = 1;
		}
		{
			u8 runm = WireReceivedData1.WireReceive1.ModeRun;
			u8 wst = (!power) ? DP_ST_OFF : ((runm & 0x08) ? DP_ST_RUN : DP_ST_STANDBY);
			u8 zst = (!power) ? DP_ST_OFF : ((runm & 0x03) ? DP_ST_RUN : DP_ST_STANDBY);
			if(wst != WifiDpCache.water_status)
				WifiDpFlag.water_status = 1;
			if(zst != WifiDpCache.first_status)
				WifiDpFlag.first_status = 1;
			if(zst != WifiDpCache.second_status)
				WifiDpFlag.second_status = 1;
		}
	}
}

static void ApplyRecvPage2(void)
{
	u16 u16temp;
	s16 t;
	u16 pdt;

	/* 水泵ΔT → 设置 210B（0.1℃） */
	pdt = (u16)(((s16)WireReceivedData2.WireReceive2.DumpDeltaT - 60) * 5);
	if(pdt < 35)
		pdt = 35;
	else if(pdt > 80)
		pdt = 80;
	if(!Page1Changed)
	{
		VpW(VP_PUMP_DT, pdt);
		VpW(VP_PUMP_DT_F, pdt);
		VpW(VP_PUMP_DT_DISP, (u16)(pdt / 10));
		VpW(VP_PUMP_DT_DISP_F, (u16)(pdt / 10));
		WireSendDATA1.WireSend1.SetPumpDeltaTemp = WireReceivedData2.WireReceive2.DumpDeltaT;
	}

	/* 设计表序号 4~24、部分温度 */
	StatusW(ST_TARGET_FREQ, WireReceivedData2.WireReceive2.TargetFreq);
	StatusW(ST_RUN_FREQ, WireReceivedData2.WireReceive2.RuningFreq);
	StatusW(ST_AC_CURR, (u16)(WireReceivedData2.WireReceive2.ACCurrent * 2));
	StatusW(ST_AC_VOLT, (u16)(WireReceivedData2.WireReceive2.ACVolt / 2));
	/*
	 * Tw-2：协议 V6 MSend14 = 2T+60 → TempAntiCor=(raw-60)/2。
	 * 原先若把 raw 直接写到 201C 会显示约 97℃（实为约 18℃）。
	 * 0x00/0xFF 视为无效：保留上次有效值，避免刷成 0℃/32℉。
	 */
	{
		static s16 s_z2_run_c10 = 200;	/* 20.0℃，0.1℃ 单位 */
		u8 raw_tw2 = WireReceivedData2.WireReceive2.TW2In;
		u8 raw_z2set = WireReceivedData2.WireReceive2.Zone2TempSet;

		if(raw_tw2 != 0 && raw_tw2 != 0xFF)
		{
			t = TempAntiCor10(raw_tw2);	/* (raw-60)*5 → 0.1℃ */
			if(t < -400)
				t = -400;
			else if(t > 1000)
				t = 1000;
			s_z2_run_c10 = t;
			StatusWTemp10(ST_TW2, t);
		}
		else
			StatusWTemp10(ST_TW2, s_z2_run_c10);
		/* 201C/240A：一位小数 */
		VpWS_RunTemp10(VP_HOME_Z2_TEMP, VP_HOME_Z2_TEMP_F, s_z2_run_c10);

		/* 设定温度：与原屏一致，解码后钳位 25~75 */
		if(!SetTempUiBusy() && !Page5Changed)
		{
			u16temp = (u16)TempAntiCor2(raw_z2set);	/* 2T+30 */
			if(u16temp < 25)
				u16temp = 25;
			else if(u16temp > 75)
				u16temp = 75;
			VpWS_AbsF(VP_SET_ZONE2, VP_SET_ZONE2_F, (s16)u16temp);
			WireSendDATA5.WireSend5.SetZone2Temp = TempCorrect2((s16)u16temp);
		}
	}
	StatusWTemp10(ST_T5, (s16)(WireReceivedData2.WireReceive2.T5Temp * 10)); /* 排气℃→0.1 */
	StatusWTemp10(ST_SUCTION, TempAntiCor10(WireReceivedData2.WireReceive2.SuctionTemp));
	StatusWTemp10(ST_T3, TempAntiCor210(WireReceivedData2.WireReceive2.T3Temp));
	StatusW(ST_IPM, WireReceivedData2.WireReceive2.IPMTemp);
	StatusW(ST_PMV, (u16)(WireReceivedData2.WireReceive2.PMVOpenDegree * 4));
	/* 风机：存原始值，屏端按 /10 一位小数显示 */
	StatusW(ST_FAN_UP, WireReceivedData2.WireReceive2.FanUp);
	StatusW(ST_FAN_DN, WireReceivedData2.WireReceive2.FanDown);
	StatusW(ST_LIM1, WireReceivedData2.WireReceive2.FreqLimitReason1);	/* 24 209E */
	StatusW(ST_LIM2, WireReceivedData2.WireReceive2.FreqLimitReason2);	/* 25 20A0 */
	StatusW(ST_PWM, WireReceivedData2.WireReceive2.WaterRate);		/* 26 20A2 */

	VpW(VP_ICO_EXHEAT, (WireReceivedData2.WireReceive2.OutputStatus2 & Bit4) ? 1 : 0);

	{
		s16 z2c = (s16)VpR(VP_HOME_Z2_TEMP);
		u16 z2s = VpR(VP_SET_ZONE2);
		if(z2c != WifiDpCache.second_cur)
			WifiDpFlag.second_cur = 1;
		if(z2s != WifiDpCache.second_set)
			WifiDpFlag.second_set = 1;
	}
}

static void ApplyRecvPage3(void)
{
	s16 t;
	bit busy = Page3UiBusy();

	/* 本机改参未发完 / 短 hold：不回写 */
	if(Page3Changed || Page3HoldCnt)
	{
		s_was_p3_busy = busy;
		return;
	}
	/* 定时编辑页（含华氏51/52）停留期间绝不回写，避免温度/时间/周期跳回 */
	if(busy)
	{
		s_was_p3_busy = 1;
		return;
	}
	s_was_p3_busy = 0;

	WeekBitsToVp(WireReceivedData3.WireReceive3.DHWWeek, VP_DHW_WEEK0);
	WeekBitsToVp(WireReceivedData3.WireReceive3.DHWWeek, VP_DHW_REP0);
	WeekBitsToVp(WireReceivedData3.WireReceive3.SterWeek, VP_STER_WEEK0);
	WeekBitsToVp(WireReceivedData3.WireReceive3.SterWeek, VP_STER_REP0);
	/* 回写后同步软件真值+全选灯（避免与增量触控状态脱节） */
	Control_WeekStateReloadFromVp();
	VpW(VP_DHW_ON_H, WireReceivedData3.WireReceive3.DHWOnHour);
	VpW(VP_DHW_ON_M, WireReceivedData3.WireReceive3.DHWOnMinute);
	VpW(VP_DHW_OFF_H, WireReceivedData3.WireReceive3.DHWOffHour);
	VpW(VP_DHW_OFF_M, WireReceivedData3.WireReceive3.DHWOffMinute);
	VpW(VP_STER_ON_H, WireReceivedData3.WireReceive3.SterOnHour);
	VpW(VP_STER_ON_M, WireReceivedData3.WireReceive3.SterOnMinute);
	t = TempAntiCor2(WireReceivedData3.WireReceive3.SterTemp);
	VpW(VP_STER_TGT_C, (u16)t);
	VpW(VP_STER_SET_TEMP, (u16)t);
	/* 华氏下保留用户℉，避免 C→F 整数换算再进页差 1℃ */
	if(VpR(VP_UNIT) != 2)
	{
		VpW(VP_STER_TGT_F, (u16)CtoF_Abs(t));
		VpW(VP_STER_SET_TEMP_F, (u16)CtoF_Abs(t));
	}
	WeekBitsToVp(WireReceivedData3.WireReceive3.DHWWeek, VP_DHW_WEEK_DISP0);
	WeekBitsToVp(WireReceivedData3.WireReceive3.SterWeek, VP_STER_WEEK_DISP0);
	VpW(VP_DHW_ON_H2, WireReceivedData3.WireReceive3.DHWOnHour);
	VpW(VP_DHW_ON_M2, WireReceivedData3.WireReceive3.DHWOnMinute);
	VpW(VP_DHW_OFF_H2, WireReceivedData3.WireReceive3.DHWOffHour);
	VpW(VP_DHW_OFF_M2, WireReceivedData3.WireReceive3.DHWOffMinute);
	VpW(VP_STER_ON_H2, WireReceivedData3.WireReceive3.SterOnHour);
	VpW(VP_STER_ON_M2, WireReceivedData3.WireReceive3.SterOnMinute);

	if(WireReceivedData3.WireReceive3.MuteOnHour == 0xFF)
	{
		VpW(VP_MUTE_SW, 0);
		VpW(VP_MUTE_SW2, 0);
		VpW(VP_ICO_MUTE, 0);
	}
	else
	{
		VpW(VP_MUTE_SW, 1);
		VpW(VP_MUTE_SW2, 1);
		VpW(VP_ICO_MUTE, 1);
		VpW(VP_MUTE_ON_H, WireReceivedData3.WireReceive3.MuteOnHour);
		VpW(VP_MUTE_ON_M, WireReceivedData3.WireReceive3.MuteOnMinute);
		VpW(VP_MUTE_OFF_H, WireReceivedData3.WireReceive3.MuteOffHour);
		VpW(VP_MUTE_OFF_M, WireReceivedData3.WireReceive3.MuteOffMinute);
		VpW(VP_MUTE_ON_H2, WireReceivedData3.WireReceive3.MuteOnHour);
		VpW(VP_MUTE_ON_M2, WireReceivedData3.WireReceive3.MuteOnMinute);
		VpW(VP_MUTE_OFF_H2, WireReceivedData3.WireReceive3.MuteOffHour);
		VpW(VP_MUTE_OFF_M2, WireReceivedData3.WireReceive3.MuteOffMinute);
	}

	VpW(VP_DI1, WireReceivedData3.WireReceive3.DI1);
	VpW(VP_DI2, WireReceivedData3.WireReceive3.DI2);
	VpW(VP_DI3, WireReceivedData3.WireReceive3.DI3);
	VpW(VP_DI4, WireReceivedData3.WireReceive3.DI4);
	VpW(VP_DO1, WireReceivedData3.WireReceive3.DO1);
	VpW(VP_DO2, WireReceivedData3.WireReceive3.DO2);
	VpW(VP_DO3, WireReceivedData3.WireReceive3.DO3);

	/* FunctionSet2：B1第二温区 B5~7辅热功能 */
	{
		u8 fs = WireReceivedData3.WireReceive3.FunctionSet2;
		VpW(VP_ZONE2_SEL, (fs & Bit1) ? 1 : 0);
		VpW(VP_AUX_HEAT, (u16)((fs >> 5) & 0x07));
		VpW(VP_AUX_HEAT_EDIT, (u16)((fs >> 5) & 0x07));
		WireSendDATA3.WireSend3.FunctionSet = fs;
	}

	/* 定时 RAW 勿每次回包上报，否则 App 未保存编辑会被冲回 */
}

static void ApplyRecvPage4(void)
{
	u8 ea = WireReceivedData4.WireReceive4.EcoAway & 0x03;
	s16 t;
	bit busy = Page4UiBusy();

	/* 参数编辑中 / 刚改过：绝不回写，否则立刻跳回机侧旧值 */
	if(Page4Changed || Page4HoldCnt || busy)
	{
		s_was_p4_busy = 1;
		return;
	}
	/* 刚离开参数页的首帧回包仍可能是旧值，再挡一次 */
	if(s_was_p4_busy)
	{
		s_was_p4_busy = 0;
		if(Page4HoldCnt < 20)
			Page4HoldCnt = 20;
		return;
	}

	if(ea == 1)
	{
		VpW(VP_ECO_SW, 1);
		VpW(VP_ECO_ICON, 1);
		VpW(VP_AWAY_SW, 0);
		VpW(VP_AWAY_ICON, 0);
	}
	else if(ea == 2)
	{
		VpW(VP_ECO_SW, 0);
		VpW(VP_ECO_ICON, 0);
		VpW(VP_AWAY_SW, 1);
		VpW(VP_AWAY_ICON, 1);
	}
	else
	{
		VpW(VP_ECO_SW, 0);
		VpW(VP_ECO_ICON, 0);
		VpW(VP_AWAY_SW, 0);
		VpW(VP_AWAY_ICON, 0);
	}

	VpW(VP_CLIMATE_CURVE, WireReceivedData4.WireReceive4.HeatCurves);
	VpW(VP_CLIMATE_EDIT, WireReceivedData4.WireReceive4.HeatCurves);
	VpW(VP_COOL_CURVE_SEL, WireReceivedData4.WireReceive4.CoolCurves);
	WireSendDATA4.WireSend4.HeatCurves = WireReceivedData4.WireReceive4.HeatCurves;
	WireSendDATA4.WireSend4.CoolCurves = WireReceivedData4.WireReceive4.CoolCurves;

	t = TempAntiCor(WireReceivedData4.WireReceive4.HeatCurvesPara1);
	VpW_AbsF(VP_HEAT_CURVE1, VP_HEAT_CURVE1_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.HeatCurvesPara2);
	VpW_AbsF(VP_HEAT_CURVE2, VP_HEAT_CURVE2_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.HeatCurvesPara3);
	VpW_AbsF(VP_HEAT_CURVE3, VP_HEAT_CURVE3_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.HeatCurvesPara4);
	VpW_AbsF(VP_HEAT_CURVE4, VP_HEAT_CURVE4_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.CoolCurvesPara1);
	VpW_AbsF(VP_COOL_CURVE1, VP_COOL_CURVE1_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.CoolCurvesPara2);
	VpW_AbsF(VP_COOL_CURVE2, VP_COOL_CURVE2_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.CoolCurvesPara3);
	VpW_AbsF(VP_COOL_CURVE3, VP_COOL_CURVE3_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.CoolCurvesPara4);
	VpW_AbsF(VP_COOL_CURVE4, VP_COOL_CURVE4_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.HeatCurvesAdj);
	VpWS(VP_HEAT_CURVE_ADJ, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.CoolCurvesAdj);
	VpWS(VP_COOL_CURVE_ADJ, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.EcoCoolAdj);
	VpWS_DeltaF(VP_ECO_COOL_ADJ, VP_ECO_COOL_ADJ_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.AwayCoolAdj);
	VpWS_DeltaF(VP_AWAY_COOL_ADJ, VP_AWAY_COOL_ADJ_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.EcoHeatAdj);
	VpWS_DeltaF(VP_ECO_HEAT_ADJ, VP_ECO_HEAT_ADJ_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.AwayHeatAdj);
	VpWS_DeltaF(VP_AWAY_HEAT_ADJ, VP_AWAY_HEAT_ADJ_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.EcoDHWAdj);
	VpWS_DeltaF(VP_ECO_DHW_ADJ, VP_ECO_DHW_ADJ_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.ExHeatTemp);
	VpWS_AbsF(VP_HEAT_MIN_T4, VP_HEAT_MIN_T4_F, t);
	t = TempAntiCor(WireReceivedData4.WireReceive4.ExHeatT4S);
	VpWS_AbsF(VP_EXHEAT_T4, VP_EXHEAT_T4_F, t);
	VpW(VP_EXHEAT_TIME, WireReceivedData4.WireReceive4.ExHeatTime0);
	t = TempAntiCor(WireReceivedData4.WireReceive4.ExHeatDeltaT);
	VpWS_DeltaF(VP_EXHEAT_DT, VP_EXHEAT_DT_F, t);

	{
		u8 eco = (ea == 1) ? 1 : 0;
		u8 leave = (ea == 2) ? 1 : 0;
		if(eco != WifiDpCache.eco)
			WifiDpFlag.eco = 1;
		if(leave != WifiDpCache.leave)
			WifiDpFlag.leave = 1;
	}
}

static void ApplyRecvPage5(void)
{
	s16 t;

	/* 十六进制 IO/版本始终刷新；参数项仅在无本机改动时回写 */
	StatusW(ST_IDU_OUT1, WireReceivedData5.WireReceive5.IDUOut1);
	StatusW(ST_IDU_OUT2, WireReceivedData5.WireReceive5.IDUOut2);
	StatusW(ST_IDU_OUT3, WireReceivedData5.WireReceive5.IDUOut3);
	StatusW(ST_IDU_IN, WireReceivedData5.WireReceive5.IDUIn);
	StatusW(ST_ODU_OUT, WireReceivedData5.WireReceive5.ODUOut);
	StatusW(ST_ODU_IN, WireReceivedData5.WireReceive5.ODUIn);
	StatusW(ST_IDU_VER, WireReceivedData5.WireReceive5.IDUSoftVersion);
	StatusW(ST_ODU_VER, WireReceivedData5.WireReceive5.ODUSoftVersion);
	StatusW(ST_ODU_EE, WireReceivedData5.WireReceive5.ODUEEPROMVersion);

	/* 参数页启动温差等同屏编辑：页5回包也不得拧回 */
	if(Page5Changed || Page4Changed || Page4HoldCnt || Page4UiBusy())
		return;

	VpW(VP_DHW_PRIORITY, WireReceivedData5.WireReceive5.DHWPriority);
	t = TempAntiCor(WireReceivedData5.WireReceive5.DHWStartDelta);
	VpWS_DeltaF(VP_DHW_START_DT, VP_DHW_START_DT_F, t);
	t = TempAntiCor(WireReceivedData5.WireReceive5.HeatStartDelta);
	VpWS_DeltaF(VP_HEAT_START_DT, VP_HEAT_START_DT_F, t);
	t = TempAntiCor(WireReceivedData5.WireReceive5.CoolStartDelta);
	VpWS_DeltaF(VP_COOL_START_DT, VP_COOL_START_DT_F, t);
	t = TempAntiCor(WireReceivedData5.WireReceive5.HeatDHWSwitchDelta);
	VpWS(VP_HEAT_DHW_SW_DT, t);
	t = TempAntiCor(WireReceivedData5.WireReceive5.CoolDHWSwitchDelta);
	VpWS(VP_COOL_DHW_SW_DT, t);
}

void WireReceivedHandle(void)
{
	u8 i;
	u8 page;
	u8 endc;

	/* UART5 RS485：满 26 字节且帧间隔静默后解析 */
	if(!(uart5_rx_count >= 26 && Uart5_TTL_Status == 0))
		return;

	uart5_rx_count = 0;
	if(Uart5_Rx[0] != 0xAA)
		return;
	if(CheckSumPrc(Uart5_Rx, 0, 24) != Uart5_Rx[24])
		return;

	page = Uart5_Rx[23];
	endc = Uart5_Rx[25];
	if(page == 0 && endc != 0xAA)
		return;
	if(page != 0 && endc != 0x55)
		return;

	switch(page)
	{
		case 0:
			for(i = 1; i < 23; i++)
				WireReceivedData1.buffer[i - 1] = Uart5_Rx[i];
			ApplyRecvPage1();
		break;
		case 1:
			for(i = 1; i < 23; i++)
				WireReceivedData2.buffer[i - 1] = Uart5_Rx[i];
			ApplyRecvPage2();
		break;
		case 2:
			for(i = 1; i < 23; i++)
				WireReceivedData3.buffer[i - 1] = Uart5_Rx[i];
			ApplyRecvPage3();
		break;
		case 3:
			for(i = 1; i < 23; i++)
				WireReceivedData4.buffer[i - 1] = Uart5_Rx[i];
			ApplyRecvPage4();
		break;
		case 4:
			for(i = 1; i < 23; i++)
				WireReceivedData5.buffer[i - 1] = Uart5_Rx[i];
			ApplyRecvPage5();
		break;
		default:
		break;
	}
}

/* 触控侧：手动杀菌/除霜置位后连发几次 */
void Wire_TriggerSterOnce(void)
{
	WireSendDATA1.WireSend1.Pages1Ctrl |= Bit1;
	Ster3cnt = 1;
	Page1Changed = 1;
}

void Wire_TriggerDefrostOnce(void)
{
	WireSendDATA1.WireSend1.Pages1Ctrl |= Bit7;
	DF3cnt = 1;
	Page1Changed = 1;
}
