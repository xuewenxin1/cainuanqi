/******************************************************************************
  control.c - 七寸屏中文界面触控（英文界面暂空）
  页：0/1主页 2~4设温 5菜单 13/54状态 27/53电辅热 31/65设定返回
       33/58参数 51/52华氏定时 66~68华氏设温
  触控键见 control.h VP 宏
******************************************************************************/

#include "control.h"
#include "sys.h"
#include "rtc.h"
#include "wirecommunicate.h"
#include "mcu_api.h"
#include "wifi.h"
#include "wifi_dp.h"
#include "ErrorHistory.h"

u16 key_down_delay = 0;
u16 APP_down_delay = 0;
u16 getDar1 = 0;
u16 key_dowm = 0;

u16 Language_Num = 23;
bit TimerEnable = FALSE;
u8 TimerSet[4] = {0, 0, 0, 0};
bit LockKeyCountEnalbe = 0;
u16 LockKeyCount = 0;
u8 SetTempOld_HeatC = 26, SetTempOld_HeatF = 86;
u8 SetTempOld_CoolC = 26, SetTempOld_CoolF = 86;
u8 SetTempOld_AutoC = 26, SetTempOld_AutoF = 86;
u8 SetTemp_CoolLower_C = 16, SetTemp_CoolUpper_C = 32;
u8 SetTemp_HeatLower_C = 16, SetTemp_HeatUpper_C = 32;
u8 SetTemp_CoolLower_F = 60, SetTemp_CoolUpper_F = 90;
u8 SetTemp_HeatLower_F = 60, SetTemp_HeatUpper_F = 90;
bit Screensaver_Enable = FALSE;
u16 Screensaver_Count = 0;
bit OTAReload_Delay = FALSE;
bit WiFi_Tuya_Reseting = FALSE;
u16 Defrosting = FALSE;
u16 Electric_Heating = FALSE;
u8 SetPara_Addr = 0;

/* 设定页取消用备份 */
static u16 s_bak_dhw = 0, s_bak_z1 = 0, s_bak_z2 = 0;
static u16 s_bak_dhw_week[7];
static u16 s_bak_ster_week[7];
static u16 s_bak_dhw_timer[5];	/* tgtC,onH,onM,offH,offM */
static u16 s_bak_ster_timer[3];	/* tgtC,onH,onM（无结束时分） */
static u16 s_bak_dhw_tgt_f;		/* 华氏定时目标，取消时单独还原 */
static u16 s_bak_ster_tgt_f;
static u16 s_bak_dhw_en;		/* 定时开关，未保存返回要还原 */
static u16 s_bak_ster_en;
static u16 s_bak_mute[5];		/* en,onH,onM,offH,offM */
static u8 s_timer_skip_restore;	/* 刚点保存并生效，离页勿还原 */
/*
 * 星期软件真值：TouchConfig 为循环增量 0↔1，屏已改好 VP。
 * 软件只做三路镜像同步 + 全选灯，禁止再取反（再取反会单点不动）。
 */
static u8 s_dhw_rep_st[7];
static u8 s_ster_rep_st[7];
static u16 s_last_page = 0xFFFF;
static u8 s_key_val = 0;		/* 0x0F00 读到的 VP 低字节（键值或增量后值） */
static u16 s_bak_mode_sel = 1;	/* 进模式页时备份 230A，取消还原 */
static u8 s_rtc_home_guard = 0;	/* 时间保存后短时强制回主页，避免屏跳页4 */
static u8 s_boot_home_guard = 80;	/* 上电约 0.8s 强制℃主页0，防屏默认页1 */
/* 童锁：对齐七寸屏1（2030/2031/2032 → 本工程 3060/3061/3062） */
static bit s_lock_done = 0;
static bit s_lock_need_release = 0;	/* 已切换，松手前不再计时 */
static u16 s_lock_cooldown = 0;
static u16 s_lock_touch_age = 0xFFFF;	/* 距上次锁触摸的主循环拍数 */

static u8 value0F00[4] = {0};

char GetValue0F00(void)
{
	u8 cleanData[4] = {0, 0, 0, 0};
	u16 vp_data = 0;

	/*
	 * T5L 0x0F00（2 字）：D3=0x5A，D2:D1=变量地址，D0=长度(字)。
	 * D0 不是键值！键值/新数据已写在该 VP 里，必须读 VP。
	 */
	read_dgus_vp(DHW_0F00, value0F00, 2);
	if(value0F00[0] == 0x5A)
	{
		getDar1 = ((u16)value0F00[1] << 8) | value0F00[2];
		read_dgus_vp((u32)getDar1, (u8 *)&vp_data, 1);
		s_key_val = (u8)(vp_data & 0xFF);
		write_dgus_vp(DHW_0F00, cleanData, 2);
		return 1;
	}
	return 0;
}

static bit IsLockKey(u16 addr)
{
	if(addr == VP_LOCK0 || addr == VP_LOCK1 || addr == VP_LOCK2 || addr == VP_LOCK_ICON)
		return 1;
	if(addr == VP_LOCK0_OLD || addr == VP_LOCK1_OLD || addr == VP_LOCK2_OLD)
		return 1;
	return 0;
}

u16 GetPageID(void)
{
	u16 usPID = 0;

	read_dgus_vp(PIC_NOW, (u8 *)&usPID, 1);
	return usPID;
}

static void VpWrite1(u16 addr, u16 v)
{
	write_dgus_vp((u32)addr, (u8 *)&v, 1);
}

static u16 VpRead1(u16 addr)
{
	u16 v = 0;

	read_dgus_vp((u32)addr, (u8 *)&v, 1);
	return v;
}

static void VpCopyWord(u16 src, u16 dst)
{
	VpWrite1(dst, VpRead1(src));
}

static void VpCopyRange(u16 src, u16 dst, u8 n)
{
	u8 i;

	for(i = 0; i < n; i++)
		VpCopyWord((u16)(src + i), (u16)(dst + i));
}

static void VpFillRange(u16 addr, u8 n, u16 v)
{
	u8 i;

	for(i = 0; i < n; i++)
		VpWrite1((u16)(addr + i), v);
}

static u16 s_unit_last = 1;

static bit IsUnitF(void)
{
	/* 以本机记忆为准，避免屏端把 2033 改回 1 导致卡在页0 */
	if(s_unit_last == 2)
		return 1;
	return 0;
}

void Control_SetUnitLast(u16 unit)
{
	if(unit != 1 && unit != 2)
		return;
	s_unit_last = unit;
	VpWrite1(VP_UNIT, unit);
}

/* 3052：0制热 1制冷 */
static bit IsZone1Cool(void)
{
	return (VpRead1(VP_ZONE1_MODE) != 0) ? 1 : 0;
}

static s16 CtoF_Abs(s16 c)
{
	return (s16)((c * 9) / 5 + 32);
}

/* 0.1℃ → 0.1℉（主页当前温一位小数） */
static s16 CtoF_Abs10(s16 c10)
{
	return (s16)((c10 * 9) / 5 + 320);
}

static s16 CtoF_Delta(s16 c)
{
	return (s16)((c * 9) / 5);
}

static void SyncAbsFromC(u16 addr_c, u16 addr_f)
{
	VpWrite1(addr_f, (u16)CtoF_Abs((s16)VpRead1(addr_c)));
}

static void SyncAbsFromC10(u16 addr_c, u16 addr_f)
{
	VpWrite1(addr_f, (u16)CtoF_Abs10((s16)VpRead1(addr_c)));
}

static void SyncDeltaFromC(u16 addr_c, u16 addr_f)
{
	VpWrite1(addr_f, (u16)CtoF_Delta((s16)VpRead1(addr_c)));
}

/* 主页 30A6/30A8 ← 当前模式设定（制冷2022 / 制热30A2），设置页地址不动 */
/* 一区冷/热本地记忆，防止互相覆盖；掉电另有 Flash */
static u16 s_z1_cool_c = 18;
static u16 s_z1_heat_c = 35;

static void Zone1_ClampCool(u16 *t)
{
	if(*t < 5 || *t > 30)
		*t = 18;
}

static void Zone1_ClampHeat(u16 *t)
{
	if(*t < 15 || *t > 65)
		*t = 35;
}

static void Zone1_LoadBanksFromVp(void)
{
	s_z1_cool_c = VpRead1(VP_SET_ZONE1);
	s_z1_heat_c = VpRead1(VP_SET_ZONE1_HEAT);
	Zone1_ClampCool(&s_z1_cool_c);
	Zone1_ClampHeat(&s_z1_heat_c);
	VpWrite1(VP_SET_ZONE1, s_z1_cool_c);
	VpWrite1(VP_SET_ZONE1_HEAT, s_z1_heat_c);
	SyncAbsFromC(VP_SET_ZONE1, VP_SET_ZONE1_F);
	SyncAbsFromC(VP_SET_ZONE1_HEAT, VP_SET_ZONE1_HEAT_F);
}

static void Zone1_RememberFromVp(void)
{
	if(IsZone1Cool())
	{
		s_z1_cool_c = VpRead1(VP_SET_ZONE1);
		Zone1_ClampCool(&s_z1_cool_c);
		VpWrite1(VP_SET_ZONE1, s_z1_cool_c);
	}
	else
	{
		s_z1_heat_c = VpRead1(VP_SET_ZONE1_HEAT);
		Zone1_ClampHeat(&s_z1_heat_c);
		VpWrite1(VP_SET_ZONE1_HEAT, s_z1_heat_c);
	}
}

static void Zone1_SyncHomeSet(void)
{
	u16 t;

	/* 先把两路 VP 与本地记忆对齐，再刷主页 */
	if(IsZone1Cool())
	{
		s_z1_cool_c = VpRead1(VP_SET_ZONE1);
		Zone1_ClampCool(&s_z1_cool_c);
		VpWrite1(VP_SET_ZONE1, s_z1_cool_c);
		/* 恢复制热路，避免被误改成同一值 */
		VpWrite1(VP_SET_ZONE1_HEAT, s_z1_heat_c);
		t = s_z1_cool_c;
	}
	else
	{
		s_z1_heat_c = VpRead1(VP_SET_ZONE1_HEAT);
		Zone1_ClampHeat(&s_z1_heat_c);
		VpWrite1(VP_SET_ZONE1_HEAT, s_z1_heat_c);
		VpWrite1(VP_SET_ZONE1, s_z1_cool_c);
		t = s_z1_heat_c;
	}
	VpWrite1(VP_HOME_SET_Z1, t);
	{
		u16 p = GetPageID();
		if(p != PAGE_SET_ZONE1_F && p != PAGE_SET_ZONE1_HEAT_F &&
			p != PAGE_HOME_F && p != PAGE_SET_DHW_F && p != PAGE_SET_ZONE2_F)
		{
			SyncAbsFromC(VP_HOME_SET_Z1, VP_HOME_SET_Z1_F);
			SyncAbsFromC(VP_SET_ZONE1, VP_SET_ZONE1_F);
			SyncAbsFromC(VP_SET_ZONE1_HEAT, VP_SET_ZONE1_HEAT_F);
		}
	}
}

/* App 改模式后：主页一区设定跟随冷/热记忆 */
void Control_ApplyAppModeUi(void)
{
	Zone1_SyncHomeSet();
}

static void GotoHomeByUnit(void)
{
	if(IsUnitF())
		Page_Change_Handler(PAGE_HOME_F);
	else
		Page_Change_Handler(PAGE_HOME_C);
}

/* 定时/静音保存取消：摄氏31 华氏65 */
static void GotoSettingByUnit(void)
{
	if(IsUnitF())
		Page_Change_Handler(PAGE_SETTING_F);
	else
		Page_Change_Handler(PAGE_SETTING_C);
}

/* 设置区 → 显示区：静音时段 */
static void SyncMuteSetToDisp(void)
{
	VpCopyWord(VP_MUTE_ON_H, VP_MUTE_ON_H2);
	VpCopyWord(VP_MUTE_ON_M, VP_MUTE_ON_M2);
	VpCopyWord(VP_MUTE_OFF_H, VP_MUTE_OFF_H2);
	VpCopyWord(VP_MUTE_OFF_M, VP_MUTE_OFF_M2);
	VpWrite1(VP_ICO_MUTE, VpRead1(VP_MUTE_SW) ? 1 : 0);
}

/* 显示区草稿 → 设置区（保存前 / 改 H2 时） */
static void SyncMuteDispToSet(void)
{
	VpCopyWord(VP_MUTE_ON_H2, VP_MUTE_ON_H);
	VpCopyWord(VP_MUTE_ON_M2, VP_MUTE_ON_M);
	VpCopyWord(VP_MUTE_OFF_H2, VP_MUTE_OFF_H);
	VpCopyWord(VP_MUTE_OFF_M2, VP_MUTE_OFF_M);
}

static void SyncDhwDispToSet(void)
{
	VpCopyWord(VP_DHW_ON_H2, VP_DHW_ON_H);
	VpCopyWord(VP_DHW_ON_M2, VP_DHW_ON_M);
	VpCopyWord(VP_DHW_OFF_H2, VP_DHW_OFF_H);
	VpCopyWord(VP_DHW_OFF_M2, VP_DHW_OFF_M);
}

static void SyncSterDispToSet(void)
{
	VpCopyWord(VP_STER_ON_H2, VP_STER_ON_H);
	VpCopyWord(VP_STER_ON_M2, VP_STER_ON_M);
}

/* 7 天全 1 则全选=1，否则清全选（全选灯跟星期走，不能一直亮） */
static void SyncDhwRepAllFlag(void)
{
	u8 i;
	u16 all = 1;

	for(i = 0; i < 7; i++)
	{
		if(!s_dhw_rep_st[i])
		{
			all = 0;
			break;
		}
	}
	VpWrite1(VP_DHW_REP_ALL, all);
}

static void SyncSterRepAllFlag(void)
{
	u8 i;
	u16 all = 1;

	for(i = 0; i < 7; i++)
	{
		if(!s_ster_rep_st[i])
		{
			all = 0;
			break;
		}
	}
	VpWrite1(VP_STER_REP_ALL, all);
}

static void DhwRepLoadFromVp(void)
{
	u8 i;

	for(i = 0; i < 7; i++)
		s_dhw_rep_st[i] = VpRead1((u16)(VP_DHW_REP0 + i)) ? 1 : 0;
}

static void SterRepLoadFromVp(void)
{
	u8 i;

	for(i = 0; i < 7; i++)
		s_ster_rep_st[i] = VpRead1((u16)(VP_STER_REP0 + i)) ? 1 : 0;
}

/* 软件真值 → 3030/2040/2268 + 全选灯 */
static void DhwRepCommit(void)
{
	u8 i;

	for(i = 0; i < 7; i++)
	{
		u16 v = s_dhw_rep_st[i] ? 1 : 0;
		VpWrite1((u16)(VP_DHW_REP0 + i), v);
		VpWrite1((u16)(VP_DHW_WEEK0 + i), v);
		VpWrite1((u16)(VP_DHW_WEEK_DISP0 + i), v);
	}
	SyncDhwRepAllFlag();
}

static void SterRepCommit(void)
{
	u8 i;

	for(i = 0; i < 7; i++)
	{
		u16 v = s_ster_rep_st[i] ? 1 : 0;
		VpWrite1((u16)(VP_STER_REP0 + i), v);
		VpWrite1((u16)(VP_STER_WEEK0 + i), v);
		VpWrite1((u16)(VP_STER_WEEK_DISP0 + i), v);
	}
	SyncSterRepAllFlag();
}

/* 全选键值=0：点击一次 = 七天全亮（不靠键值内容判断） */
static void DhwRepSelectAll(void)
{
	u8 i;

	for(i = 0; i < 7; i++)
		s_dhw_rep_st[i] = 1;
	DhwRepCommit();
}

static void SterRepSelectAll(void)
{
	u8 i;

	for(i = 0; i < 7; i++)
		s_ster_rep_st[i] = 1;
	SterRepCommit();
}

/* 单日：采用屏循环增量后的 VP 值，再刷镜像并更新全选灯 */
static void DhwRepApplyTouch(u8 off, u16 addr)
{
	if(off > 6)
		return;
	s_dhw_rep_st[off] = VpRead1(addr) ? 1 : 0;
	DhwRepCommit();
}

static void SterRepApplyTouch(u8 off, u16 addr)
{
	if(off > 6)
		return;
	s_ster_rep_st[off] = VpRead1(addr) ? 1 : 0;
	SterRepCommit();
}

/* 线控回写/进定时页：VP → 软件真值 + 全选灯 */
void Control_WeekStateReloadFromVp(void)
{
	DhwRepLoadFromVp();
	SterRepLoadFromVp();
	SyncDhwRepAllFlag();
	SyncSterRepAllFlag();
}

/* 设置区 → 显示区：生活热水定时（3030/3028/3026 → 2040/2268/225B/2112） */
static void SyncDhwSetToDisp(void)
{
	DhwRepCommit();	/* 软件真值刷 3030/2040/2268 + 全选灯 */
	VpCopyWord(VP_DHW_ON_H, VP_DHW_ON_H2);
	VpCopyWord(VP_DHW_ON_M, VP_DHW_ON_M2);
	VpCopyWord(VP_DHW_OFF_H, VP_DHW_OFF_H2);
	VpCopyWord(VP_DHW_OFF_M, VP_DHW_OFF_M2);
	/* 华氏下 F 为目标真值，禁止 C→F 整数换算导致再进页温度差 1 */
	if(!IsUnitF())
		SyncAbsFromC(VP_DHW_TGT_C, VP_DHW_TGT_F);
	VpCopyWord(VP_DHW_TIMER_EN, VP_DHW_TIMER_EN_F);
	VpWrite1(VP_ICO_DHW_TIMER, VpRead1(VP_DHW_TIMER_EN) ? 1 : 0);
}

/* 设置区 → 显示区：杀菌定时（仅开始时分） */
static void SyncSterSetToDisp(void)
{
	SterRepCommit();
	VpCopyWord(VP_STER_ON_H, VP_STER_ON_H2);
	VpCopyWord(VP_STER_ON_M, VP_STER_ON_M2);
	if(!IsUnitF())
		SyncAbsFromC(VP_STER_TGT_C, VP_STER_TGT_F);
	else
	{
		/* ℉：304B/20C2 跟随已保存的 F 目标，避免与 2116 不一致 */
		VpWrite1(VP_STER_SET_TEMP_F, VpRead1(VP_STER_TGT_F));
		VpWrite1(VP_STER_SET_TEMP, VpRead1(VP_STER_TGT_C));
	}
	VpCopyWord(VP_STER_TIMER_EN, VP_STER_TIMER_EN_F);
	if(!IsUnitF())
		VpWrite1(VP_STER_SET_TEMP, VpRead1(VP_STER_TGT_C));
}

static void SyncTimerDispMirrors(void)
{
	SyncMuteSetToDisp();
	SyncDhwSetToDisp();
	SyncSterSetToDisp();
}

/* 参数 ℃→℉ */
static void InitParamFFromC(void)
{
	SyncDeltaFromC(VP_DHW_START_DT, VP_DHW_START_DT_F);
	SyncDeltaFromC(VP_HEAT_START_DT, VP_HEAT_START_DT_F);
	SyncDeltaFromC(VP_COOL_START_DT, VP_COOL_START_DT_F);
	SyncDeltaFromC(VP_ECO_COOL_ADJ, VP_ECO_COOL_ADJ_F);
	SyncDeltaFromC(VP_AWAY_COOL_ADJ, VP_AWAY_COOL_ADJ_F);
	SyncDeltaFromC(VP_ECO_HEAT_ADJ, VP_ECO_HEAT_ADJ_F);
	SyncDeltaFromC(VP_AWAY_HEAT_ADJ, VP_AWAY_HEAT_ADJ_F);
	SyncDeltaFromC(VP_ECO_DHW_ADJ, VP_ECO_DHW_ADJ_F);
	SyncAbsFromC(VP_HEAT_MIN_T4, VP_HEAT_MIN_T4_F);
	SyncAbsFromC(VP_EXHEAT_T4, VP_EXHEAT_T4_F);
	SyncDeltaFromC(VP_EXHEAT_DT, VP_EXHEAT_DT_F);
	VpCopyWord(VP_PUMP_DT, VP_PUMP_DT_F);
	VpCopyWord(VP_PUMP_DT_DISP, VP_PUMP_DT_DISP_F);
	VpCopyWord(VP_FORCE_PUMP, VP_FORCE_PUMP_F);
	SyncAbsFromC(VP_HEAT_CURVE1, VP_HEAT_CURVE1_F);
	SyncAbsFromC(VP_HEAT_CURVE2, VP_HEAT_CURVE2_F);
	SyncAbsFromC(VP_HEAT_CURVE3, VP_HEAT_CURVE3_F);
	SyncAbsFromC(VP_HEAT_CURVE4, VP_HEAT_CURVE4_F);
	SyncAbsFromC(VP_COOL_CURVE1, VP_COOL_CURVE1_F);
	SyncAbsFromC(VP_COOL_CURVE2, VP_COOL_CURVE2_F);
	SyncAbsFromC(VP_COOL_CURVE3, VP_COOL_CURVE3_F);
	SyncAbsFromC(VP_COOL_CURVE4, VP_COOL_CURVE4_F);
}

/* 参数 ℉→℃（线控用℃） */
static void SyncParamCFromF(void)
{
	u16 f;

	f = VpRead1(VP_DHW_START_DT_F);
	VpWrite1(VP_DHW_START_DT, (u16)(((s16)f * 5) / 9));
	f = VpRead1(VP_HEAT_START_DT_F);
	VpWrite1(VP_HEAT_START_DT, (u16)(((s16)f * 5) / 9));
	f = VpRead1(VP_COOL_START_DT_F);
	VpWrite1(VP_COOL_START_DT, (u16)(((s16)f * 5) / 9));
	f = VpRead1(VP_ECO_COOL_ADJ_F);
	VpWrite1(VP_ECO_COOL_ADJ, (u16)(((s16)f * 5) / 9));
	f = VpRead1(VP_AWAY_COOL_ADJ_F);
	VpWrite1(VP_AWAY_COOL_ADJ, (u16)(((s16)f * 5) / 9));
	f = VpRead1(VP_ECO_HEAT_ADJ_F);
	VpWrite1(VP_ECO_HEAT_ADJ, (u16)(((s16)f * 5) / 9));
	f = VpRead1(VP_AWAY_HEAT_ADJ_F);
	VpWrite1(VP_AWAY_HEAT_ADJ, (u16)(((s16)f * 5) / 9));
	f = VpRead1(VP_ECO_DHW_ADJ_F);
	VpWrite1(VP_ECO_DHW_ADJ, (u16)(((s16)f * 5) / 9));
	f = VpRead1(VP_HEAT_MIN_T4_F);
	VpWrite1(VP_HEAT_MIN_T4, (u16)(((s16)f - 32) * 5 / 9));
	f = VpRead1(VP_EXHEAT_T4_F);
	VpWrite1(VP_EXHEAT_T4, (u16)(((s16)f - 32) * 5 / 9));
	f = VpRead1(VP_EXHEAT_DT_F);
	VpWrite1(VP_EXHEAT_DT, (u16)(((s16)f * 5) / 9));
	VpCopyWord(VP_PUMP_DT_F, VP_PUMP_DT);
	VpCopyWord(VP_PUMP_DT_DISP_F, VP_PUMP_DT_DISP);
	VpCopyWord(VP_FORCE_PUMP_F, VP_FORCE_PUMP);
	f = VpRead1(VP_HEAT_CURVE1_F);
	VpWrite1(VP_HEAT_CURVE1, (u16)(((s16)f - 32) * 5 / 9));
	f = VpRead1(VP_HEAT_CURVE2_F);
	VpWrite1(VP_HEAT_CURVE2, (u16)(((s16)f - 32) * 5 / 9));
	f = VpRead1(VP_HEAT_CURVE3_F);
	VpWrite1(VP_HEAT_CURVE3, (u16)(((s16)f - 32) * 5 / 9));
	f = VpRead1(VP_HEAT_CURVE4_F);
	VpWrite1(VP_HEAT_CURVE4, (u16)(((s16)f - 32) * 5 / 9));
	f = VpRead1(VP_COOL_CURVE1_F);
	VpWrite1(VP_COOL_CURVE1, (u16)(((s16)f - 32) * 5 / 9));
	f = VpRead1(VP_COOL_CURVE2_F);
	VpWrite1(VP_COOL_CURVE2, (u16)(((s16)f - 32) * 5 / 9));
	f = VpRead1(VP_COOL_CURVE3_F);
	VpWrite1(VP_COOL_CURVE3, (u16)(((s16)f - 32) * 5 / 9));
	f = VpRead1(VP_COOL_CURVE4_F);
	VpWrite1(VP_COOL_CURVE4, (u16)(((s16)f - 32) * 5 / 9));
}

/* 按当前温标同步：℉以 F 为准写 C；℃以 C 为准写 F */
static void SyncParamCFByUnit(void)
{
	if(IsUnitF())
		SyncParamCFromF();
	else
		InitParamFFromC();
}

static bit IsParamPage(u16 page)
{
	if(page == PAGE_PARAM_C || page == PAGE_PARAM_F)
		return 1;
	if(page >= 34 && page <= 45)
		return 1;
	if(page >= 47 && page <= 49)
		return 1;
	if(page >= 59 && page <= 64)
		return 1;
	return 0;
}

static void SyncParamFMirrors(void)
{
	/* 禁止在加减过程中调用；仅进/出参数页、切温标时同步 */
}

void Control_SyncTimeSetFromDisplay(void)
{
	u16 y;

	/* 主页 2010~2014 → 设置 3000/3002~3005（3001 空）；年一律四位 */
	y = VpRead1(VP_DISP_YEAR);
	if(y < 100)
		y = (u16)(y + 2000);
	VpWrite1(VP_TIMESET_YEAR, y);
	VpCopyWord(VP_DISP_MONTH, VP_TIMESET_MONTH);
	VpCopyWord(VP_DISP_DAY, VP_TIMESET_DAY);
	VpCopyWord(VP_DISP_HOUR, VP_TIMESET_HOUR);
	VpCopyWord(VP_DISP_MIN, VP_TIMESET_MIN);
}

static bit IsTimerEditPage(u16 p)
{
	if(p == PAGE_DHW_TIMER_C || p == PAGE_DHW_TIMER_F)
		return 1;
	if(p == PAGE_STER_TIMER_C || p == PAGE_STER_TIMER_F)
		return 1;
	if(p == PAGE_MUTE_TIMER_C)
		return 1;
	return 0;
}

/* 设定 hub / 主页 / 菜单：从这些页进定时才开新备份会话 */
static bit IsTimerHubPage(u16 p)
{
	if(p == PAGE_SETTING_C || p == PAGE_SETTING_F)
		return 1;
	if(p == PAGE_HOME_C || p == PAGE_HOME_F || p == PAGE_MENU)
		return 1;
	if(p == 0xFFFF)
		return 1;
	return 0;
}

static void BackupDhwTimer(void)
{
	u8 i;

	s_bak_dhw = VpRead1(VP_SET_DHW);
	s_bak_dhw_en = VpRead1(VP_DHW_TIMER_EN) ? 1 : 0;
	s_bak_dhw_timer[0] = VpRead1(VP_DHW_TGT_C);
	s_bak_dhw_timer[1] = VpRead1(VP_DHW_ON_H);
	s_bak_dhw_timer[2] = VpRead1(VP_DHW_ON_M);
	s_bak_dhw_timer[3] = VpRead1(VP_DHW_OFF_H);
	s_bak_dhw_timer[4] = VpRead1(VP_DHW_OFF_M);
	s_bak_dhw_tgt_f = VpRead1(VP_DHW_TGT_F);
	for(i = 0; i < 7; i++)
		s_bak_dhw_week[i] = s_dhw_rep_st[i];
}

static void RestoreDhwTimer(void)
{
	u8 i;

	VpWrite1(VP_SET_DHW, s_bak_dhw);
	VpWrite1(VP_DHW_TIMER_EN, s_bak_dhw_en);
	VpWrite1(VP_DHW_TIMER_EN_F, s_bak_dhw_en);
	VpWrite1(VP_ICO_DHW_TIMER, s_bak_dhw_en ? 1 : 0);
	VpWrite1(VP_DHW_TGT_C, s_bak_dhw_timer[0]);
	VpWrite1(VP_DHW_ON_H, s_bak_dhw_timer[1]);
	VpWrite1(VP_DHW_ON_M, s_bak_dhw_timer[2]);
	VpWrite1(VP_DHW_OFF_H, s_bak_dhw_timer[3]);
	VpWrite1(VP_DHW_OFF_M, s_bak_dhw_timer[4]);
	VpWrite1(VP_DHW_ON_H2, s_bak_dhw_timer[1]);
	VpWrite1(VP_DHW_ON_M2, s_bak_dhw_timer[2]);
	VpWrite1(VP_DHW_OFF_H2, s_bak_dhw_timer[3]);
	VpWrite1(VP_DHW_OFF_M2, s_bak_dhw_timer[4]);
	VpWrite1(VP_DHW_TGT_F, s_bak_dhw_tgt_f);
	for(i = 0; i < 7; i++)
		s_dhw_rep_st[i] = s_bak_dhw_week[i] ? 1 : 0;
	DhwRepCommit();
}

static void BackupSterTimer(void)
{
	u8 i;

	s_bak_ster_en = VpRead1(VP_STER_TIMER_EN) ? 1 : 0;
	s_bak_ster_timer[0] = VpRead1(VP_STER_TGT_C);
	s_bak_ster_timer[1] = VpRead1(VP_STER_ON_H);
	s_bak_ster_timer[2] = VpRead1(VP_STER_ON_M);
	s_bak_ster_tgt_f = VpRead1(VP_STER_TGT_F);
	for(i = 0; i < 7; i++)
		s_bak_ster_week[i] = s_ster_rep_st[i];
}

static void RestoreSterTimer(void)
{
	u8 i;

	VpWrite1(VP_STER_TIMER_EN, s_bak_ster_en);
	VpWrite1(VP_STER_TIMER_EN_F, s_bak_ster_en);
	VpWrite1(VP_STER_TGT_C, s_bak_ster_timer[0]);
	VpWrite1(VP_STER_SET_TEMP, s_bak_ster_timer[0]);
	VpWrite1(VP_STER_ON_H, s_bak_ster_timer[1]);
	VpWrite1(VP_STER_ON_M, s_bak_ster_timer[2]);
	VpWrite1(VP_STER_ON_H2, s_bak_ster_timer[1]);
	VpWrite1(VP_STER_ON_M2, s_bak_ster_timer[2]);
	VpWrite1(VP_STER_TGT_F, s_bak_ster_tgt_f);
	VpWrite1(VP_STER_SET_TEMP_F, s_bak_ster_tgt_f);
	for(i = 0; i < 7; i++)
		s_ster_rep_st[i] = s_bak_ster_week[i] ? 1 : 0;
	SterRepCommit();
}

static void ApplyDhwTimerSave(void)
{
	/* 先收显示区草稿，再刷镜像并落盘 */
	SyncDhwDispToSet();
	if(IsUnitF())
	{
		s16 f = (s16)VpRead1(VP_DHW_TGT_F);
		VpWrite1(VP_DHW_TGT_C, (u16)(((f - 32) * 5) / 9));
	}
	SyncDhwSetToDisp();
	Ready_To_Save();
}

static void ApplySterTimerSave(void)
{
	SyncSterDispToSet();
	/* 仅保存时华氏→摄氏，编辑过程不写℃ */
	if(IsUnitF())
	{
		s16 f = (s16)VpRead1(VP_STER_TGT_F);
		u16 c = (u16)(((f - 32) * 5) / 9);
		VpWrite1(VP_STER_TGT_C, c);
		VpWrite1(VP_STER_SET_TEMP, c);
		VpWrite1(VP_STER_SET_TEMP_F, (u16)f);
	}
	SyncSterSetToDisp();
	Ready_To_Save();
}

static void ChildLockGotoPage(void)
{
	Page_Change_Handler(IsUnitF() ? PAGE_LOCK_F : PAGE_LOCK_C);
}

/*
 * 对齐七寸屏1：
 *   2010状态 / 2030图标+同步目标 / 2031按下 / 2032松开
 * 本工程：
 *   3063状态图标 / 3060同步目标 / 3061按下 / 3062松开
 * 屏 FE08：按下 3061→3060，松开 3062→3060；长按约2s 切换并跳锁页/主页。
 * 勿在主循环刷 3060（未锁刷0会导致再按同值不触发 0F00）。
 */
static void ChildLockApply(u16 on)
{
	u16 was;
	u16 disp;

	was = VpRead1(VP_LOCK_ICON) ? 1 : 0;
	on = on ? 1 : 0;
	disp = on;
	VpWrite1(VP_LOCK_ICON, on);	/* 3063 状态/图标 */
	VpWrite1(VP_LOCK0, disp);		/* 3060 与七寸屏1的2030一样，仅此处写 */
	LockKeyCountEnalbe = 0;
	LockKeyCount = 0;

	if(on)
		ChildLockGotoPage();		/* 锁：℃70 / ℉71 */
	else if(was)
		GotoHomeByUnit();			/* 解：回主页 */

	Ready_To_Save();
}

static void ChildLockCancel(void)
{
	u16 st;

	LockKeyCountEnalbe = 0;
	LockKeyCount = 0;
	s_lock_done = 0;
	st = VpRead1(VP_LOCK_ICON) ? 1 : 0;
	VpWrite1(VP_LOCK0, st);	/* 松手：3060 恢复成当前锁状态 */
}

/* 按下开始计时；已在计时则不清零（持续按压可能反复上报） */
static void ChildLockPressStart(void)
{
	s_lock_touch_age = 0;
	if(s_lock_need_release || s_lock_cooldown)
		return;
	if(!LockKeyCountEnalbe)
	{
		LockKeyCountEnalbe = 1;
		LockKeyCount = 0;
		s_lock_done = 0;
	}
}

#define LOCK_HOLD_MS		2000U	/* 与七寸屏1相同：约2秒 */

void Control_LockKeyService(void)
{
	u16 st;

	if(s_lock_cooldown)
		s_lock_cooldown--;
	if(s_lock_touch_age < 0xFFFF)
		s_lock_touch_age++;

	/* 松手超时：清 need_release，恢复可再锁 */
	if(s_lock_need_release && s_lock_cooldown == 0 && s_lock_touch_age >= 40)
	{
		s_lock_need_release = 0;
		s_lock_done = 0;
		ChildLockCancel();
	}

	if(LockKeyCountEnalbe && !s_lock_done && LockKeyCount >= LOCK_HOLD_MS)
	{
		s_lock_done = 1;
		st = VpRead1(VP_LOCK_ICON) ? 0 : 1;	/* 翻转 */
		ChildLockApply(st);
		LockKeyCountEnalbe = 0;
		LockKeyCount = 0;
		s_lock_need_release = 1;
		s_lock_cooldown = 80;
		s_lock_touch_age = 0;
	}
	else if(!LockKeyCountEnalbe && !s_lock_need_release)
		s_lock_done = 0;
}

static void BackupMuteTimer(void)
{
	s_bak_mute[0] = VpRead1(VP_MUTE_SW);
	s_bak_mute[1] = VpRead1(VP_MUTE_ON_H);
	s_bak_mute[2] = VpRead1(VP_MUTE_ON_M);
	s_bak_mute[3] = VpRead1(VP_MUTE_OFF_H);
	s_bak_mute[4] = VpRead1(VP_MUTE_OFF_M);
}

static void RestoreMuteTimer(void)
{
	VpWrite1(VP_MUTE_SW, s_bak_mute[0]);
	VpWrite1(VP_MUTE_ON_H, s_bak_mute[1]);
	VpWrite1(VP_MUTE_ON_M, s_bak_mute[2]);
	VpWrite1(VP_MUTE_OFF_H, s_bak_mute[3]);
	VpWrite1(VP_MUTE_OFF_M, s_bak_mute[4]);
	/* 同步显示镜像，避免取消后 H2 仍显示草稿 */
	VpWrite1(VP_MUTE_ON_H2, s_bak_mute[1]);
	VpWrite1(VP_MUTE_ON_M2, s_bak_mute[2]);
	VpWrite1(VP_MUTE_OFF_H2, s_bak_mute[3]);
	VpWrite1(VP_MUTE_OFF_M2, s_bak_mute[4]);
	VpWrite1(VP_ICO_MUTE, s_bak_mute[0] ? 1 : 0);
}

/* 取消/返回：还原设置区 + 显示镜像（H2/星期灯） */
static void DiscardDhwTimerEdit(void)
{
	RestoreDhwTimer();
	SyncDhwSetToDisp();
}

static void DiscardSterTimerEdit(void)
{
	RestoreSterTimer();
	SyncSterSetToDisp();
}

static void DiscardMuteTimerEdit(void)
{
	RestoreMuteTimer();
	SyncMuteSetToDisp();
}

/* App 下发定时：设置区已写好，刷显示区/图标/℉目标，并刷新取消备份 */
void Control_RefreshTimerUiFromApp(void)
{
	Control_WeekStateReloadFromVp();
	/* App 目标一律 ℃，℉屏也要立刻换算显示 */
	SyncAbsFromC(VP_DHW_TGT_C, VP_DHW_TGT_F);
	SyncAbsFromC(VP_STER_TGT_C, VP_STER_TGT_F);
	VpWrite1(VP_STER_SET_TEMP, VpRead1(VP_STER_TGT_C));
	VpWrite1(VP_STER_SET_TEMP_F, VpRead1(VP_STER_TGT_F));
	SyncMuteSetToDisp();
	DhwRepCommit();
	VpCopyWord(VP_DHW_ON_H, VP_DHW_ON_H2);
	VpCopyWord(VP_DHW_ON_M, VP_DHW_ON_M2);
	VpCopyWord(VP_DHW_OFF_H, VP_DHW_OFF_H2);
	VpCopyWord(VP_DHW_OFF_M, VP_DHW_OFF_M2);
	VpCopyWord(VP_DHW_TIMER_EN, VP_DHW_TIMER_EN_F);
	VpWrite1(VP_ICO_DHW_TIMER, VpRead1(VP_DHW_TIMER_EN) ? 1 : 0);
	SterRepCommit();
	VpCopyWord(VP_STER_ON_H, VP_STER_ON_H2);
	VpCopyWord(VP_STER_ON_M, VP_STER_ON_M2);
	VpCopyWord(VP_STER_TIMER_EN, VP_STER_TIMER_EN_F);
	BackupDhwTimer();
	BackupMuteTimer();
	BackupSterTimer();
}

/*
 * 指南表7.4：SP+0..12；+7/+8=起止图标。
 * ICON_Start 在 SP+7（奇数）。必须偶基址整块写，再偶对齐补写 +6/+8，
 * 否则读回已是新起帧、画面仍停在 ShowFile 制热9~16。
 */
static u16 xdata s_anim_sp_buf[13];
static u16 xdata s_anim_rd_buf[2];
static u16 xdata s_anim_se_buf[2];

static void HomeAnim_FillSp(u16 sp, u16 vp, u16 x, u16 y, u16 lib, u16 start_id, u16 end_id)
{
	s_anim_sp_buf[0] = vp;
	s_anim_sp_buf[1] = x;
	s_anim_sp_buf[2] = y;
	s_anim_sp_buf[3] = 1;			/* Reset_ICON_En=1：改段时复位引擎 */
	s_anim_sp_buf[4] = ANIM_VP_STOP;	/* 停止值=1 */
	s_anim_sp_buf[5] = ANIM_VP_START;	/* 开始值=0 */
	s_anim_sp_buf[6] = ANIM_Z1_STOP_ICON;
	s_anim_sp_buf[7] = start_id;
	s_anim_sp_buf[8] = end_id;
	s_anim_sp_buf[9] = lib;
	s_anim_sp_buf[10] = 0;
	s_anim_sp_buf[11] = 13;			/* Time */
	s_anim_sp_buf[12] = 0;			/* 循环 */
	write_dgus_vp((u32)sp, (u8 *)s_anim_sp_buf, 13);

	/* 偶地址再写 StopIcon+Start、End+Lib，钉死 SP+7/+8 */
	s_anim_se_buf[0] = ANIM_Z1_STOP_ICON;
	s_anim_se_buf[1] = start_id;
	write_dgus_vp((u32)(sp + 6), (u8 *)s_anim_se_buf, 2);
	s_anim_se_buf[0] = end_id;
	s_anim_se_buf[1] = lib;
	write_dgus_vp((u32)(sp + 8), (u8 *)s_anim_se_buf, 2);
}

/* 从偶地址 SP+6 读两字，取 Start，避免奇数地址读失败误判 */
static u16 HomeAnim_ReadStart(u16 sp)
{
	read_dgus_vp((u32)(sp + 6), (u8 *)s_anim_rd_buf, 2);
	return s_anim_rd_buf[1];
}

/* 关机/停图后必须失效：再启时强制 停→写SP→启，否则 DGUS 仍播旧段(如制热9) */
static u16 s_z1_anim_last_start = 0xFFFF;
static bit s_z1_anim_dirty = 1;
static u8 s_z1_anim_rearm = 0;	/* 切模式后强制再刷几次，防引擎未跟上 */
/* 关机后 3065=0，线控回包也可能改 SetMode；用备份保证再开冷/热正确 */
static u8 s_saved_set_mode = 0x02;

void Control_RememberSetMode(u8 wire_mode)
{
	if(wire_mode == 0x01 || wire_mode == 0x02 || wire_mode == 0x08 ||
		wire_mode == 0x09 || wire_mode == 0x0A)
		s_saved_set_mode = wire_mode;
}

u8 Control_RecallSetMode(void)
{
	return s_saved_set_mode;
}

/* 当前模式：制冷(含冷+热水)→动图17；制热(含热+热水)→9；纯热水跟3052 */
static bit HomeAnim_CoolFromMode(u8 wm)
{
	if(wm == 0)
		wm = Control_RecallSetMode();
	if(wm == 0x01 || wm == 0x09)
		return 1;
	if(wm == 0x02 || wm == 0x0A)
		return 0;
	return IsZone1Cool();
}

static u16 HomeAnim_StartFromMode(u8 wm)
{
	return HomeAnim_CoolFromMode(wm) ? ANIM_Z1_COOL_START : ANIM_Z1_HEAT_START;
}

static u16 HomeAnim_EndFromMode(u8 wm)
{
	return HomeAnim_CoolFromMode(wm) ? ANIM_Z1_COOL_END : ANIM_Z1_HEAT_END;
}

/*
 * 必须：先停播 → 写 SP 起止 → 再启。
 * 切模式后 s_z1_anim_rearm>0 时即使读回已正确也再刷，避免引擎仍播旧段。
 */
static void HomeAnim_RestartZone1(u16 start_id, u16 end_id, u8 z1_play)
{
	/* 先停，给 DGUS 一拍时间吃掉停指令 */
	VpWrite1(VP_ZONE1_ANIM, ANIM_VP_STOP);
	VpWrite1(VP_ZONE1_ANIM_F, ANIM_VP_STOP);

	HomeAnim_FillSp(SP_ZONE1_ANIM_C, VP_ZONE1_ANIM, 0x0164, 0x0060,
		ANIM_Z1_LIB_C, start_id, end_id);
	HomeAnim_FillSp(SP_ZONE1_ANIM_F, VP_ZONE1_ANIM_F, 0x0164, 0x0060,
		ANIM_Z1_LIB_F, start_id, end_id);

	/* 再写一次停，确保按新起止重新开始，而不是接着旧帧播 */
	VpWrite1(VP_ZONE1_ANIM, ANIM_VP_STOP);
	VpWrite1(VP_ZONE1_ANIM_F, ANIM_VP_STOP);

	if(z1_play && VpRead1(VP_POWER_BTN) &&
		(WireSendDATA1.WireSend1.PowerOn & Bit0))
	{
		VpWrite1(VP_ZONE1_ANIM, ANIM_VP_START);
		VpWrite1(VP_ZONE1_ANIM_F, ANIM_VP_START);
	}
	s_z1_anim_last_start = start_id;
	s_z1_anim_dirty = 0;
}

void HomeAnim_UpdateZone1Icons(void)
{
	u16 start_id;
	u16 end_id;
	u16 cur;
	u8 wm;
	u8 z1_play;
	bit need_restart;

	wm = WireSendDATA1.WireSend1.SetMode;
	if(wm == 0)
		wm = Control_RecallSetMode();
	start_id = HomeAnim_StartFromMode(wm);
	end_id = HomeAnim_EndFromMode(wm);

	if(wm == 0x01 || wm == 0x09 || wm == 0x02 || wm == 0x0A)
		VpWrite1(VP_ZONE1_MODE, HomeAnim_CoolFromMode(wm) ? 1 : 0);

	/* 先读当前 SP 起帧（偶对齐），禁止先写再读 */
	cur = HomeAnim_ReadStart(SP_ZONE1_ANIM_C);
	need_restart = (s_z1_anim_dirty || start_id != s_z1_anim_last_start ||
		cur != start_id) ? 1 : 0;
	if(s_z1_anim_rearm)
	{
		s_z1_anim_rearm--;
		need_restart = 1;
	}
	if(!need_restart)
		return;

	z1_play = (wm & 0x03) ? 1 : 0;
	HomeAnim_RestartZone1(start_id, end_id, z1_play);
}

/*
 * 一区动图唯一规则（开电源 / 屏切模式 / App / 回包 都走这里）：
 *   制冷、冷+热水 → Start=17 End=24
 *   制热、热+热水 → Start=9  End=16
 *   纯热水         → 起止跟 3052；一区不播
 */
void HomeAnim_ApplyWireMode(u8 wire_mode)
{
	u16 start_id;
	u16 end_id;
	u8 z1_play;

	if(wire_mode == 0)
		wire_mode = Control_RecallSetMode();
	if(wire_mode == 0)
		wire_mode = 0x02;

	WireSendDATA1.WireSend1.SetMode = wire_mode;
	Control_RememberSetMode(wire_mode);
	VpWrite1(VP_ZONE1_MODE, HomeAnim_CoolFromMode(wire_mode) ? 1 : 0);
	if(VpRead1(VP_POWER_BTN) && (WireSendDATA1.WireSend1.PowerOn & Bit0))
		VpWrite1(VP_SET_MODE, Mode_WireToHome(wire_mode));

	start_id = HomeAnim_StartFromMode(wire_mode);
	end_id = HomeAnim_EndFromMode(wire_mode);
	z1_play = (wire_mode & 0x03) ? 1 : 0;
	/* 强制停→写SP起止→启；并挂 rearm 防引擎未切换 */
	s_z1_anim_dirty = 1;
	s_z1_anim_last_start = 0xFFFF;
	s_z1_anim_rearm = 4;	/* SP 已开 8200，少刷几次即可，减轻 App 快按卡顿 */
	HomeAnim_RestartZone1(start_id, end_id, z1_play);
}

void HomeAnim_SetTriplet(u8 dhw_on, u8 z1_on, u8 z2_on)
{
	VpWrite1(VP_DHW_ANIM, dhw_on ? ANIM_VP_START : ANIM_VP_STOP);
	VpWrite1(VP_ZONE1_ANIM, z1_on ? ANIM_VP_START : ANIM_VP_STOP);
	VpWrite1(VP_ZONE2_ANIM, z2_on ? ANIM_VP_START : ANIM_VP_STOP);
	VpWrite1(VP_DHW_ANIM_F, dhw_on ? ANIM_VP_START : ANIM_VP_STOP);
	VpWrite1(VP_ZONE1_ANIM_F, z1_on ? ANIM_VP_START : ANIM_VP_STOP);
	VpWrite1(VP_ZONE2_ANIM_F, z2_on ? ANIM_VP_START : ANIM_VP_STOP);
}

/* 开机态统一入口：先按模式写一区起止，再按模式启停三路动图 */
void HomeAnim_SyncPowered(u8 wire_mode)
{
	if(wire_mode == 0)
		wire_mode = Control_RecallSetMode();
	if(wire_mode == 0)
		wire_mode = 0x02;

	HomeAnim_ApplyWireMode(wire_mode);
	HomeAnim_SetTriplet(
		(u8)((wire_mode & 0x08) ? 1 : 0),
		(u8)((wire_mode & 0x03) ? 1 : 0),
		(u8)((wire_mode & 0x03) ? 1 : 0));
	Wire_NoteAnimMode(wire_mode);	/* 与回包路径对齐，避免重复/漏刷 */
}

void HomeAnim_StopAll(void)
{
	VpWrite1(VP_DHW_ANIM, ANIM_VP_STOP);
	VpWrite1(VP_ZONE1_ANIM, ANIM_VP_STOP);
	VpWrite1(VP_ZONE2_ANIM, ANIM_VP_STOP);
	VpWrite1(VP_DHW_ANIM_F, ANIM_VP_STOP);
	VpWrite1(VP_ZONE1_ANIM_F, ANIM_VP_STOP);
	VpWrite1(VP_ZONE2_ANIM_F, ANIM_VP_STOP);
	s_z1_anim_last_start = 0xFFFF;
	s_z1_anim_dirty = 1;
	Wire_NoteAnimMode(0xFF);	/* 强制下次开机/切模式重装 */
}

void HomeAnim_Init(void)
{
	/* X/Y 同当前工程 ShowFile：一区 (0x164,0x60) */
	HomeAnim_FillSp(SP_ZONE1_ANIM_C, VP_ZONE1_ANIM, 0x0164, 0x0060,
		ANIM_Z1_LIB_C, ANIM_Z1_COOL_START, ANIM_Z1_COOL_END);
	HomeAnim_FillSp(SP_ZONE1_ANIM_F, VP_ZONE1_ANIM_F, 0x0164, 0x0060,
		ANIM_Z1_LIB_F, ANIM_Z1_COOL_START, ANIM_Z1_COOL_END);
	HomeAnim_UpdateZone1Icons();
	HomeAnim_StopAll();
}

/* 3052：0制热 1制冷；保留热水组合位 */
static void ApplyZone1Mode(void)
{
	u8 cool;
	u8 cur;
	u8 next;

	cool = IsZone1Cool() ? 1 : 0;
	cur = WireSendDATA1.WireSend1.SetMode;
	if(cur == 0)
		cur = Control_RecallSetMode();
	if(cur == 0)
		cur = WireReceivedData1.WireReceive1.ModeSet;

	if(cur == 0x08 || cur == 0x09 || cur == 0x0A)
		next = cool ? 0x09 : 0x0A;
	else
		next = cool ? 0x01 : 0x02;

	Wire_ModeHold();
	WireSendDATA1.WireSend1.SetMode = next;
	Control_RememberSetMode(next);
	VpWrite1(VP_SET_MODE, Mode_WireToHome(next));
	VpWrite1(VP_RUN_MODE, Mode_WireToHome(next));
	VpWrite1(VP_MODE_SEL, Mode_WireToSel(next));
	VpWrite1(VP_ZONE1_MODE, cool ? 1 : 0);
	Zone1_SyncHomeSet();
	/* 第一温区切冷/热：立刻按模式换起止 */
	if(VpRead1(VP_POWER_BTN) && (WireSendDATA1.WireSend1.PowerOn & Bit0))
		HomeAnim_SyncPowered(next);
	Wire_MarkPageChanged(1);
	WifiDpFlag.mode = 1;
	WifiDpFlag.first_mode = 1;
	WifiDpFlag.first_set = 1;
}

static void ApplyBrightness(void)
{
	u16 bri = VpRead1(VP_BRIGHTNESS);

	if(bri < 1)
		bri = 1;
	else if(bri > 100)
		bri = 100;
	VpWrite1(VP_BRIGHTNESS, bri);
	Brightness_Handler((u8)bri);
	Ready_To_Save();
}

static void WifiResetHandler(void)
{
	/* 对齐七寸屏1：进等待页，保持 Reseting，由 Wifi_Resting_Pro 判成功/超时 */
	mcu_reset_wifi();
	Page_Change_Handler(PAGE_WIFI_WAIT);
	WiFi_Tuya_Reseting = TRUE;
}

void Wifi_Resting_Pro(void)
{
	static u8 s_wifi_wait = 0;

	if(!WiFi_Tuya_Reseting)
	{
		s_wifi_wait = 0;
		return;
	}

	if(mcu_get_reset_wifi_flag())
	{
		Page_Change_Handler(PAGE_WIFI_OK);
		WiFi_Tuya_Reseting = FALSE;
		s_wifi_wait = 0;
		return;
	}

	/* 10ms 节拍，约 5s 超时 → 失败页 */
	if(++s_wifi_wait >= 500)
	{
		Page_Change_Handler(PAGE_WIFI_FAIL);
		WiFi_Tuya_Reseting = FALSE;
		s_wifi_wait = 0;
	}
}

/* 掉电记忆的参数 VP 列表（共 PARA_FLASH_WORDS=48） */
static code u16 s_para_vps[PARA_FLASH_WORDS] = {
	VP_DHW_START_DT, VP_HEAT_START_DT, VP_COOL_START_DT, VP_DHW_PRIORITY,
	VP_AUX_HEAT, VP_ZONE2_SEL, VP_ECO_COOL_ADJ, VP_AWAY_COOL_ADJ,
	VP_ECO_HEAT_ADJ, VP_AWAY_HEAT_ADJ, VP_ECO_DHW_ADJ, VP_HEAT_MIN_T4,
	VP_EXHEAT_T4, VP_EXHEAT_TIME, VP_EXHEAT_DT, VP_PUMP_DT,
	VP_FORCE_PUMP, VP_CLIMATE_CURVE, VP_PUMP_CTRL, VP_DI1,
	VP_DI2, VP_DI3, VP_DI4, VP_DO1,
	VP_DO2, VP_DO3, VP_TEST_MODE,
	VP_SET_ZONE1_HEAT, VP_ZONE1_MODE, VP_MODE_SEL,
	VP_DHW_TGT_C, VP_STER_TGT_C,
	VP_DHW_ON_H, VP_DHW_ON_M, VP_DHW_OFF_H, VP_DHW_OFF_M,
	VP_STER_ON_H, VP_STER_ON_M, 0, 0,	/* 原 3044/3045 结束时分已删，占位保 Flash 布局 */
	VP_MUTE_ON_H, VP_MUTE_ON_M, VP_MUTE_OFF_H, VP_MUTE_OFF_M,
	/* [44]=热水星期位包 [45]=杀菌星期位包 [46..47]预留 */
	0, 0, 0, 0
};

void Para_ApplyDefaults(void)
{
	/* 仅写「恢复出厂设置」表内参数页项；表外数据不动 */
	VpWrite1(VP_DHW_START_DT, 2);
	VpWrite1(VP_HEAT_START_DT, 2);
	VpWrite1(VP_COOL_START_DT, 4);
	VpWrite1(VP_HEAT_DHW_SW_DT, 8);
	VpWrite1(VP_COOL_DHW_SW_DT, 10);
	VpWrite1(VP_AUX_HEAT, 7);
	VpWrite1(VP_AUX_HEAT_EDIT, 7);
	VpWrite1(VP_DHW_PRIORITY, 0);
	VpWrite1(VP_ZONE2_SEL, 0);
	VpWrite1(VP_CLIMATE_CURVE, 0);
	VpWrite1(VP_CLIMATE_EDIT, 0);
	VpWrite1(VP_ECO_COOL_ADJ, 2);
	VpWrite1(VP_AWAY_COOL_ADJ, 4);
	VpWrite1(VP_ECO_HEAT_ADJ, (u16)((s16)-2));
	VpWrite1(VP_AWAY_HEAT_ADJ, (u16)((s16)-4));
	VpWrite1(VP_ECO_DHW_ADJ, (u16)((s16)-5));
	VpWrite1(VP_HEAT_MIN_T4, (u16)((s16)-26));
	VpWrite1(VP_EXHEAT_T4, (u16)((s16)-14));
	VpWrite1(VP_EXHEAT_TIME, 60);
	VpWrite1(VP_EXHEAT_DT, 10);
	VpWrite1(VP_PUMP_DT, 35);	/* 3.5℃，VP 存 0.1℃ */
	VpWrite1(VP_PUMP_DT_DISP, 3);
	VpWrite1(VP_PUMP_CTRL, 0);	/* 0无强制 1强制开 2强制关 */
	VpWrite1(VP_PUMP_CTRL_EDIT, 0);
	VpWrite1(VP_FORCE_PUMP, 0);
	VpWrite1(VP_DI1, 0);
	VpWrite1(VP_DI2, 0);
	VpWrite1(VP_DI3, 0);
	VpWrite1(VP_DI4, 0);
	VpWrite1(VP_DO1, 0);
	VpWrite1(VP_DO2, 0);
	VpWrite1(VP_DO3, 0);
	VpWrite1(VP_TEST_MODE, 0);
	VpWrite1(VP_SET_ZONE1, 18);		/* 制冷默认 */
	VpWrite1(VP_SET_ZONE1_HEAT, 35);	/* 制热默认，与制冷分开 */
	InitParamFFromC();
}

static u16 PackWeekBits(u16 base)
{
	u8 i;
	u16 bits = 0;

	for(i = 0; i < 7; i++)
	{
		if(VpRead1((u16)(base + i)))
			bits |= (u16)(1U << i);
	}
	return bits;
}

static void UnpackWeekBits(u16 bits, u16 base)
{
	u8 i;

	for(i = 0; i < 7; i++)
		VpWrite1((u16)(base + i), (bits & (u16)(1U << i)) ? 1 : 0);
}

void Para_SaveToFlashBuf(u16 *addr)
{
	u8 i;
	u16 v;

	for(i = 0; i < PARA_FLASH_WORDS; i++)
	{
		if(i == 44)
			v = PackWeekBits(VP_DHW_REP0);
		else if(i == 45)
			v = PackWeekBits(VP_STER_REP0);
		else if(s_para_vps[i])
			read_dgus_vp((u32)s_para_vps[i], (u8 *)&v, 1);
		else
			v = 0;
		write_dgus_vp((u32)(++(*addr)), (u8 *)&v, 1);
	}
}

void Para_LoadFromFlashBuf(u16 *addr)
{
	u8 i;
	u16 v;
	u16 dhw_week = 0, ster_week = 0;

	for(i = 0; i < PARA_FLASH_WORDS; i++)
	{
		read_dgus_vp((u32)(++(*addr)), (u8 *)&v, 1);
		if(i == 44)
			dhw_week = v;
		else if(i == 45)
			ster_week = v;
		else if(s_para_vps[i])
			write_dgus_vp((u32)s_para_vps[i], (u8 *)&v, 1);
	}
	UnpackWeekBits(dhw_week, VP_DHW_REP0);
	UnpackWeekBits(ster_week, VP_STER_REP0);
	Control_WeekStateReloadFromVp();
	DhwRepCommit();
	SterRepCommit();
	SyncTimerDispMirrors();

	/* 恢复模式到线控发送 */
	v = VpRead1(VP_MODE_SEL);
	if(v >= 1 && v <= 5)
		WireSendDATA1.WireSend1.SetMode = Mode_SelToWire((u8)v);

	/* 镜像编辑区 / 显示 */
	VpCopyWord(VP_AUX_HEAT, VP_AUX_HEAT_EDIT);
	VpCopyWord(VP_CLIMATE_CURVE, VP_CLIMATE_EDIT);
	VpCopyWord(VP_PUMP_CTRL, VP_PUMP_CTRL_EDIT);
	v = VpRead1(VP_PUMP_DT);
	if(v < 35)
		v = 35;
	else if(v > 80)
		v = 80;
	VpWrite1(VP_PUMP_DT, v);
	VpWrite1(VP_PUMP_DT_DISP, (u16)(v / 10));
	/* 上电从℃灌一次℉初值；之后运行中不再 C→F */
	InitParamFFromC();
}

static void SyncPumpDtDisp(void)
{
	u16 v = VpRead1(VP_PUMP_DT);

	if(v < 35)
		v = 35;
	else if(v > 80)
		v = 80;
	VpWrite1(VP_PUMP_DT, v);
	VpWrite1(VP_PUMP_DT_DISP, (u16)(v / 10));
	Ready_To_Save();
	Wire_MarkPageChanged(1);
}

/* 触控 0F00 键值；若为 0 且 VP 有值则回退读 VP（保存键值 0 请直接用 s_key_val） */
static u16 KeyOrVp(u16 vp)
{
	if(s_key_val)
		return (u16)s_key_val;
	return VpRead1(vp);
}

static void HandleAuxHeatKey(void)
{
	u16 k = KeyOrVp(VP_AUX_HEAT_KEY);

	if(k == 1)
		VpCopyWord(VP_AUX_HEAT, VP_AUX_HEAT_EDIT);
	else if(k == 2)
	{
		VpCopyWord(VP_AUX_HEAT_EDIT, VP_AUX_HEAT);
		Ready_To_Save();
		Wire_MarkPageChanged(3);
	}
	VpWrite1(VP_AUX_HEAT_KEY, 0);
}

static void HandleClimateKey(void)
{
	/* 与水泵键相同：必须用本次 0F00 键值。1:2504→2204  2:2204→2504 */
	u16 k = (u16)s_key_val;
	u16 v;

	if(k == 0)
		k = VpRead1(VP_CLIMATE_KEY);

	if(k == 1)
		VpCopyWord(VP_CLIMATE_CURVE, VP_CLIMATE_EDIT);
	else if(k == 2)
	{
		v = VpRead1(VP_CLIMATE_EDIT);
		if(v > 11)
			v = 0;
		VpWrite1(VP_CLIMATE_CURVE, v);	/* 2204 → 2504 */
		VpWrite1(VP_CLIMATE_EDIT, v);
		WireSendDATA4.WireSend4.HeatCurves = (u8)v;
		Ready_To_Save();
		Wire_MarkPageChanged(4);
	}
	VpWrite1(VP_CLIMATE_KEY, 0);
}

static void HandlePumpCtrlKey(void)
{
	/* 必须用本次 0F00 键值：1=2205→2207  2=2207→2205 */
	u16 k = (u16)s_key_val;
	u16 v;

	if(k == 0)
		k = VpRead1(VP_PUMP_CTRL_KEY);

	if(k == 1)
	{
		VpCopyWord(VP_PUMP_CTRL, VP_PUMP_CTRL_EDIT);
	}
	else if(k == 2)
	{
		v = VpRead1(VP_PUMP_CTRL_EDIT);
		if(v == 3)
			v = 2;
		VpWrite1(VP_PUMP_CTRL, v);		/* 2205 */
		VpWrite1(VP_PUMP_CTRL_EDIT, v);	/* 2207 保持一致 */
		Ready_To_Save();
		Wire_MarkPageChanged(1);
		Wire_PumpCtrlHold();
	}
	VpWrite1(VP_PUMP_CTRL_KEY, 0);
}

/* DI1(2508)/DI2~4(220A/B/C) → 2300，并记下是哪一路 */
static void DiOpenEdit(u16 which)
{
	u16 src;

	if(which < 1 || which > 4)
		return;
	VpWrite1(VP_DI_KEY, which);
	if(which == 1)
		src = VP_DI1;
	else if(which == 2)
		src = VP_DI2;
	else if(which == 3)
		src = VP_DI3;
	else
		src = VP_DI4;
	VpCopyWord(src, VP_DI_EDIT);	/* →2300 */
}

static void HandleDiKey(void)
{
	u16 k = (u16)s_key_val;

	if(k < 1 || k > 4)
		k = VpRead1(VP_DI_KEY);
	DiOpenEdit(k);
}

static void HandleDiSave(void)
{
	u16 act = (u16)s_key_val;	/* 0保存(2300→DIx) 1取消 */
	u16 k = VpRead1(VP_DI_KEY);
	u16 dst;
	u16 ev;

	VpWrite1(VP_DI_SAVE, 0);
	if(act > 1)
		act = 0;
	if(k < 1 || k > 4)
		k = 1;
	if(act == 0)
	{
		if(k == 1)
			dst = VP_DI1;
		else if(k == 2)
			dst = VP_DI2;
		else if(k == 3)
			dst = VP_DI3;
		else
			dst = VP_DI4;
		ev = VpRead1(VP_DI_EDIT);
		if(ev > 5)
			ev = 0;
		VpWrite1(dst, ev);			/* 2300 → 2508/220A/B/C */
		VpWrite1(VP_DI_EDIT, ev);
		Ready_To_Save();
		Wire_MarkPageChanged(3);
	}
	Page_Change_Handler((k == 1) ? PAGE_DI1_CFG : PAGE_DI_CFG);
}

static void DoOpenEdit(u16 which)
{
	u16 src;

	if(which < 1 || which > 3)
		return;
	VpWrite1(VP_DO_KEY, which);
	if(which == 1)
		src = VP_DO1;
	else if(which == 2)
		src = VP_DO2;
	else
		src = VP_DO3;
	VpCopyWord(src, VP_DO_EDIT);
}

static void HandleDoKey(void)
{
	u16 k = (u16)s_key_val;

	if(k < 1 || k > 3)
		k = VpRead1(VP_DO_KEY);
	DoOpenEdit(k);
}

static void HandleDoSave(void)
{
	u16 act = (u16)s_key_val;	/* 0保存 1取消 */
	u16 k = VpRead1(VP_DO_KEY);
	u16 dst;

	VpWrite1(VP_DO_SAVE, 0);
	if(act > 1)
		act = 0;
	if(k < 1 || k > 3)
		k = 1;
	if(act == 0)
	{
		if(k == 1)
			dst = VP_DO1;
		else if(k == 2)
			dst = VP_DO2;
		else
			dst = VP_DO3;
		VpCopyWord(VP_DO_EDIT, dst);	/* 2306 → 2302/3/4 */
		Ready_To_Save();
		Wire_MarkPageChanged(3);
	}
	Page_Change_Handler((k == 3) ? PAGE_DO3_CFG : PAGE_DI_CFG);
}

static void HandleFactoryReset(void)
{
	if(!VpRead1(VP_FACTORY_RESET))
		return;
	Para_ApplyDefaults();
	ClearErrorHistory();
	VpWrite1(VP_FACTORY_RESET, 0);
	Ready_To_Save();
	Wire_MarkPageChanged(1);
	Wire_MarkPageChanged(3);
	Wire_MarkPageChanged(4);
}

/* 进模式页：记下当前已生效选择，取消时还原 230A */
static void BackupModeSel(void)
{
	u8 wm = WireSendDATA1.WireSend1.SetMode;
	u16 sel;

	if(wm == 0)
		wm = Control_RecallSetMode();
	if(wm == 0)
		wm = 0x02;
	sel = Mode_WireToSel(wm);
	if(sel < 1 || sel > 5)
		sel = 1;
	s_bak_mode_sel = sel;
	VpWrite1(VP_MODE_SEL, sel);
}

static void RestoreModeSel(void)
{
	u16 sel = s_bak_mode_sel;

	if(sel < 1 || sel > 5)
		sel = 1;
	VpWrite1(VP_MODE_SEL, sel);
}

/* 仅保存时调用：把 230A 写到线控/主页/动图 */
static void HandleModeSelSave(void)
{
	u16 m = VpRead1(VP_MODE_SEL);
	u8 wire;
	u8 home;
	u8 now_cool;

	/* 230A：1热 2冷 3热水 4热+ 5冷+ → 线控 → 首页 1冷2热… */
	if(m < 1 || m > 5)
		m = 1;
	wire = Mode_SelToWire((u8)m);
	home = Mode_WireToHome(wire);
	now_cool = ((wire == 0x01) || (wire == 0x09)) ? 1 : 0;

	Wire_ModeHold();
	WireSendDATA1.WireSend1.SetMode = wire;
	Control_RememberSetMode(wire);
	VpWrite1(VP_MODE_SEL, m);
	s_bak_mode_sel = m;	/* 已生效，取消备份跟上 */
	VpWrite1(VP_SET_MODE, home);
	VpWrite1(VP_RUN_MODE, home);
	VpWrite1(VP_ZONE1_MODE, now_cool ? 1 : 0);
	Zone1_SyncHomeSet();
	if(VpRead1(VP_POWER_BTN) && (WireSendDATA1.WireSend1.PowerOn & Bit0))
	{
		VpWrite1(VP_SET_MODE_ICON, 1);
		VpWrite1(VP_RUN_MODE_ICON, 1);
		HomeAnim_SyncPowered(wire);
	}
	Ready_To_Save();
	Wire_MarkPageChanged(1);
	WifiDpFlag.mode = 1;
	WifiDpFlag.first_mode = 1;
	WifiDpFlag.first_set = 1;
}

/* 230B=0：保存并回主页 */
static void HandleModeSelSaveAndHome(void)
{
	u8 wire;

	HandleModeSelSave();
	GotoHomeByUnit();
	/* 回主页后 ShowFile 已重载 SP，必须再按当前模式装起止 */
	wire = WireSendDATA1.WireSend1.SetMode;
	if(wire == 0)
		wire = Control_RecallSetMode();
	if(VpRead1(VP_POWER_BTN) && (WireSendDATA1.WireSend1.PowerOn & Bit0) && wire)
		HomeAnim_SyncPowered(wire);
}

/* 取消：不改线控/动图，只还原 230A 并回主页 */
static void HandleModeSelCancel(void)
{
	RestoreModeSel();
	GotoHomeByUnit();
}

static void SyncAllTempFFromC(void)
{
	/* 2018/201A/201C 与 2406/2408/240A：0.1 单位 */
	SyncAbsFromC10(VP_HOME_DHW_TEMP, VP_HOME_DHW_TEMP_F);
	SyncAbsFromC10(VP_HOME_Z1_TEMP, VP_HOME_Z1_TEMP_F);
	SyncAbsFromC10(VP_HOME_Z2_TEMP, VP_HOME_Z2_TEMP_F);
	SyncAbsFromC(VP_HOME_AMB_TEMP, VP_HOME_AMB_TEMP_F);
	SyncAbsFromC(VP_SET_DHW, VP_SET_DHW_F);
	SyncAbsFromC(VP_SET_ZONE1, VP_SET_ZONE1_F);
	SyncAbsFromC(VP_SET_ZONE1_HEAT, VP_SET_ZONE1_HEAT_F);
	SyncAbsFromC(VP_HOME_SET_Z1, VP_HOME_SET_Z1_F);
	SyncAbsFromC(VP_SET_ZONE2, VP_SET_ZONE2_F);
	SyncParamFMirrors();
	SyncTimerDispMirrors();
}

static void HandleEhExclusive(u16 addr)
{
	if(addr == VP_TANK_EH_SW && VpRead1(VP_TANK_EH_SW))
		VpWrite1(VP_MAIN_EH_SW, 0);
	else if(addr == VP_MAIN_EH_SW && VpRead1(VP_MAIN_EH_SW))
		VpWrite1(VP_TANK_EH_SW, 0);
	Ready_To_Save();
	Wire_MarkPageChanged(1);
}

void Basefunction_Init(void)
{
	u16 v;

	/* 开机默认摄氏度（上电强制℃；运行中再切℉可 Flash 记忆） */
	v = 1;
	VpWrite1(VP_UNIT, v);
	s_unit_last = 1;
	if(VpRead1(VP_LANG) != 1 && VpRead1(VP_LANG) != 2)
		VpWrite1(VP_LANG, 1);

	v = VpRead1(VP_BRIGHTNESS);
	if(v < 1 || v > 100)
	{
		v = 100;
		VpWrite1(VP_BRIGHTNESS, v);
	}
	Brightness_Handler((u8)v);

	Control_SyncTimeSetFromDisplay();
	Control_WeekStateReloadFromVp();
	BackupDhwTimer();
	BackupSterTimer();
	s_bak_z1 = VpRead1(VP_SET_ZONE1);
	s_bak_z2 = VpRead1(VP_SET_ZONE2);
	Zone1_LoadBanksFromVp();	/* 冷/热两路分开载入 */
	Zone1_SyncHomeSet();

	LockKeyCountEnalbe = 0;
	ChildLockApply(VpRead1(VP_LOCK_ICON) ? 1 : 0);
	HomeAnim_Init();
}

void Ready4WriteRTC(void)
{
	u8 rtc_parm[2];
	u8 rtc_bytes[6];
	u16 year_full, month, day, hour, minute, year;

	RTC_ClampTimeSetVp();
	read_dgus_vp((u32)VP_TIMESET_YEAR, (u8 *)&year_full, 1);
	read_dgus_vp((u32)VP_TIMESET_MONTH, (u8 *)&month, 1);
	read_dgus_vp((u32)VP_TIMESET_DAY, (u8 *)&day, 1);
	read_dgus_vp((u32)VP_TIMESET_HOUR, (u8 *)&hour, 1);
	read_dgus_vp((u32)VP_TIMESET_MIN, (u8 *)&minute, 1);
	if(year_full < 100)
		year_full = (u16)(year_full + 2000);
	if(year_full >= 2000)
		year = (u16)(year_full - 2000);
	else
		year = year_full;
	/* 按字节顺序写 009D：年 月 日 时 分 秒，避免字打包在 LE 下日/时对调 */
	rtc_bytes[0] = (u8)year;
	rtc_bytes[1] = (u8)month;
	rtc_bytes[2] = (u8)day;
	rtc_bytes[3] = (u8)hour;
	rtc_bytes[4] = (u8)minute;
	rtc_bytes[5] = 0;
	write_dgus_vp((u32)0x009d, rtc_bytes, 3);
	rtc_parm[0] = 0x5A;
	rtc_parm[1] = 0xA5;
	write_dgus_vp((u32)0x009c, rtc_parm, 1);
	if(year_full < 100)
		year_full += 2000;
	RTC_WriteDisplayTime(year_full, month, day, hour, minute);
	s_rtc_home_guard = 50;	/* ~0.5s 内强制回主页 */
}

static void OnPageChanged(u16 page, u16 prev)
{
	bit was_param, now_param;

	/*
	 * 勿在每次换页都 DISP→TIMESET：否则保存后屏误跳页4时会用旧时钟盖掉刚设的值。
	 * 仅回主页/菜单/设定返回时，把当前显示时钟灌回编辑区。
	 */
	if(!s_rtc_home_guard &&
		(page == PAGE_HOME_C || page == PAGE_HOME_F || page == PAGE_MENU ||
		 page == PAGE_SETTING_C || page == PAGE_SETTING_F))
		Control_SyncTimeSetFromDisplay();

	/*
	 * 进入/离开参数：只同步一次。
	 * 进页：℃→℉ 灌显示（华氏参数页直接显示换算后的℉）。
	 * 离页：按温标提交（℉以 F 为准写 C；℃以 C 为准写 F）。
	 */
	was_param = (prev != 0xFFFF) ? IsParamPage(prev) : 0;
	now_param = IsParamPage(page);
	if(now_param && !was_param)
	{
		InitParamFFromC();
		Ready_To_Save();
		Wire_MarkPageChanged(4);
		Wire_MarkPageChanged(5);
	}
	else if(was_param && !now_param)
	{
		SyncParamCFByUnit();
		Ready_To_Save();
		Wire_MarkPageChanged(4);
		Wire_MarkPageChanged(5);
	}

	/* 屏端若写死回页0，华氏时纠正到页1（纠正后再由下次 OnPageChanged 装动图） */
	if(page == PAGE_HOME_C && IsUnitF())
	{
		Page_Change_Handler(PAGE_HOME_F);
		return;
	}
	if(page == PAGE_HOME_F && !IsUnitF())
	{
		Page_Change_Handler(PAGE_HOME_C);
		return;
	}

	/* 进模式选择页：备份当前已生效模式到 230A，点选只改显示 */
	if(page == PAGE_MODE_SEL_UI)
		BackupModeSel();

	/*
	 * 进主页：ShowFile 会把一区动图 SP 盖回初值(9~16)。
	 * 必须按当前 SetMode 立刻重装：制冷17~24 / 制热9~16。
	 */
	if(page == PAGE_HOME_C || page == PAGE_HOME_F)
	{
		u8 wm = WireSendDATA1.WireSend1.SetMode;

		if(wm == 0)
			wm = Control_RecallSetMode();
		if(wm == 0)
			wm = 0x02;
		if(VpRead1(VP_POWER_BTN) && (WireSendDATA1.WireSend1.PowerOn & Bit0))
			HomeAnim_SyncPowered(wm);
		else
			HomeAnim_StopAll();
	}

	if(page == PAGE_SET_DHW || page == PAGE_SET_DHW_F)
	{
		s_bak_dhw = VpRead1(VP_SET_DHW);
		BackupDhwTimer();
		if(page == PAGE_SET_DHW_F)
			SyncAbsFromC(VP_SET_DHW, VP_SET_DHW_F);
	}
	else if(page == PAGE_SET_ZONE1 || page == PAGE_SET_ZONE1_F)
	{
		/* 制冷设定 2022/2412 */
		s_bak_z1 = VpRead1(VP_SET_ZONE1);
		if(page == PAGE_SET_ZONE1_F)
			SyncAbsFromC(VP_SET_ZONE1, VP_SET_ZONE1_F);
	}
	else if(page == PAGE_SET_ZONE1_HEAT_C || page == PAGE_SET_ZONE1_HEAT_F)
	{
		/* 制热设定 30A2/30A4 */
		s_bak_z1 = VpRead1(VP_SET_ZONE1_HEAT);
		if(page == PAGE_SET_ZONE1_HEAT_F)
			SyncAbsFromC(VP_SET_ZONE1_HEAT, VP_SET_ZONE1_HEAT_F);
	}
	else if(page == PAGE_SET_ZONE2 || page == PAGE_SET_ZONE2_F)
	{
		s_bak_z2 = VpRead1(VP_SET_ZONE2);
		if(page == PAGE_SET_ZONE2_F)
			SyncAbsFromC(VP_SET_ZONE2, VP_SET_ZONE2_F);
	}
	else if(page == PAGE_HIST_FAULT)
		ErrorHistory_ResetPage();	/* 进页强制刷 00 占位，清屏上残留 12-31 */
	else if(page == PAGE_LOCK_C || page == PAGE_LOCK_F)
	{
		/* 屏 BasicTouch 进 70/71：视为要童锁 */
		if(!VpRead1(VP_LOCK_ICON))
			ChildLockApply(1);
	}
	/*
	 * 回到设定/主页/菜单且未保存 → 丢弃草稿。
	 * 跳键盘等中间页不还原，也不重新 Backup（否则取消等于保存）。
	 */
	if(prev != 0xFFFF && IsTimerEditPage(prev) && !IsTimerEditPage(page) &&
		!s_timer_skip_restore && IsTimerHubPage(page))
	{
		if(prev == PAGE_DHW_TIMER_C || prev == PAGE_DHW_TIMER_F)
			DiscardDhwTimerEdit();
		else if(prev == PAGE_STER_TIMER_C || prev == PAGE_STER_TIMER_F)
			DiscardSterTimerEdit();
		else if(prev == PAGE_MUTE_TIMER_C)
			DiscardMuteTimerEdit();
	}
	s_timer_skip_restore = 0;

	/*
	 * 仅从 hub 进入定时页时 Backup。
	 * 从键盘页回到编辑页：prev 不是 hub，禁止 Backup/Sync，保留进页备份与草稿。
	 */
	if(IsTimerEditPage(page) && !IsTimerEditPage(prev) && IsTimerHubPage(prev))
	{
		Control_WeekStateReloadFromVp();
		if(page == PAGE_DHW_TIMER_C || page == PAGE_DHW_TIMER_F)
			BackupDhwTimer();
		else if(page == PAGE_STER_TIMER_C || page == PAGE_STER_TIMER_F)
			BackupSterTimer();
		else if(page == PAGE_MUTE_TIMER_C)
			BackupMuteTimer();
		SyncTimerDispMirrors();
	}
	else if((page == PAGE_SETTING_C || page == PAGE_SETTING_F) &&
		!IsTimerEditPage(prev))
	{
		Control_WeekStateReloadFromVp();
		BackupDhwTimer();
		BackupSterTimer();
		BackupMuteTimer();
		SyncTimerDispMirrors();
	}
	else if(page == PAGE_HOME_F)
		SyncAllTempFFromC();
}

/* 屏端数据变量加减往往不走 0F00：编辑页轮询 ℉→℃ / 定时改参 */
static void PollEditPageVp(void)
{
	u16 page = GetPageID();
	u16 f, c, cold;

	if(page == PAGE_SET_DHW_F)
	{
		f = VpRead1(VP_SET_DHW_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		cold = VpRead1(VP_SET_DHW);
		if(c != cold)
		{
			VpWrite1(VP_SET_DHW, c);
			Ready_To_Save();
			Wire_MarkPageChanged(1);
		}
	}
	else if(page == PAGE_SET_ZONE1_F)
	{
		f = VpRead1(VP_SET_ZONE1_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		cold = VpRead1(VP_SET_ZONE1);
		if(c != cold)
		{
			VpWrite1(VP_SET_ZONE1, c);
			Zone1_SyncHomeSet();
			Ready_To_Save();
			Wire_MarkPageChanged(1);
		}
	}
	else if(page == PAGE_SET_ZONE1_HEAT_F)
	{
		f = VpRead1(VP_SET_ZONE1_HEAT_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		cold = VpRead1(VP_SET_ZONE1_HEAT);
		if(c != cold)
		{
			VpWrite1(VP_SET_ZONE1_HEAT, c);
			Zone1_SyncHomeSet();
			Ready_To_Save();
			Wire_MarkPageChanged(1);
		}
	}
	else if(page == PAGE_SET_ZONE2_F)
	{
		f = VpRead1(VP_SET_ZONE2_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		cold = VpRead1(VP_SET_ZONE2);
		if(c != cold)
		{
			VpWrite1(VP_SET_ZONE2, c);
			Ready_To_Save();
			Wire_MarkPageChanged(5);
		}
	}
	else if(page == PAGE_PARAM_F || (page >= 59 && page <= 64))
	{
		/* 华氏参数 58~64：只 F→℃，绝不 SyncAbs 回写 F */
		f = VpRead1(VP_HEAT_MIN_T4_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		if(c != VpRead1(VP_HEAT_MIN_T4))
		{
			VpWrite1(VP_HEAT_MIN_T4, c);
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		}
		f = VpRead1(VP_EXHEAT_T4_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		if(c != VpRead1(VP_EXHEAT_T4))
		{
			VpWrite1(VP_EXHEAT_T4, c);
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		}
		f = VpRead1(VP_ECO_COOL_ADJ_F);
		c = (u16)(((s16)f * 5) / 9);
		if((s16)c != (s16)VpRead1(VP_ECO_COOL_ADJ))
		{
			VpWrite1(VP_ECO_COOL_ADJ, c);
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		}
		f = VpRead1(VP_AWAY_COOL_ADJ_F);
		c = (u16)(((s16)f * 5) / 9);
		if((s16)c != (s16)VpRead1(VP_AWAY_COOL_ADJ))
		{
			VpWrite1(VP_AWAY_COOL_ADJ, c);
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		}
		f = VpRead1(VP_ECO_HEAT_ADJ_F);
		c = (u16)(((s16)f * 5) / 9);
		if((s16)c != (s16)VpRead1(VP_ECO_HEAT_ADJ))
		{
			VpWrite1(VP_ECO_HEAT_ADJ, c);
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		}
		f = VpRead1(VP_AWAY_HEAT_ADJ_F);
		c = (u16)(((s16)f * 5) / 9);
		if((s16)c != (s16)VpRead1(VP_AWAY_HEAT_ADJ))
		{
			VpWrite1(VP_AWAY_HEAT_ADJ, c);
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		}
		f = VpRead1(VP_ECO_DHW_ADJ_F);
		c = (u16)(((s16)f * 5) / 9);
		if((s16)c != (s16)VpRead1(VP_ECO_DHW_ADJ))
		{
			VpWrite1(VP_ECO_DHW_ADJ, c);
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		}
		f = VpRead1(VP_EXHEAT_DT_F);
		c = (u16)(((s16)f * 5) / 9);
		if(c != VpRead1(VP_EXHEAT_DT))
		{
			VpWrite1(VP_EXHEAT_DT, c);
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		}
		f = VpRead1(VP_DHW_START_DT_F);
		c = (u16)(((s16)f * 5) / 9);
		if(c != VpRead1(VP_DHW_START_DT))
		{
			VpWrite1(VP_DHW_START_DT, c);
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			Wire_MarkPageChanged(4);
		}
		f = VpRead1(VP_HEAT_START_DT_F);
		c = (u16)(((s16)f * 5) / 9);
		if(c != VpRead1(VP_HEAT_START_DT))
		{
			VpWrite1(VP_HEAT_START_DT, c);
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			Wire_MarkPageChanged(4);
		}
		f = VpRead1(VP_COOL_START_DT_F);
		c = (u16)(((s16)f * 5) / 9);
		if(c != VpRead1(VP_COOL_START_DT))
		{
			VpWrite1(VP_COOL_START_DT, c);
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			Wire_MarkPageChanged(4);
		}
		f = VpRead1(VP_HEAT_CURVE1_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		if(c != VpRead1(VP_HEAT_CURVE1))
		{ VpWrite1(VP_HEAT_CURVE1, c); Ready_To_Save(); Wire_MarkPageChanged(4); }
		f = VpRead1(VP_HEAT_CURVE2_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		if(c != VpRead1(VP_HEAT_CURVE2))
		{ VpWrite1(VP_HEAT_CURVE2, c); Ready_To_Save(); Wire_MarkPageChanged(4); }
		f = VpRead1(VP_HEAT_CURVE3_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		if(c != VpRead1(VP_HEAT_CURVE3))
		{ VpWrite1(VP_HEAT_CURVE3, c); Ready_To_Save(); Wire_MarkPageChanged(4); }
		f = VpRead1(VP_HEAT_CURVE4_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		if(c != VpRead1(VP_HEAT_CURVE4))
		{ VpWrite1(VP_HEAT_CURVE4, c); Ready_To_Save(); Wire_MarkPageChanged(4); }
		f = VpRead1(VP_COOL_CURVE1_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		if(c != VpRead1(VP_COOL_CURVE1))
		{ VpWrite1(VP_COOL_CURVE1, c); Ready_To_Save(); Wire_MarkPageChanged(4); }
		f = VpRead1(VP_COOL_CURVE2_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		if(c != VpRead1(VP_COOL_CURVE2))
		{ VpWrite1(VP_COOL_CURVE2, c); Ready_To_Save(); Wire_MarkPageChanged(4); }
		f = VpRead1(VP_COOL_CURVE3_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		if(c != VpRead1(VP_COOL_CURVE3))
		{ VpWrite1(VP_COOL_CURVE3, c); Ready_To_Save(); Wire_MarkPageChanged(4); }
		f = VpRead1(VP_COOL_CURVE4_F);
		c = (u16)(((s16)f - 32) * 5 / 9);
		if(c != VpRead1(VP_COOL_CURVE4))
		{ VpWrite1(VP_COOL_CURVE4, c); Ready_To_Save(); Wire_MarkPageChanged(4); }
	}
	/* 华氏热水/杀菌定时目标：未按保存不写摄氏，避免编辑乱跳 */
}

void Control_Function1(void)
{
	u16 v = 0;
	u16 page;
	u16 locked;
	u16 mode;

	page = GetPageID();
	if(page != s_last_page)
	{
		u16 prev = s_last_page;
		OnPageChanged(page, prev);
		s_last_page = page;
		if(page == PAGE_STATUS_C || page == PAGE_STATUS_F)
		{
			/* 进状态页放行回包刷新（含页5 十六进制 IO） */
			Page1Changed = 0;
			Page2Changed = 0;
			Page5Changed = 0;
		}
	}

	/* 童锁中：强制停在 70(℃)/71(℉) */
	if(VpRead1(VP_LOCK_ICON))
	{
		if(IsUnitF())
		{
			if(page != PAGE_LOCK_F)
				Page_Change_Handler(PAGE_LOCK_F);
		}
		else if(page != PAGE_LOCK_C)
			Page_Change_Handler(PAGE_LOCK_C);
	}
	/* 温标：强制 VP 与记忆一致，并纠正主页 0↔1 */
	else
	{
		if(VpRead1(VP_UNIT) != s_unit_last)
			VpWrite1(VP_UNIT, s_unit_last);
		if(s_boot_home_guard)
		{
			/* 开机窗口：℃ + 主页0，避免 Flash/屏默认进华氏页1 */
			s_boot_home_guard--;
			if(s_unit_last != 1)
			{
				s_unit_last = 1;
				VpWrite1(VP_UNIT, 1);
			}
			if(page != PAGE_HOME_C)
				Page_Change_Handler(PAGE_HOME_C);
		}
		else if(page == PAGE_HOME_C && IsUnitF())
			Page_Change_Handler(PAGE_HOME_F);
		else if(page == PAGE_HOME_F && !IsUnitF())
			Page_Change_Handler(PAGE_HOME_C);
	}

	/* WiFi 图标不依赖线控回包，每周期刷新 */
	{
		u8 wifi_st = mcu_get_wifi_work_state();
		VpWrite1(VP_ICO_WIFI,
			(wifi_st == WIFI_CONNECTED || wifi_st == WIFI_CONN_CLOUD) ? 1 : 0);
	}

	if(g_rtc_saved_goto_home)
	{
		g_rtc_saved_goto_home = 0;
		s_rtc_home_guard = 50;
		GotoHomeByUnit();
	}
	if(s_rtc_home_guard)
	{
		s_rtc_home_guard--;
		page = GetPageID();
		if(page != PAGE_HOME_C && page != PAGE_HOME_F)
			GotoHomeByUnit();
	}

	Control_LockKeyService();
	PollEditPageVp();

	/* 主页周期刷动图；App 静默期不刷，效仿七寸屏1 下发期让路 UART */
	{
		static u8 s_anim_tick = 0;
		u8 period;

		page = GetPageID();
		if(!WifiDp_AppBusy() &&
			(page == PAGE_HOME_C || page == PAGE_HOME_F))
		{
			period = s_z1_anim_rearm ? 5 : 20;
			if(++s_anim_tick >= period)
			{
				s_anim_tick = 0;
				HomeAnim_UpdateZone1Icons();
			}
		}
	}

	key_dowm = GetValue0F00();
	if(!key_dowm)
		return;

	/* 童锁：锁定时只响应童锁键 */
	locked = VpRead1(VP_LOCK_ICON);
	if(locked && !IsLockKey(getDar1))
		return;

	switch(getDar1)
	{
		case VP_BACK_DI1_CFG: /* 2502：℃→36  ℉→61 */
			VpWrite1(VP_BACK_DI1_CFG, 0);
			Page_Change_Handler(IsUnitF() ? PAGE_DI1_CFG_F : PAGE_DI1_CFG);
		break;

		case VP_BACK_HOME: /* 2003 返回主页 / 模式取消 / 参数返回 */
			page = GetPageID();
			/* 模式页取消：不保存，还原 230A */
			if(page == PAGE_MODE_SEL_UI)
			{
				HandleModeSelCancel();
				break;
			}
			/* 定时编辑未保存：先还原再回主页 */
			if(IsTimerEditPage(page))
			{
				if(page == PAGE_DHW_TIMER_C || page == PAGE_DHW_TIMER_F)
					DiscardDhwTimerEdit();
				else if(page == PAGE_STER_TIMER_C || page == PAGE_STER_TIMER_F)
					DiscardSterTimerEdit();
				else if(page == PAGE_MUTE_TIMER_C)
					DiscardMuteTimerEdit();
				s_timer_skip_restore = 1;
			}
			GotoHomeByUnit();
		break;

		case VP_POWER_BTN: /* 3064；触控键常写 1，按发送侧电源取反才能关 */
		case VP_POWER_BTN_OLD:
			{
				u8 cur_send = (WireSendDATA1.WireSend1.PowerOn & Bit0) ? 1 : 0;

				v = cur_send ? 0 : 1;
			}
			if(v)
			{
				/* 再开机：先锁当前/备份模式，再通电并按冷17/热9装动图 */
				mode = WireSendDATA1.WireSend1.SetMode;
				if(mode == 0)
					mode = Control_RecallSetMode();
				if(mode == 0)
					mode = 0x02;
				WireSendDATA1.WireSend1.SetMode = (u8)mode;
				Control_RememberSetMode((u8)mode);
				Wire_ModeHold();
				WifiDp_SetSwitch(1);	/* 内部 HomeAnim_SyncPowered */
				VpWrite1(VP_POWER_BTN, 1);
				VpWrite1(VP_POWER_BTN_OLD, 1);
				VpWrite1(VP_SET_MODE, Mode_WireToHome((u8)mode));
				VpWrite1(VP_RUN_MODE, Mode_WireToHome((u8)mode));
				VpWrite1(VP_MODE_SEL, Mode_WireToSel((u8)mode));
				VpWrite1(VP_ZONE1_MODE, (mode == 0x01 || mode == 0x09) ? 1 : 0);
				Zone1_SyncHomeSet();
				VpWrite1(VP_SET_MODE_ICON, 1);
				VpWrite1(VP_RUN_MODE_ICON, 1);
				VpWrite1(VP_AMB_TEMP_ICON, 1);
				/* 再强制一次：按当前模式装一区起止 */
				HomeAnim_SyncPowered((u8)mode);
			}
			else
			{
				Control_RememberSetMode(WireSendDATA1.WireSend1.SetMode);
				WifiDp_SetSwitch(0);
				VpWrite1(VP_POWER_BTN, 0);
				VpWrite1(VP_POWER_BTN_OLD, 0);
				HomeAnim_StopAll();
				VpWrite1(VP_SET_MODE_ICON, 0);
				VpWrite1(VP_RUN_MODE_ICON, 0);
				VpWrite1(VP_AMB_TEMP_ICON, 0);
				VpWrite1(VP_SET_MODE, 0);	/* 关机图标；SetMode/备份保留 */
				VpWrite1(VP_RUN_MODE, 0);
			}
		break;

		case VP_GOTO_SET_DHW: /* 2030 → 2/66 */
			s_bak_dhw = VpRead1(VP_SET_DHW);
			SyncAbsFromC(VP_SET_DHW, VP_SET_DHW_F);
			Page_Change_Handler(IsUnitF() ? PAGE_SET_DHW_F : PAGE_SET_DHW);
		break;
		case VP_GOTO_SET_Z1: /* 2031：制冷→3/67 制热→72/73 */
			if(IsZone1Cool())
			{
				/* 3052=1 制冷 → 摄氏3 / 华氏67 */
				s_bak_z1 = VpRead1(VP_SET_ZONE1);
				SyncAbsFromC(VP_SET_ZONE1, VP_SET_ZONE1_F);
				Page_Change_Handler(IsUnitF() ? PAGE_SET_ZONE1_F : PAGE_SET_ZONE1);
			}
			else
			{
				/* 3052=0 制热 → 摄氏72 / 华氏73 */
				s_bak_z1 = VpRead1(VP_SET_ZONE1_HEAT);
				SyncAbsFromC(VP_SET_ZONE1_HEAT, VP_SET_ZONE1_HEAT_F);
				Page_Change_Handler(IsUnitF() ? PAGE_SET_ZONE1_HEAT_F : PAGE_SET_ZONE1_HEAT_C);
			}
		break;
		case VP_GOTO_SET_Z2: /* 2032 → 4/68 */
			s_bak_z2 = VpRead1(VP_SET_ZONE2);
			SyncAbsFromC(VP_SET_ZONE2, VP_SET_ZONE2_F);
			Page_Change_Handler(IsUnitF() ? PAGE_SET_ZONE2_F : PAGE_SET_ZONE2);
		break;

		case VP_UNIT: /* 2033：返回2→华氏页1；返回1→摄氏页0 */
			/* 键常写 1 或写回当前值：相对 s_unit_last 取反，保证记忆跟着变 */
			if(s_key_val == 1 || s_key_val == 2)
			{
				if((u16)s_key_val == s_unit_last)
					v = (s_unit_last == 2) ? 1 : 2;
				else
					v = (u16)s_key_val;
			}
			else
			{
				v = VpRead1(VP_UNIT);
				if(v == s_unit_last || (v != 1 && v != 2))
					v = (s_unit_last == 2) ? 1 : 2;
			}
			s_unit_last = v;
			VpWrite1(VP_UNIT, v);
			SyncAllTempFFromC();
			/* 切温标：℃→℉ 灌 F；℉→℃ 提交 F，勿反方向拧回旧值 */
			if(v == 2)
				InitParamFFromC();
			else
				SyncParamCFromF();
			SyncTimerDispMirrors();
			WifiDpCache.unit = (v == 2) ? DP_UNIT_F : DP_UNIT_C;
			WifiDpFlag.unit = 1;
				Ready_To_Save();
			page = GetPageID();
			/* 童锁中只在 70↔71 切换 */
			if(VpRead1(VP_LOCK_ICON))
			{
				ChildLockGotoPage();
				break;
			}
			if(v == 2)
			{
				/* 华氏：成对页切换；参数子页 34~45/47~49 → 58，勿踢回主页 */
				if(page == PAGE_DI1_CFG)
					Page_Change_Handler(PAGE_DI1_CFG_F);
				else if(page == PAGE_PARAM_C || (page >= 34 && page <= 45) ||
					(page >= 47 && page <= 49))
					Page_Change_Handler(PAGE_PARAM_F);
				else if(page == PAGE_SETTING_C || page == PAGE_DHW_TIMER_C ||
					page == PAGE_STER_TIMER_C || page == PAGE_MUTE_TIMER_C)
					Page_Change_Handler(PAGE_SETTING_F);
				else if(page == PAGE_STATUS_C)
					Page_Change_Handler(PAGE_STATUS_F);
				else if(page == PAGE_SET_DHW)
					Page_Change_Handler(PAGE_SET_DHW_F);
				else if(page == PAGE_SET_ZONE1)
					Page_Change_Handler(PAGE_SET_ZONE1_F);
				else if(page == PAGE_SET_ZONE1_HEAT_C)
					Page_Change_Handler(PAGE_SET_ZONE1_HEAT_F);
				else if(page == PAGE_SET_ZONE2)
					Page_Change_Handler(PAGE_SET_ZONE2_F);
				else if(page == PAGE_EH_C)
					Page_Change_Handler(PAGE_EH_F);
				else if(page == PAGE_STER_ON || page == PAGE_STER_OFF)
					Page_Change_Handler(PAGE_STER_ON_F);
				else
					Page_Change_Handler(PAGE_HOME_F);
			}
			else
			{
				if(page == PAGE_DI1_CFG_F)
					Page_Change_Handler(PAGE_DI1_CFG);
				else if(page == PAGE_PARAM_F || (page >= 59 && page <= 64))
					Page_Change_Handler(PAGE_PARAM_C);
				else if(page == PAGE_SETTING_F || page == PAGE_DHW_TIMER_F ||
					page == PAGE_STER_TIMER_F)
					Page_Change_Handler(PAGE_SETTING_C);
				else if(page == PAGE_STATUS_F)
					Page_Change_Handler(PAGE_STATUS_C);
				else if(page == PAGE_SET_DHW_F)
					Page_Change_Handler(PAGE_SET_DHW);
				else if(page == PAGE_SET_ZONE1_F)
					Page_Change_Handler(PAGE_SET_ZONE1);
				else if(page == PAGE_SET_ZONE1_HEAT_F)
					Page_Change_Handler(PAGE_SET_ZONE1_HEAT_C);
				else if(page == PAGE_SET_ZONE2_F)
					Page_Change_Handler(PAGE_SET_ZONE2);
				else if(page == PAGE_EH_F)
					Page_Change_Handler(PAGE_EH_C);
				else if(page == PAGE_STER_ON_F)
					Page_Change_Handler(PAGE_STER_ON);
				else
					Page_Change_Handler(PAGE_HOME_C);
			}
		break;

		case VP_LANG: /* 2034：1中文→主页0；2英文暂空。勿 Language_Change(23) */
			if(s_key_val == 1 || s_key_val == 2)
				v = (u16)s_key_val;
			else
			{
				v = VpRead1(VP_LANG);
				if(v != 1 && v != 2)
					v = 1;
			}
			VpWrite1(VP_LANG, v);
			/* Language_Change(n) 写 DGUS 0xDE 切字库；23 是旧工程英文库号，中文调用会乱码 */
			Ready_To_Save();
			if(v == 1)
				Page_Change_Handler(PAGE_HOME_C);	/* 中文固定回主界面页 0 */
			else
				GotoHomeByUnit();
		break;

		case VP_GOTO_STATUS: /* 2035 → 13/54 */
			Page_Change_Handler(IsUnitF() ? PAGE_STATUS_F : PAGE_STATUS_C);
		break;

		case VP_DHW_TIMER_EN: /* 2036：仅改界面，保存并生效才落盘/发线控 */
		case VP_DHW_TIMER_EN_F:
			if(getDar1 == VP_DHW_TIMER_EN_F)
				VpCopyWord(VP_DHW_TIMER_EN_F, VP_DHW_TIMER_EN);
			else
				VpCopyWord(VP_DHW_TIMER_EN, VP_DHW_TIMER_EN_F);
			VpWrite1(VP_ICO_DHW_TIMER, VpRead1(VP_DHW_TIMER_EN) ? 1 : 0);
			Wire_Page3EditHold();
		break;
		case VP_STER_TIMER_EN: /* 2037 */
		case VP_STER_TIMER_EN_F:
			if(getDar1 == VP_STER_TIMER_EN_F)
				VpCopyWord(VP_STER_TIMER_EN_F, VP_STER_TIMER_EN);
			else
				VpCopyWord(VP_STER_TIMER_EN, VP_STER_TIMER_EN_F);
			Wire_Page3EditHold();
		break;

		case VP_DHW_SAVE_OK: /* 2038：设置→显示后回 31/65 */
			ApplyDhwTimerSave();
			BackupDhwTimer();
			s_timer_skip_restore = 1;
			Wire_MarkPageChanged(3);
			WifiDpFlag.water_timer = 1;
			GotoSettingByUnit();
		break;
		case VP_STER_SAVE_OK: /* 2039：设置→显示后回 31/65 */
			ApplySterTimerSave();
			BackupSterTimer();
			s_timer_skip_restore = 1;
			Wire_MarkPageChanged(3);
			WifiDpFlag.ster_timer = 1;
			GotoSettingByUnit();
		break;
		case VP_DHW_SAVE_CANCEL: /* 2050：恢复设置并刷显示 */
			DiscardDhwTimerEdit();
			BackupDhwTimer();
			s_timer_skip_restore = 1;	/* 已手动还原，离页勿再 Restore */
			GotoSettingByUnit();
		break;
		case VP_STER_SAVE_CANCEL: /* 2051 */
			DiscardSterTimerEdit();
			BackupSterTimer();
			s_timer_skip_restore = 1;
			GotoSettingByUnit();
		break;

		/*
		 * 童锁键：同七寸屏1 的 2030/2031/2032
		 * 3060=同步目标（屏工程持续按压初值0、松开1，故 0=按下）
		 * 3061=按下开始计时  3062=松开取消
		 */
		case VP_LOCK0: /* 3060 */
		case VP_LOCK0_OLD:
			s_lock_touch_age = 0;
			if(VpRead1(VP_LOCK0) == 0)
				ChildLockPressStart();
			else if(LockKeyCountEnalbe && !s_lock_done)
				ChildLockCancel();
		break;
		case VP_LOCK1: /* 3061 按下 */
		case VP_LOCK1_OLD:
			ChildLockPressStart();
		break;
		case VP_LOCK2: /* 3062 松开 */
		case VP_LOCK2_OLD:
			s_lock_touch_age = 0;
			s_lock_need_release = 0;
			ChildLockCancel();
		break;
		case VP_LOCK_ICON: /* 3063 仅图标，不当按键 */
		break;

		case VP_BRIGHTNESS: /* 2060 */
			ApplyBrightness();
		break;

		case VP_DISP_YEAR:
		case VP_DISP_MONTH:
		case VP_DISP_DAY:
		case VP_DISP_HOUR:
		case VP_DISP_MIN:
			RTC_ClampEditDateVp();
		break;

		case VP_TIMESET_YEAR:
		case VP_TIMESET_MONTH:
		case VP_TIMESET_DAY:
		case VP_TIMESET_HOUR:
		case VP_TIMESET_MIN:
			RTC_ClampTimeSetVp();
		break;
		case VP_GOTO_TIMER_SET: /* 30A0：定时设置 ℃31 / ℉65；编辑页当返回 */
			page = GetPageID();
			if(IsTimerEditPage(page))
			{
				if(page == PAGE_DHW_TIMER_C || page == PAGE_DHW_TIMER_F)
					DiscardDhwTimerEdit();
				else if(page == PAGE_STER_TIMER_C || page == PAGE_STER_TIMER_F)
					DiscardSterTimerEdit();
				else if(page == PAGE_MUTE_TIMER_C)
					DiscardMuteTimerEdit();
				s_timer_skip_restore = 1;
			}
			GotoSettingByUnit();
		break;
		case VP_TIME_SAVE_OK: /* 3006 */
			Ready4WriteRTC();
			s_rtc_home_guard = 50;
			GotoHomeByUnit();
		break;
		case VP_TIME_SAVE_CANCEL: /* 3007 */
			Control_SyncTimeSetFromDisplay();
			GotoHomeByUnit();
		break;

		case VP_MUTE_SW:
			/* 编辑中不落盘；保存并生效再写 */
			Wire_Page3EditHold();
		break;
		case VP_MUTE_SAVE: /* 3011：设置→显示后回 31/65 */
			SyncMuteDispToSet();
			SyncMuteSetToDisp();
			BackupMuteTimer();
			s_timer_skip_restore = 1;
			Ready_To_Save();
			Wire_MarkPageChanged(3);
			WifiDpFlag.mute = 1;
			GotoSettingByUnit();
		break;
		case VP_MUTE_CANCEL: /* 3018 */
			DiscardMuteTimerEdit();
			BackupMuteTimer();
			s_timer_skip_restore = 1;
			GotoSettingByUnit();
		break;

		case VP_ECO_SW:
			WifiDpCache.eco = VpRead1(VP_ECO_SW) ? 1 : 0;
			WifiDpFlag.eco = 1;
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			Wire_MarkPageChanged(4);
		break;
		case VP_ECO_SAVE: /* 3013：开关 → 主页图标 + WiFi 上报 */
			VpCopyWord(VP_ECO_SW, VP_ECO_ICON);
			if(VpRead1(VP_ECO_SW))
			{
				VpWrite1(VP_AWAY_SW, 0);
				VpWrite1(VP_AWAY_ICON, 0);
			}
			WifiDpCache.eco = VpRead1(VP_ECO_SW) ? 1 : 0;
			WifiDpCache.leave = VpRead1(VP_AWAY_SW) ? 1 : 0;
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			Wire_MarkPageChanged(4);
			WifiDpFlag.eco = 1;
			WifiDpFlag.leave = 1;
		break;

		case VP_AWAY_SW:
			WifiDpCache.leave = VpRead1(VP_AWAY_SW) ? 1 : 0;
			WifiDpFlag.leave = 1;
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			Wire_MarkPageChanged(4);
		break;
		case VP_AWAY_SAVE:
			VpCopyWord(VP_AWAY_SW, VP_AWAY_ICON);
			if(VpRead1(VP_AWAY_SW))
			{
				VpWrite1(VP_ECO_SW, 0);
				VpWrite1(VP_ECO_ICON, 0);
			}
			WifiDpCache.eco = VpRead1(VP_ECO_SW) ? 1 : 0;
			WifiDpCache.leave = VpRead1(VP_AWAY_SW) ? 1 : 0;
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			Wire_MarkPageChanged(4);
			WifiDpFlag.eco = 1;
			WifiDpFlag.leave = 1;
		break;

		case VP_PURGE_SW:
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			VpWrite1(VP_PURGE_ICON, VpRead1(VP_PURGE_SW) ? 1 : 0);
		break;
		case VP_PURGE_SAVE:
			VpCopyWord(VP_PURGE_SW, VP_PURGE_ICON);
			Ready_To_Save();
			Wire_MarkPageChanged(1);
		break;

		case VP_WIFI_RESET: /* 3020 */
			WifiResetHandler();
		break;

		case VP_DHW_REP_ALL: /* 3037 键值=0：点一次=周一~日全亮（未保存不发线控） */
			DhwRepSelectAll();
			Wire_Page3EditHold();
		break;
		case VP_STER_REP_ALL: /* 303F 同上 */
			SterRepSelectAll();
			Wire_Page3EditHold();
		break;

		case VP_TANK_EH_SW:
		case VP_MAIN_EH_SW:
			HandleEhExclusive(getDar1);
			VpCopyWord(VP_TANK_EH_SW, VP_TANK_EH_SW_F);
			VpCopyWord(VP_MAIN_EH_SW, VP_MAIN_EH_SW_F);
		break;
		case VP_TANK_EH_SW_F:
			VpCopyWord(VP_TANK_EH_SW_F, VP_TANK_EH_SW);
			HandleEhExclusive(VP_TANK_EH_SW);
			VpCopyWord(VP_TANK_EH_SW, VP_TANK_EH_SW_F);
			VpCopyWord(VP_MAIN_EH_SW, VP_MAIN_EH_SW_F);
		break;
		case VP_MAIN_EH_SW_F:
			VpCopyWord(VP_MAIN_EH_SW_F, VP_MAIN_EH_SW);
			HandleEhExclusive(VP_MAIN_EH_SW);
			VpCopyWord(VP_TANK_EH_SW, VP_TANK_EH_SW_F);
			VpCopyWord(VP_MAIN_EH_SW, VP_MAIN_EH_SW_F);
		break;

		case VP_GOTO_EH: /* 2120 → 27/53 */
			Page_Change_Handler(IsUnitF() ? PAGE_EH_F : PAGE_EH_C);
		break;

		case VP_STER_GOTO: /* 304C：℃→30/28；℉→69（TouchConfig 20C2） */
			v = (WireReceivedData1.WireReceive1.Status & Bit1) ? 1 : 0;
			if(!v)
				v = VpRead1(VP_STER_TIMER_EN) ? 1 : 0;
			if(v)
				Wire_TriggerSterOnce();
			if(IsUnitF())
			{
				/* ℉：保留 2116/20C2，禁止 C→F 整数换算导致再进页不一致 */
				VpWrite1(VP_STER_SET_TEMP_F, VpRead1(VP_STER_TGT_F));
				VpWrite1(VP_STER_SET_TEMP, VpRead1(VP_STER_TGT_C));
				SyncAbsFromC(VP_STER_CUR_TEMP, VP_STER_CUR_TEMP_F);
				Page_Change_Handler(PAGE_STER_ON_F);
			}
			else
			{
				SyncAbsFromC(VP_STER_CUR_TEMP, VP_STER_CUR_TEMP_F);
				SyncAbsFromC(VP_STER_SET_TEMP, VP_STER_SET_TEMP_F);
				SyncAbsFromC(VP_STER_TGT_C, VP_STER_TGT_F);
				Page_Change_Handler(v ? PAGE_STER_ON : PAGE_STER_OFF);
			}
		break;

		case VP_DEFROST_SW:
			Ready_To_Save();
			Wire_TriggerDefrostOnce();
			Page_Change_Handler(PAGE_DEFROST_ON);
		break;
		case VP_DEFROST_GOTO: /* 3051 */
			v = (WireReceivedData1.WireReceive1.Status & Bit0) ? 1 : 0;
			if(!v)
				v = VpRead1(VP_DEFROST_SW) ? 1 : 0;
			if(v)
				Wire_TriggerDefrostOnce();
			Page_Change_Handler(v ? PAGE_DEFROST_ON : PAGE_DEFROST_OFF);
		break;

		case VP_ZONE1_MODE: /* 3052 制冷/制热 */
			ApplyZone1Mode();
		break;

		case VP_HIST_PREV: /* 3090 */
			ErrorHistory_PagePrev();
		break;
		case VP_HIST_NEXT: /* 3091 */
			ErrorHistory_PageNext();
		break;
		case 0x308E: /* 进历史页可绑：复位第1页并刷新 */
			ErrorHistory_ResetPage();
		break;

		case VP_GOTO_PARAM: /* 3092 → 33/58 */
			Page_Change_Handler(IsUnitF() ? PAGE_PARAM_F : PAGE_PARAM_C);
		break;

		case VP_DHW_START_DT:
		case VP_HEAT_START_DT:
		case VP_COOL_START_DT:
		case VP_DHW_PRIORITY:
		case VP_AUX_HEAT:
		case VP_FORCE_PUMP:
		case VP_TEST_MODE:
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			Wire_MarkPageChanged(5);
		break;
		case VP_DHW_START_DT_F:
			VpWrite1(VP_DHW_START_DT, (u16)((s16)(VpRead1(VP_DHW_START_DT_F) * 5) / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			Wire_MarkPageChanged(4);
		break;
		case VP_HEAT_START_DT_F:
			VpWrite1(VP_HEAT_START_DT, (u16)((s16)(VpRead1(VP_HEAT_START_DT_F) * 5) / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			Wire_MarkPageChanged(4);
		break;
		case VP_COOL_START_DT_F:
			VpWrite1(VP_COOL_START_DT, (u16)((s16)(VpRead1(VP_COOL_START_DT_F) * 5) / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			Wire_MarkPageChanged(4);
		break;
		case VP_HEAT_MIN_T4_F:
			VpWrite1(VP_HEAT_MIN_T4, (u16)(((s16)VpRead1(VP_HEAT_MIN_T4_F) - 32) * 5 / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_EXHEAT_T4_F:
			VpWrite1(VP_EXHEAT_T4, (u16)(((s16)VpRead1(VP_EXHEAT_T4_F) - 32) * 5 / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_ECO_COOL_ADJ_F:
			VpWrite1(VP_ECO_COOL_ADJ, (u16)(((s16)VpRead1(VP_ECO_COOL_ADJ_F) * 5) / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_AWAY_COOL_ADJ_F:
			VpWrite1(VP_AWAY_COOL_ADJ, (u16)(((s16)VpRead1(VP_AWAY_COOL_ADJ_F) * 5) / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_ECO_HEAT_ADJ_F:
			VpWrite1(VP_ECO_HEAT_ADJ, (u16)(((s16)VpRead1(VP_ECO_HEAT_ADJ_F) * 5) / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_AWAY_HEAT_ADJ_F:
			VpWrite1(VP_AWAY_HEAT_ADJ, (u16)(((s16)VpRead1(VP_AWAY_HEAT_ADJ_F) * 5) / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_ECO_DHW_ADJ_F:
			VpWrite1(VP_ECO_DHW_ADJ, (u16)(((s16)VpRead1(VP_ECO_DHW_ADJ_F) * 5) / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_EXHEAT_DT_F:
			VpWrite1(VP_EXHEAT_DT, (u16)(((s16)VpRead1(VP_EXHEAT_DT_F) * 5) / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;

		case VP_AUX_HEAT_KEY:
			HandleAuxHeatKey();
		break;

		case VP_ZONE2_SEL:
			Ready_To_Save();
			Wire_MarkPageChanged(5);
		break;

		case VP_ECO_COOL_ADJ:
		case VP_AWAY_COOL_ADJ:
		case VP_ECO_HEAT_ADJ:
		case VP_AWAY_HEAT_ADJ:
		case VP_ECO_DHW_ADJ:
		case VP_HEAT_MIN_T4:
		case VP_EXHEAT_T4:
		case VP_EXHEAT_TIME:
		case VP_EXHEAT_DT:
		case VP_CLIMATE_CURVE:
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;

		case VP_PUMP_DT:
			SyncPumpDtDisp();
			VpCopyWord(VP_PUMP_DT, VP_PUMP_DT_F);
			VpCopyWord(VP_PUMP_DT_DISP, VP_PUMP_DT_DISP_F);
		break;
		case VP_PUMP_DT_DISP:
			/* 屏端按整数℃加减时，换算回 0.1℃ */
			v = VpRead1(VP_PUMP_DT_DISP);
			if(v < 3)
				v = 3;
			else if(v > 8)
				v = 8;
			VpWrite1(VP_PUMP_DT, (u16)(v * 10));
			VpWrite1(VP_PUMP_DT_DISP, v);
			VpWrite1(VP_PUMP_DT_F, (u16)(v * 10));
			VpWrite1(VP_PUMP_DT_DISP_F, v);
			Ready_To_Save();
			Wire_MarkPageChanged(1);
		break;
		case VP_PUMP_DT_F:
			v = VpRead1(VP_PUMP_DT_F);
			if(v < 35)
				v = 35;
			else if(v > 80)
				v = 80;
			VpWrite1(VP_PUMP_DT, v);
			SyncPumpDtDisp();
		break;
		case VP_CLIMATE_EDIT:
			/* 点选 0~11 写入 2204，仅挡回包；等 2203=2 再拷到 2504 下发 */
			if(s_key_val <= 11)
				VpWrite1(VP_CLIMATE_EDIT, (u16)s_key_val);
			Wire_Page4EditHold();
		break;
		case VP_DI_EDIT:
			/* 选项键值直接写入编辑区 0~5 */
			if(s_key_val <= 5)
				VpWrite1(VP_DI_EDIT, (u16)s_key_val);
			Ready_To_Save();
		break;
		case VP_DO_EDIT:
			if(s_key_val <= 8)
				VpWrite1(VP_DO_EDIT, (u16)s_key_val);
			Ready_To_Save();
		break;

		case VP_HEAT_CURVE1_F:
			VpWrite1(VP_HEAT_CURVE1, (u16)(((s16)VpRead1(VP_HEAT_CURVE1_F) - 32) * 5 / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_HEAT_CURVE2_F:
			VpWrite1(VP_HEAT_CURVE2, (u16)(((s16)VpRead1(VP_HEAT_CURVE2_F) - 32) * 5 / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_HEAT_CURVE3_F:
			VpWrite1(VP_HEAT_CURVE3, (u16)(((s16)VpRead1(VP_HEAT_CURVE3_F) - 32) * 5 / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_HEAT_CURVE4_F:
			VpWrite1(VP_HEAT_CURVE4, (u16)(((s16)VpRead1(VP_HEAT_CURVE4_F) - 32) * 5 / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_COOL_CURVE1_F:
			VpWrite1(VP_COOL_CURVE1, (u16)(((s16)VpRead1(VP_COOL_CURVE1_F) - 32) * 5 / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_COOL_CURVE2_F:
			VpWrite1(VP_COOL_CURVE2, (u16)(((s16)VpRead1(VP_COOL_CURVE2_F) - 32) * 5 / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_COOL_CURVE3_F:
			VpWrite1(VP_COOL_CURVE3, (u16)(((s16)VpRead1(VP_COOL_CURVE3_F) - 32) * 5 / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_COOL_CURVE4_F:
			VpWrite1(VP_COOL_CURVE4, (u16)(((s16)VpRead1(VP_COOL_CURVE4_F) - 32) * 5 / 9));
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_HEAT_CURVE1:
		case VP_HEAT_CURVE2:
		case VP_HEAT_CURVE3:
		case VP_HEAT_CURVE4:
		case VP_COOL_CURVE1:
		case VP_COOL_CURVE2:
		case VP_COOL_CURVE3:
		case VP_COOL_CURVE4:
		case VP_HEAT_CURVE_ADJ:
		case VP_COOL_CURVE_ADJ:
		case VP_COOL_CURVE_SEL:
			Ready_To_Save();
			Wire_MarkPageChanged(4);
		break;
		case VP_HEAT_DHW_SW_DT:
		case VP_COOL_DHW_SW_DT:
			Ready_To_Save();
			Wire_MarkPageChanged(1);
		break;

		case VP_CLIMATE_KEY:
			HandleClimateKey();
		break;
		case VP_PUMP_CTRL:
			Ready_To_Save();
			Wire_MarkPageChanged(3);
		break;
		case VP_PUMP_CTRL_KEY:
			HandlePumpCtrlKey();
		break;

		case VP_DI1:	/* 点 2508：同步到 2300 */
			DiOpenEdit(1);
			Ready_To_Save();
			Wire_MarkPageChanged(3);
		break;
		case VP_DI2:
			DiOpenEdit(2);
			Ready_To_Save();
			Wire_MarkPageChanged(3);
		break;
		case VP_DI3:
			DiOpenEdit(3);
			Ready_To_Save();
			Wire_MarkPageChanged(3);
		break;
		case VP_DI4:
			DiOpenEdit(4);
			Ready_To_Save();
			Wire_MarkPageChanged(3);
		break;
		case VP_DO1:
			DoOpenEdit(1);
			Ready_To_Save();
			Wire_MarkPageChanged(3);
		break;
		case VP_DO2:
			DoOpenEdit(2);
			Ready_To_Save();
			Wire_MarkPageChanged(3);
		break;
		case VP_DO3:
			DoOpenEdit(3);
			Ready_To_Save();
			Wire_MarkPageChanged(3);
		break;
		case VP_DI_KEY:
			HandleDiKey();
		break;
		case VP_DI_SAVE:	/* 2301：0=2300→2508/220A.. 并返回 */
			HandleDiSave();
		break;
		case VP_DO_KEY:
			HandleDoKey();
		break;
		case VP_DO_SAVE:
			HandleDoSave();
		break;

		case VP_FACTORY_RESET:
			HandleFactoryReset();
		break;
		case VP_MODE_SEL_SAVE: /* 230B：0=保存同步并回主页；非0=取消不改模式 */
			v = (u16)s_key_val;	/* 与 DI/DO 保存键相同：0保存 1取消 */
			VpWrite1(VP_MODE_SEL_SAVE, 0);
			if(v == 0)
				HandleModeSelSaveAndHome();
			else
				HandleModeSelCancel();
		break;
		case VP_MODE_SEL:
			/* 页50：只改 230A 选中显示，不写线控；等 230B=0 保存才生效 */
			v = VpRead1(VP_MODE_SEL);
			if(v < 1 || v > 5)
			{
				if(s_key_val >= 1 && s_key_val <= 5)
					v = (u16)s_key_val;
				else
					break;
			}
			VpWrite1(VP_MODE_SEL, v);
		break;

		case VP_SET_DHW:
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			SyncAbsFromC(VP_SET_DHW, VP_SET_DHW_F);
		break;
		case VP_SET_DHW_F:
			{
				s16 f = (s16)VpRead1(VP_SET_DHW_F);
				VpWrite1(VP_SET_DHW, (u16)(((f - 32) * 5) / 9));
			}
			Ready_To_Save();
			Wire_MarkPageChanged(1);
		break;
		case VP_SET_ZONE1: /* 2022 制冷设定页℃ — 只改冷，不动热 */
			Zone1_RememberFromVp();
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			SyncAbsFromC(VP_SET_ZONE1, VP_SET_ZONE1_F);
			Zone1_SyncHomeSet();
		break;
		case VP_SET_ZONE1_F: /* 2412 制冷设定页℉ */
			{
				s16 f = (s16)VpRead1(VP_SET_ZONE1_F);
				VpWrite1(VP_SET_ZONE1, (u16)(((f - 32) * 5) / 9));
			}
			Zone1_RememberFromVp();
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			Zone1_SyncHomeSet();
		break;
		case VP_SET_ZONE1_HEAT: /* 30A2 制热设定页℃ — 只改热，不动冷 */
			Zone1_RememberFromVp();
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			SyncAbsFromC(VP_SET_ZONE1_HEAT, VP_SET_ZONE1_HEAT_F);
			Zone1_SyncHomeSet();
		break;
		case VP_SET_ZONE1_HEAT_F: /* 30A4 制热设定页℉ */
			{
				s16 f = (s16)VpRead1(VP_SET_ZONE1_HEAT_F);
				VpWrite1(VP_SET_ZONE1_HEAT, (u16)(((f - 32) * 5) / 9));
			}
			Zone1_RememberFromVp();
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			Zone1_SyncHomeSet();
		break;
		case VP_HOME_SET_Z1: /* 30A6 主页改温→只写当前冷或热 */
			{
				u16 t = VpRead1(VP_HOME_SET_Z1);
				if(IsZone1Cool())
				{
					s_z1_cool_c = t;
					Zone1_ClampCool(&s_z1_cool_c);
					VpWrite1(VP_SET_ZONE1, s_z1_cool_c);
					SyncAbsFromC(VP_SET_ZONE1, VP_SET_ZONE1_F);
				}
				else
				{
					s_z1_heat_c = t;
					Zone1_ClampHeat(&s_z1_heat_c);
					VpWrite1(VP_SET_ZONE1_HEAT, s_z1_heat_c);
					SyncAbsFromC(VP_SET_ZONE1_HEAT, VP_SET_ZONE1_HEAT_F);
				}
			}
			Ready_To_Save();
			Wire_MarkPageChanged(1);
			SyncAbsFromC(VP_HOME_SET_Z1, VP_HOME_SET_Z1_F);
		break;
		case VP_HOME_SET_Z1_F: /* 30A8：保留用户℉，只回写当前模式℃ */
			{
				s16 f = (s16)VpRead1(VP_HOME_SET_Z1_F);
				u16 c = (u16)(((f - 32) * 5) / 9);
				VpWrite1(VP_HOME_SET_Z1, c);
				if(IsZone1Cool())
				{
					s_z1_cool_c = c;
					Zone1_ClampCool(&s_z1_cool_c);
					VpWrite1(VP_SET_ZONE1, s_z1_cool_c);
				}
				else
				{
					s_z1_heat_c = c;
					Zone1_ClampHeat(&s_z1_heat_c);
					VpWrite1(VP_SET_ZONE1_HEAT, s_z1_heat_c);
				}
			}
			Ready_To_Save();
			Wire_MarkPageChanged(1);
		break;
		case VP_SET_ZONE2:
			Ready_To_Save();
			Wire_MarkPageChanged(5);
			SyncAbsFromC(VP_SET_ZONE2, VP_SET_ZONE2_F);
		break;
		case VP_SET_ZONE2_F:
			{
				s16 f = (s16)VpRead1(VP_SET_ZONE2_F);
				VpWrite1(VP_SET_ZONE2, (u16)(((f - 32) * 5) / 9));
			}
			Ready_To_Save();
			Wire_MarkPageChanged(5);
		break;

		case VP_DHW_TGT_C:
			Wire_Page3EditHold();
		break;
		case VP_DHW_TGT_F:
			Wire_Page3EditHold();
		break;
		case VP_STER_TGT_C:
			if(!IsUnitF())
				VpWrite1(VP_STER_SET_TEMP, VpRead1(VP_STER_TGT_C));
			Wire_Page3EditHold();
		break;
		case VP_STER_TGT_F:
			VpWrite1(VP_STER_SET_TEMP_F, VpRead1(VP_STER_TGT_F));
			Wire_Page3EditHold();
		break;
		case VP_STER_SET_TEMP:
			if(!IsUnitF())
				VpWrite1(VP_STER_TGT_C, VpRead1(VP_STER_SET_TEMP));
			Wire_Page3EditHold();
		break;
		case VP_STER_SET_TEMP_F: /* 20C2：未保存不写℃ */
			VpWrite1(VP_STER_TGT_F, VpRead1(VP_STER_SET_TEMP_F));
			Wire_Page3EditHold();
		break;

		default:
			/* 定时开始/结束时分：仅改 VP；H2 改动同步到设置区，取消靠 bak 还原 */
			if(getDar1 >= VP_DHW_ON_H && getDar1 <= VP_DHW_OFF_M)
			{
				SyncDhwSetToDisp();
				Wire_Page3EditHold();
			}
			else if(getDar1 >= VP_DHW_ON_H2 && getDar1 <= VP_DHW_OFF_M2)
			{
				SyncDhwDispToSet();
				Wire_Page3EditHold();
			}
			else if(getDar1 >= VP_STER_ON_H && getDar1 <= VP_STER_ON_M)
			{
				SyncSterSetToDisp();
				Wire_Page3EditHold();
			}
			else if(getDar1 >= VP_STER_ON_H2 && getDar1 <= VP_STER_ON_M2)
			{
				SyncSterDispToSet();
				Wire_Page3EditHold();
			}
			else if(getDar1 >= VP_MUTE_ON_H && getDar1 <= VP_MUTE_OFF_M)
			{
				SyncMuteSetToDisp();
				Wire_Page3EditHold();
			}
			else if(getDar1 >= VP_MUTE_ON_H2 && getDar1 <= VP_MUTE_OFF_M2)
			{
				SyncMuteDispToSet();
				Wire_Page3EditHold();
			}
			/*
			 * 星期：循环增量 0↔1，屏已写入新值。
			 * 只同步三路 VP + 若有一天灭则全选灯灭；不落盘。
			 */
			else if(getDar1 >= VP_DHW_WEEK0 && getDar1 <= VP_DHW_WEEK6)
			{
				DhwRepApplyTouch((u8)(getDar1 - VP_DHW_WEEK0), getDar1);
				Wire_Page3EditHold();
			}
			else if(getDar1 >= VP_DHW_REP0 && getDar1 <= VP_DHW_REP6)
			{
				DhwRepApplyTouch((u8)(getDar1 - VP_DHW_REP0), getDar1);
				Wire_Page3EditHold();
			}
			else if(getDar1 >= VP_DHW_WEEK_DISP0 && getDar1 <= VP_DHW_WEEK_DISP6)
			{
				DhwRepApplyTouch((u8)(getDar1 - VP_DHW_WEEK_DISP0), getDar1);
				Wire_Page3EditHold();
			}
			else if(getDar1 >= VP_STER_WEEK0 && getDar1 <= VP_STER_WEEK6)
			{
				SterRepApplyTouch((u8)(getDar1 - VP_STER_WEEK0), getDar1);
				Wire_Page3EditHold();
			}
			else if(getDar1 >= VP_STER_REP0 && getDar1 <= VP_STER_REP6)
			{
				SterRepApplyTouch((u8)(getDar1 - VP_STER_REP0), getDar1);
				Wire_Page3EditHold();
			}
			else if(getDar1 >= VP_STER_WEEK_DISP0 && getDar1 <= VP_STER_WEEK_DISP6)
			{
				SterRepApplyTouch((u8)(getDar1 - VP_STER_WEEK_DISP0), getDar1);
				Wire_Page3EditHold();
			}
		break;
	}
}

void Temp_Limit(unsigned short Addr, unsigned char TempType)
{
	Addr = Addr;
	TempType = TempType;
}
