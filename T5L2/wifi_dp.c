/******************************************************************************
  wifi_dp.c - 采暖热泵涂鸦 DP（严格仅 mcu_sdk/protocol.h 产品表）

  PRODUCT_KEY: vlc6nh1duywsucao
  允许上报的 DP（勿与七寸屏1旧表混淆）：
    1  开关          2  模式        24 温标       36 环境温度
    101热水当前     102热水设定    103一区当前   104一区设定
    105二区当前     106二区设定    107经济       108离家
    109故障         110热水定时RAW 111静音RAW    112杀菌RAW
    114热水状态     115一区状态    116一区模式   117二区状态  118二区模式

  平台若显示「除霜频率/除霜退出T3/历史故障/内外机定时」等旧名：
  是云端产品 DP 名称未更新或绑错产品——数值仍是上表（见全量同步顺序）。
******************************************************************************/

#include "wifi_dp.h"
#include "wifi_dp_fault.h"
#include "control.h"
#include "wirecommunicate.h"
#include "mcu_api.h"
#include "protocol.h"

WIFI_DP_CACHE xdata WifiDpCache;
WIFI_DP_FLAG xdata WifiDpFlag;

#define WIFI_DP_STEP_DIV		20U	/* 10ms×20≈200ms，每次最多 1 条 */
#define WIFI_DP_SLOT_MAX		21U
#define WIFI_DP_TEMP_DELTA_C10	10	/* 热水/温区当前（0.1℃单位）：变化≥1℃再报 */
#define WIFI_DP_AROUND_DELTA_C	1	/* 环境温（整数℃）：变化超过1℃再报 */
#define WIFI_DP_APP_QUIET_TICKS	50U	/* 10ms×50≈500ms：效仿七寸屏1 下发期停主动上报 */
#define WIFI_DP_PEND_PAGE_NONE	0xFF

/* 全量/增量统一槽位：仅上表 DP，禁止其它 dpid */
typedef enum {
	SLOT_SW = 0,
	SLOT_MODE,
	SLOT_UNIT,
	SLOT_AROUND,
	SLOT_WATER_CUR,
	SLOT_WATER_SET,
	SLOT_FIRST_CUR,
	SLOT_FIRST_SET,
	SLOT_SECOND_CUR,
	SLOT_SECOND_SET,
	SLOT_ECO,
	SLOT_LEAVE,
	SLOT_FAILURE,
	SLOT_WATER_TIMER,
	SLOT_MUTE,
	SLOT_STER,
	SLOT_WATER_ST,
	SLOT_FIRST_ST,
	SLOT_FIRST_MD,
	SLOT_SECOND_ST,
	SLOT_SECOND_MD
} WIFI_DP_SLOT;

static u8 s_step_div;
static u8 s_full_idx;
static u8 s_full_busy;
static u8 s_app_quiet;			/* 剩余静默拍数（每 10ms -1） */
static u8 s_full_deferred;		/* 静默期收到 all_data_update */
static u8 s_pend_page;			/* 延后翻页：PAGE_HOME_* 或 NONE */
static u8 s_pend_anim;			/* 0无 1 SyncPowered 2 StopAll */
static u8 s_pend_anim_mode;
static u8 s_pend_timer_ui;		/* 延后定时界面刷新 */
static s16 s_last_around = (s16)0x8000;
static s16 s_last_wcur = (s16)0x8000;
static s16 s_last_fcur = (s16)0x8000;
static s16 s_last_scur = (s16)0x8000;
/* 已上报影子：相同则跳过（全量强制除外） */
static u8 s_sh_sw = 0xFF, s_sh_mode = 0xFF, s_sh_unit = 0xFF;
static u8 s_sh_eco = 0xFF, s_sh_leave = 0xFF;
static u16 s_sh_fail = 0xFFFF;
static u16 s_sh_wset = 0xFFFF, s_sh_fset = 0xFFFF, s_sh_sset = 0xFFFF;
static u8 s_sh_wst = 0xFF, s_sh_fst = 0xFF, s_sh_fmd = 0xFF;
static u8 s_sh_sst = 0xFF, s_sh_smd = 0xFF;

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

/* 变化 ≥ delta ℃ 再报 */
static bit TempDeltaOk(s16 cur, s16 *last, s16 delta)
{
	s16 dx;

	if(*last == (s16)0x8000)
	{
		*last = cur;
		return 1;
	}
	dx = (s16)(cur - *last);
	if(dx < 0)
		dx = (s16)(-dx);
	if(dx < delta)
		return 0;
	*last = cur;
	return 1;
}

/* 变化超过 delta ℃ 再报（环境温专用） */
static bit TempDeltaExceed(s16 cur, s16 *last, s16 delta)
{
	s16 dx;

	if(*last == (s16)0x8000)
	{
		*last = cur;
		return 1;
	}
	dx = (s16)(cur - *last);
	if(dx < 0)
		dx = (s16)(-dx);
	if(dx <= delta)
		return 0;
	*last = cur;
	return 1;
}

/* 平台 value 型温度：整数℃ ×10（支持负温） */
static u32 TempReportX10(s16 t)
{
	return (u32)((s32)t * 10);
}

u8 WifiDp_WireModeToApp(u8 wire_mode)
{
	switch(wire_mode)
	{
		case 0x01: return DP_MODE_COOLING;
		case 0x02: return DP_MODE_HEATING;
		case 0x08: return DP_MODE_WATER;
		case 0x09: return DP_MODE_COOLING_WATER;
		case 0x0A: return DP_MODE_HEATING_WATER;
		default:   return DP_MODE_HEATING;
	}
}

u8 WifiDp_AppModeToWire(u8 app_mode)
{
	switch(app_mode)
	{
		case DP_MODE_COOLING: return 0x01;
		case DP_MODE_HEATING: return 0x02;
		case DP_MODE_WATER: return 0x08;
		case DP_MODE_COOLING_WATER: return 0x09;
		case DP_MODE_HEATING_WATER: return 0x0A;
		default: return 0x02;
	}
}

static u8 StatusFromRun(u8 power, u8 run_mode, u8 want_mask)
{
	if(!power)
		return DP_ST_OFF;
	if(run_mode & want_mask)
		return DP_ST_RUN;
	return DP_ST_STANDBY;
}

void WifiDp_SyncFromDevice(void)
{
	u8 power;
	u8 run;
	u8 mode_set;

	power = (WireReceivedData1.WireReceive1.PowerOnFunctions & Bit0) ? 1 : 0;
	if(!power && (WireSendDATA1.WireSend1.PowerOn & Bit0))
		power = 1;
	WifiDpCache.switch_on = power;

	mode_set = WireSendDATA1.WireSend1.SetMode;
	if(mode_set == 0)
		mode_set = WireReceivedData1.WireReceive1.ModeSet;
	WifiDpCache.mode = WifiDp_WireModeToApp(mode_set);

	WifiDpCache.unit = (VpR(VP_UNIT) == 2) ? DP_UNIT_F : DP_UNIT_C;
	WifiDpCache.around_temp = TempAntiCor(WireReceivedData1.WireReceive1.T4Temp);
	/* 2018/201A/201C 已是 0.1℃（×10），上报原值即可 */
	WifiDpCache.water_cur = (s16)VpR(VP_HOME_DHW_TEMP);
	WifiDpCache.first_cur = (s16)VpR(VP_HOME_Z1_TEMP);
	WifiDpCache.second_cur = (s16)VpR(VP_HOME_Z2_TEMP);
	WifiDpCache.water_set = VpR(VP_SET_DHW);
	WifiDpCache.first_set = VpR(VP_ZONE1_MODE) ? VpR(VP_SET_ZONE1) : VpR(VP_SET_ZONE1_HEAT);
	WifiDpCache.second_set = VpR(VP_SET_ZONE2);
	WifiDpCache.eco = VpR(VP_ECO_SW) ? 1 : 0;
	WifiDpCache.leave = VpR(VP_AWAY_SW) ? 1 : 0;
	WifiDpCache.failure = WireReceivedData1.WireReceive1.ErrorCode;
	VpW(VP_FAULT_CODE, WifiDpCache.failure ? (u16)(200 + WifiDpCache.failure) : 0);
	VpW(VP_FAULT_CODE_OLD, WifiDpCache.failure);

	run = WireReceivedData1.WireReceive1.ModeRun;
	WifiDpCache.water_status = StatusFromRun(power, run, 0x08);
	WifiDpCache.first_status = StatusFromRun(power, run, 0x03);
	WifiDpCache.second_status = StatusFromRun(power, run, 0x03);
	/* 一区跟主机冷/热；二区仅制热，固定报制热 */
	WifiDpCache.first_mode = (mode_set == 0x01 || mode_set == 0x09) ? DP_ZONE_COOL : DP_ZONE_HEAT;
	WifiDpCache.second_mode = DP_ZONE_HEAT;
}

/* force=1：全量同步必发；0：影子相同则跳过 */
static void WifiDp_EmitSlot(u8 slot, u8 force)
{
	switch(slot)
	{
	case SLOT_SW:
		if(!force && s_sh_sw == WifiDpCache.switch_on)
			return;
		s_sh_sw = WifiDpCache.switch_on;
		mcu_dp_bool_update(DPID_SWITCH, WifiDpCache.switch_on);
		break;
	case SLOT_MODE:
		if(!force && s_sh_mode == WifiDpCache.mode)
			return;
		s_sh_mode = WifiDpCache.mode;
		mcu_dp_enum_update(DPID_MODE, WifiDpCache.mode);
		break;
	case SLOT_UNIT:
		if(!force && s_sh_unit == WifiDpCache.unit)
			return;
		s_sh_unit = WifiDpCache.unit;
		mcu_dp_enum_update(DPID_TEMP_UNIT_CONVERT, WifiDpCache.unit);
		break;
	case SLOT_AROUND:
		if(!force && !TempDeltaExceed(WifiDpCache.around_temp, &s_last_around, WIFI_DP_AROUND_DELTA_C))
			return;
		if(force)
			s_last_around = WifiDpCache.around_temp;
		mcu_dp_value_update(DPID_AROUND_TEMP, TempReportX10(WifiDpCache.around_temp));
		break;
	case SLOT_WATER_CUR:
		if(!force && !TempDeltaOk(WifiDpCache.water_cur, &s_last_wcur, WIFI_DP_TEMP_DELTA_C10))
			return;
		if(force)
			s_last_wcur = WifiDpCache.water_cur;
		/* VP 已是 ℃×10，直接上报 */
		mcu_dp_value_update(DPID_WATER_CURRENT_TEMP, (u32)(s32)WifiDpCache.water_cur);
		break;
	case SLOT_WATER_SET:
		if(!force && s_sh_wset == WifiDpCache.water_set)
			return;
		s_sh_wset = WifiDpCache.water_set;
		mcu_dp_value_update(DPID_WATER_TEMP_SET, WifiDpCache.water_set);
		break;
	case SLOT_FIRST_CUR:
		if(!force && !TempDeltaOk(WifiDpCache.first_cur, &s_last_fcur, WIFI_DP_TEMP_DELTA_C10))
			return;
		if(force)
			s_last_fcur = WifiDpCache.first_cur;
		mcu_dp_value_update(DPID_FIRST_CURRENT_TEMP, (u32)(s32)WifiDpCache.first_cur);
		break;
	case SLOT_FIRST_SET:
		if(!force && s_sh_fset == WifiDpCache.first_set)
			return;
		s_sh_fset = WifiDpCache.first_set;
		mcu_dp_value_update(DPID_FIRST_TEMP_SET, WifiDpCache.first_set);
		break;
	case SLOT_SECOND_CUR:
		if(!force && !TempDeltaOk(WifiDpCache.second_cur, &s_last_scur, WIFI_DP_TEMP_DELTA_C10))
			return;
		if(force)
			s_last_scur = WifiDpCache.second_cur;
		mcu_dp_value_update(DPID_SECOND_CURRENT_TEMP, (u32)(s32)WifiDpCache.second_cur);
		break;
	case SLOT_SECOND_SET:
		if(!force && s_sh_sset == WifiDpCache.second_set)
			return;
		s_sh_sset = WifiDpCache.second_set;
		mcu_dp_value_update(DPID_SECOND_TEMP_SET, WifiDpCache.second_set);
		break;
	case SLOT_ECO:
		if(!force && s_sh_eco == WifiDpCache.eco)
			return;
		s_sh_eco = WifiDpCache.eco;
		mcu_dp_bool_update(DPID_ECO_MODE, WifiDpCache.eco);
		break;
	case SLOT_LEAVE:
		if(!force && s_sh_leave == WifiDpCache.leave)
			return;
		s_sh_leave = WifiDpCache.leave;
		mcu_dp_bool_update(DPID_LEAVE_MODE, WifiDpCache.leave);
		break;
	case SLOT_FAILURE:
		if(!force && s_sh_fail == WifiDpCache.failure)
			return;
		s_sh_fail = WifiDpCache.failure;
		mcu_dp_value_update(DPID_DEVICE_FAILURE, WifiDpCache.failure);
		break;
	case SLOT_WATER_TIMER:
		WifiDp_PackTimersFromUi();
		mcu_dp_raw_update(DPID_WATER_TIMER, WifiDpCache.water_timer, DP_WATER_TIMER_LEN);
		break;
	case SLOT_MUTE:
		WifiDp_PackTimersFromUi();
		mcu_dp_raw_update(DPID_MUTE_MODE, WifiDpCache.mute_raw, DP_MUTE_RAW_LEN);
		break;
	case SLOT_STER:
		WifiDp_PackTimersFromUi();
		mcu_dp_raw_update(DPID_STERILIZATION_TIMER, WifiDpCache.ster_timer, DP_STER_TIMER_LEN);
		break;
	case SLOT_WATER_ST:
		if(!force && s_sh_wst == WifiDpCache.water_status)
			return;
		s_sh_wst = WifiDpCache.water_status;
		mcu_dp_enum_update(DPID_WATER_STATUS, WifiDpCache.water_status);
		break;
	case SLOT_FIRST_ST:
		if(!force && s_sh_fst == WifiDpCache.first_status)
			return;
		s_sh_fst = WifiDpCache.first_status;
		mcu_dp_enum_update(DPID_FIRST_STATUS, WifiDpCache.first_status);
		break;
	case SLOT_FIRST_MD:
		if(!force && s_sh_fmd == WifiDpCache.first_mode)
			return;
		s_sh_fmd = WifiDpCache.first_mode;
		mcu_dp_enum_update(DPID_FIRST_MODE, WifiDpCache.first_mode);
		break;
	case SLOT_SECOND_ST:
		if(!force && s_sh_sst == WifiDpCache.second_status)
			return;
		s_sh_sst = WifiDpCache.second_status;
		mcu_dp_enum_update(DPID_SECOND_STATUS, WifiDpCache.second_status);
		break;
	case SLOT_SECOND_MD:
	default:
		if(!force && s_sh_smd == WifiDpCache.second_mode)
			return;
		s_sh_smd = WifiDpCache.second_mode;
		mcu_dp_enum_update(DPID_SECOND_MODE, WifiDpCache.second_mode);
		break;
	}
}

static u8 SlotFlag(u8 slot)
{
	switch(slot)
	{
	case SLOT_SW: return WifiDpFlag.sw;
	case SLOT_MODE: return WifiDpFlag.mode;
	case SLOT_UNIT: return WifiDpFlag.unit;
	case SLOT_AROUND: return WifiDpFlag.around;
	case SLOT_WATER_CUR: return WifiDpFlag.water_cur;
	case SLOT_WATER_SET: return WifiDpFlag.water_set;
	case SLOT_FIRST_CUR: return WifiDpFlag.first_cur;
	case SLOT_FIRST_SET: return WifiDpFlag.first_set;
	case SLOT_SECOND_CUR: return WifiDpFlag.second_cur;
	case SLOT_SECOND_SET: return WifiDpFlag.second_set;
	case SLOT_ECO: return WifiDpFlag.eco;
	case SLOT_LEAVE: return WifiDpFlag.leave;
	case SLOT_FAILURE: return WifiDpFlag.failure;
	case SLOT_WATER_TIMER: return WifiDpFlag.water_timer;
	case SLOT_MUTE: return WifiDpFlag.mute;
	case SLOT_STER: return WifiDpFlag.ster_timer;
	case SLOT_WATER_ST: return WifiDpFlag.water_status;
	case SLOT_FIRST_ST: return WifiDpFlag.first_status;
	case SLOT_FIRST_MD: return WifiDpFlag.first_mode;
	case SLOT_SECOND_ST: return WifiDpFlag.second_status;
	case SLOT_SECOND_MD: return WifiDpFlag.second_mode;
	default: return 0;
	}
}

static void SlotFlagClear(u8 slot)
{
	switch(slot)
	{
	case SLOT_SW: WifiDpFlag.sw = 0; break;
	case SLOT_MODE: WifiDpFlag.mode = 0; break;
	case SLOT_UNIT: WifiDpFlag.unit = 0; break;
	case SLOT_AROUND: WifiDpFlag.around = 0; break;
	case SLOT_WATER_CUR: WifiDpFlag.water_cur = 0; break;
	case SLOT_WATER_SET: WifiDpFlag.water_set = 0; break;
	case SLOT_FIRST_CUR: WifiDpFlag.first_cur = 0; break;
	case SLOT_FIRST_SET: WifiDpFlag.first_set = 0; break;
	case SLOT_SECOND_CUR: WifiDpFlag.second_cur = 0; break;
	case SLOT_SECOND_SET: WifiDpFlag.second_set = 0; break;
	case SLOT_ECO: WifiDpFlag.eco = 0; break;
	case SLOT_LEAVE: WifiDpFlag.leave = 0; break;
	case SLOT_FAILURE: WifiDpFlag.failure = 0; break;
	case SLOT_WATER_TIMER: WifiDpFlag.water_timer = 0; break;
	case SLOT_MUTE: WifiDpFlag.mute = 0; break;
	case SLOT_STER: WifiDpFlag.ster_timer = 0; break;
	case SLOT_WATER_ST: WifiDpFlag.water_status = 0; break;
	case SLOT_FIRST_ST: WifiDpFlag.first_status = 0; break;
	case SLOT_FIRST_MD: WifiDpFlag.first_mode = 0; break;
	case SLOT_SECOND_ST: WifiDpFlag.second_status = 0; break;
	case SLOT_SECOND_MD: WifiDpFlag.second_mode = 0; break;
	default: break;
	}
}

void WifiDp_MarkAll(void)
{
	s_full_busy = 1;
	s_full_idx = 0;
	s_step_div = WIFI_DP_STEP_DIV;
	WifiDpFlag.all = 1;
}

void WifiDp_NoteAppCmd(void)
{
	/* 刷新静默窗；连续下发只拉长窗口，不叠加重活 */
	s_app_quiet = WIFI_DP_APP_QUIET_TICKS;
	/* 下发期推迟 Flash，合并多次 Ready_To_Save */
	if(Save_Flash_Flag)
		Flash_Save_Count = 0;
}

u8 WifiDp_AppBusy(void)
{
	return s_app_quiet ? 1 : 0;
}

/* 静默结束：先翻页（ShowFile 会盖 SP），再补动图/定时 UI / 延后全量 */
static void WifiDp_FlushPending(void)
{
	u16 page;
	u8 need_anim_after_page = 0;

	if(s_pend_timer_ui)
	{
		Control_RefreshTimerUiFromApp();
		s_pend_timer_ui = 0;
	}

	if(s_pend_page != WIFI_DP_PEND_PAGE_NONE)
	{
		page = GetPageID();
		if(page == PAGE_HOME_C || page == PAGE_HOME_F || page == PAGE_MENU)
		{
			Page_Change_Handler((u8)s_pend_page);
			need_anim_after_page = 1;	/* 翻页后必须重装起止 */
		}
		s_pend_page = WIFI_DP_PEND_PAGE_NONE;
	}

	/* 动图：开关/模式已在下发里立即刷；仅翻页后补一次，避免 SP 被盖回制热9 */
	if(s_pend_anim == 1)
		HomeAnim_SyncPowered(s_pend_anim_mode);
	else if(s_pend_anim == 2)
		HomeAnim_StopAll();
	else if(need_anim_after_page)
	{
		if(VpR(VP_POWER_BTN) && (WireSendDATA1.WireSend1.PowerOn & Bit0))
			HomeAnim_SyncPowered(WireSendDATA1.WireSend1.SetMode);
		else
			HomeAnim_StopAll();
	}
	s_pend_anim = 0;

	if(s_full_deferred)
	{
		s_full_deferred = 0;
		WifiDp_MarkAll();
	}
}

void WifiDp_ReportAll(void)
{
	/* all_data_update：静默中延后，避免与下发 ACK 抢 UART */
	if(s_app_quiet)
	{
		s_full_deferred = 1;
		return;
	}
	WifiDp_MarkAll();
}

void WifiDp_Init(void)
{
	u8 i;

	for(i = 0; i < sizeof(WIFI_DP_CACHE); i++)
		*((u8 *)&WifiDpCache + i) = 0;
	for(i = 0; i < sizeof(WIFI_DP_FLAG); i++)
		*((u8 *)&WifiDpFlag + i) = 0;

	WifiDpCache.unit = DP_UNIT_C;
	WifiDpCache.mode = DP_MODE_HEATING;
	WifiDpCache.water_status = DP_ST_OFF;
	WifiDpCache.first_status = DP_ST_OFF;
	WifiDpCache.second_status = DP_ST_OFF;
	WifiDpCache.water_timer_len = DP_WATER_TIMER_LEN;
	WifiDpCache.mute_raw_len = DP_MUTE_RAW_LEN;
	WifiDpCache.ster_timer_len = DP_STER_TIMER_LEN;
	s_step_div = 0;
	s_full_idx = 0;
	s_full_busy = 0;
	s_app_quiet = 0;
	s_full_deferred = 0;
	s_pend_page = WIFI_DP_PEND_PAGE_NONE;
	s_pend_anim = 0;
	s_pend_anim_mode = 0;
	s_pend_timer_ui = 0;
	s_last_around = s_last_wcur = s_last_fcur = s_last_scur = (s16)0x8000;
	s_sh_sw = s_sh_mode = s_sh_unit = s_sh_eco = s_sh_leave = 0xFF;
	s_sh_fail = s_sh_wset = s_sh_fset = s_sh_sset = 0xFFFF;
	s_sh_wst = s_sh_fst = s_sh_fmd = s_sh_sst = s_sh_smd = 0xFF;
	WifiDp_SyncFromDevice();
	/* 等模组 all_data_update，不在 Init 里狂发 */
}

void WifiDp_Service(void)
{
	u8 slot;

	/* 每 10ms：静默倒计时；期内不主动上报，腾 UART 收 App 下发 */
	if(s_app_quiet)
	{
		s_app_quiet--;
		if(s_app_quiet == 0)
			WifiDp_FlushPending();
		return;
	}

	s_step_div++;
	if(s_step_div < WIFI_DP_STEP_DIV)
		return;
	s_step_div = 0;

	/* 全量：每步进强制发 1 个产品表 DP */
	if(s_full_busy || WifiDpFlag.all)
	{
		WifiDp_SyncFromDevice();
		WifiDp_EmitSlot(s_full_idx, 1);
		s_full_idx++;
		if(s_full_idx >= WIFI_DP_SLOT_MAX)
		{
			s_full_idx = 0;
			s_full_busy = 0;
			WifiDpFlag.all = 0;
		}
		return;
	}

	for(slot = 0; slot < WIFI_DP_SLOT_MAX; slot++)
	{
		if(!SlotFlag(slot))
			continue;
		SlotFlagClear(slot);
		WifiDp_SyncFromDevice();
		WifiDp_EmitSlot(slot, 0);
		return;	/* 本拍只发一条 */
	}
}
void WifiDp_SetSwitch(u8 on)
{
	u8 mode;

	if(on)
	{
		mode = WireSendDATA1.WireSend1.SetMode;
		if(mode == 0)
			mode = Control_RecallSetMode();
		if(mode == 0)
			mode = 0x02;
		WireSendDATA1.WireSend1.SetMode = mode;
		Control_RememberSetMode(mode);
		Wire_ModeHold();
		Wire_PowerCmd(1);
		VpW(VP_POWER_BTN, 1);
		VpW(VP_SET_MODE, Mode_WireToHome(mode));
		VpW(VP_RUN_MODE, Mode_WireToHome(mode));
		VpW(VP_MODE_SEL, Mode_WireToSel(mode));
		VpW(VP_ZONE1_MODE, (mode == 0x01 || mode == 0x09) ? 1 : 0);
		/*
		 * 效仿七寸屏1：App 下发静默期内不立刻 FillSp（重），只记待刷；
		 * 屏上切模式走 Control 直调 SyncPowered，不受影响。
		 */
		if(s_app_quiet)
		{
			s_pend_anim = 1;
			s_pend_anim_mode = mode;
		}
		else
		{
			HomeAnim_SyncPowered(mode);
			s_pend_anim = 0;
		}
	}
	else
	{
		Control_RememberSetMode(WireSendDATA1.WireSend1.SetMode);
		Wire_PowerCmd(0);
		if(s_app_quiet)
			s_pend_anim = 2;
		else
		{
			HomeAnim_StopAll();
			s_pend_anim = 0;
		}
	}
	WifiDpCache.switch_on = on ? 1 : 0;
	WifiDpFlag.sw = 1;
	WifiDpFlag.water_status = 1;
	WifiDpFlag.first_status = 1;
	WifiDpFlag.second_status = 1;
}

void WifiDp_SetMode(u8 app_mode)
{
	u8 w = WifiDp_AppModeToWire(app_mode);

	WireSendDATA1.WireSend1.SetMode = w;
	VpW(VP_SET_MODE, Mode_WireToHome(w));
	VpW(VP_RUN_MODE, Mode_WireToHome(w));
	VpW(VP_MODE_SEL, Mode_WireToSel(w));
	VpW(VP_ZONE1_MODE, ((w == 0x01) || (w == 0x09)) ? 1 : 0);
	Control_ApplyAppModeUi();
	Control_RememberSetMode(w);
	Wire_ModeHold();
	/* App 快按：动图延到静默结束；屏触控不走本函数 */
	if(VpR(VP_POWER_BTN) && (WireSendDATA1.WireSend1.PowerOn & Bit0))
	{
		if(s_app_quiet)
		{
			s_pend_anim = 1;
			s_pend_anim_mode = w;
		}
		else
		{
			HomeAnim_SyncPowered(w);
			s_pend_anim = 0;
		}
	}
	else if(s_app_quiet)
		s_pend_anim = 2;
	else
	{
		HomeAnim_StopAll();
		s_pend_anim = 0;
	}
	Wire_MarkPageChanged(1);
	WifiDpCache.mode = app_mode;
	WifiDpCache.first_mode = ((w == 0x01) || (w == 0x09)) ? DP_ZONE_COOL : DP_ZONE_HEAT;
	WifiDpCache.second_mode = DP_ZONE_HEAT;	/* 二区模式只上报制热 */
	WifiDpFlag.first_mode = 1;
	WifiDpFlag.second_mode = 1;
}

void WifiDp_SetUnit(u8 unit)
{
	u16 v = (unit == DP_UNIT_F) ? 2 : 1;

	Control_SetUnitLast(v);
	WifiDpCache.unit = (unit == DP_UNIT_F) ? DP_UNIT_F : DP_UNIT_C;
	WifiDpFlag.unit = 1;
	Ready_To_Save();
	/* Page_Change_Handler 内 delay_ms 阻塞：延后到静默结束 */
	s_pend_page = (unit == DP_UNIT_F) ? PAGE_HOME_F : PAGE_HOME_C;
}

void WifiDp_SetWaterTemp(u16 t)
{
	if(t < 40) t = 40;
	if(t > 75) t = 75;
	VpW(VP_SET_DHW, t);
	WireSendDATA1.WireSend1.SetDHWTemp = TempCorrect2((s16)t);
	Wire_MarkPageChanged(1);
	WifiDpCache.water_set = t;
	WifiDpFlag.water_set = 1;
	Ready_To_Save();
}

void WifiDp_SetFirstTemp(u16 t)
{
	if(t < 5) t = 5;
	if(t > 75) t = 75;
	if(VpR(VP_ZONE1_MODE))
		VpW(VP_SET_ZONE1, t);
	else
		VpW(VP_SET_ZONE1_HEAT, t);
	VpW(VP_HOME_SET_Z1, t);
	WireSendDATA1.WireSend1.SetZone1Temp = TempCorrect2((s16)t);
	Wire_MarkPageChanged(1);
	WifiDpCache.first_set = t;
	WifiDpFlag.first_set = 1;
	Ready_To_Save();
}

void WifiDp_SetSecondTemp(u16 t)
{
	if(t < 25) t = 25;
	if(t > 75) t = 75;
	VpW(VP_SET_ZONE2, t);
	WireSendDATA5.WireSend5.SetZone2Temp = TempCorrect2((s16)t);
	Wire_MarkPageChanged(5);
	WifiDpCache.second_set = t;
	WifiDpFlag.second_set = 1;
	Ready_To_Save();
}

void WifiDp_SetEco(u8 on)
{
	VpW(VP_ECO_SW, on ? 1 : 0);
	VpW(VP_ECO_ICON, on ? 1 : 0);
	if(on)
	{
		VpW(VP_AWAY_SW, 0);
		VpW(VP_AWAY_ICON, 0);
		WifiDpCache.leave = 0;
		WifiDpFlag.leave = 1;
	}
	Wire_MarkPageChanged(1);
	Wire_MarkPageChanged(4);
	WifiDpCache.eco = on ? 1 : 0;
	WifiDpFlag.eco = 1;
	Ready_To_Save();
}

void WifiDp_SetLeave(u8 on)
{
	VpW(VP_AWAY_SW, on ? 1 : 0);
	VpW(VP_AWAY_ICON, on ? 1 : 0);
	if(on)
	{
		VpW(VP_ECO_SW, 0);
		VpW(VP_ECO_ICON, 0);
		WifiDpCache.eco = 0;
		WifiDpFlag.eco = 1;
	}
	Wire_MarkPageChanged(1);
	Wire_MarkPageChanged(4);
	WifiDpCache.leave = on ? 1 : 0;
	WifiDpFlag.leave = 1;
	Ready_To_Save();
}

static u8 ClampHour(u8 h)
{
	return (h > 23) ? 23 : h;
}

static u8 ClampMin(u8 m)
{
	return (m > 59) ? 59 : m;
}

static void RepeatDpToVp(u8 bits, u16 vp_base)
{
	u8 i;

	for(i = 0; i < 7; i++)
		VpW((u16)(vp_base + i), (bits & (u8)(1u << i)) ? 1 : 0);
}

static u8 RepeatVpToDp(u16 vp_base)
{
	u8 bits = 0;
	u8 i;

	for(i = 0; i < 7; i++)
	{
		if(VpR((u16)(vp_base + i)))
			bits |= (u8)(1u << i);
	}
	return bits;
}

static u8 RepeatDpToWire(u8 dp)
{
	u8 w = 0;

	if(dp & 0x01) w |= Bit1;
	if(dp & 0x02) w |= Bit2;
	if(dp & 0x04) w |= Bit3;
	if(dp & 0x08) w |= Bit4;
	if(dp & 0x10) w |= Bit5;
	if(dp & 0x20) w |= Bit6;
	if(dp & 0x40) w |= Bit0;
	return w;
}

void WifiDp_PackTimersFromUi(void)
{
	u8 en;

	en = VpR(VP_DHW_TIMER_EN) ? 1 : 0;
	WifiDpCache.water_timer[0] = en;
	WifiDpCache.water_timer[1] = (u8)VpR(VP_DHW_ON_H);
	WifiDpCache.water_timer[2] = (u8)VpR(VP_DHW_ON_M);
	WifiDpCache.water_timer[3] = (u8)VpR(VP_DHW_OFF_H);
	WifiDpCache.water_timer[4] = (u8)VpR(VP_DHW_OFF_M);
	WifiDpCache.water_timer[5] = RepeatVpToDp(VP_DHW_REP0);
	WifiDpCache.water_timer[6] = (u8)VpR(VP_DHW_TGT_C);
	WifiDpCache.water_timer_len = DP_WATER_TIMER_LEN;

	en = (VpR(VP_MUTE_SW) || VpR(VP_MUTE_SW2)) ? 1 : 0;
	WifiDpCache.mute_raw[0] = en;
	WifiDpCache.mute_raw[1] = (u8)VpR(VP_MUTE_ON_H);
	WifiDpCache.mute_raw[2] = (u8)VpR(VP_MUTE_ON_M);
	WifiDpCache.mute_raw[3] = (u8)VpR(VP_MUTE_OFF_H);
	WifiDpCache.mute_raw[4] = (u8)VpR(VP_MUTE_OFF_M);
	WifiDpCache.mute_raw_len = DP_MUTE_RAW_LEN;

	en = VpR(VP_STER_TIMER_EN) ? 1 : 0;
	WifiDpCache.ster_timer[0] = en;
	WifiDpCache.ster_timer[1] = (u8)VpR(VP_STER_ON_H);
	WifiDpCache.ster_timer[2] = (u8)VpR(VP_STER_ON_M);
	WifiDpCache.ster_timer[3] = RepeatVpToDp(VP_STER_REP0);
	WifiDpCache.ster_timer[4] = (u8)VpR(VP_STER_TGT_C);
	WifiDpCache.ster_timer_len = DP_STER_TIMER_LEN;
}

void WifiDp_SetWaterTimerRaw(const u8 *v, u16 len)
{
	u8 i;
	u8 en, rep;
	u16 tgt;

	if(v == 0 || len < DP_WATER_TIMER_LEN)
		return;

	for(i = 0; i < DP_WATER_TIMER_LEN; i++)
		WifiDpCache.water_timer[i] = v[i];
	WifiDpCache.water_timer_len = DP_WATER_TIMER_LEN;

	en = v[0] ? 1 : 0;
	VpW(VP_DHW_TIMER_EN, en);
	VpW(VP_DHW_ON_H, ClampHour(v[1]));
	VpW(VP_DHW_ON_M, ClampMin(v[2]));
	VpW(VP_DHW_OFF_H, ClampHour(v[3]));
	VpW(VP_DHW_OFF_M, ClampMin(v[4]));
	rep = v[5];
	RepeatDpToVp(rep, VP_DHW_REP0);
	RepeatDpToVp(rep, VP_DHW_WEEK0);

	tgt = v[6];
	if(tgt < 40) tgt = 40;
	if(tgt > 75) tgt = 75;
	VpW(VP_DHW_TGT_C, tgt);

	WireSendDATA3.WireSend3.DHWWeek = RepeatDpToWire(rep);
	WireSendDATA3.WireSend3.DHWOnHour = ClampHour(v[1]);
	WireSendDATA3.WireSend3.DHWOnMin = ClampMin(v[2]);
	WireSendDATA3.WireSend3.DHWOffHour = ClampHour(v[3]);
	WireSendDATA3.WireSend3.DHWOffMin = ClampMin(v[4]);
	s_pend_timer_ui = 1;	/* 大量 VP 镜像延后 */
	Wire_MarkPageChanged(3);
	Ready_To_Save();
}

void WifiDp_SetMuteRaw(const u8 *v, u16 len)
{
	u8 i;
	u8 en;

	if(v == 0 || len < DP_MUTE_RAW_LEN)
		return;

	for(i = 0; i < DP_MUTE_RAW_LEN; i++)
		WifiDpCache.mute_raw[i] = v[i];
	WifiDpCache.mute_raw_len = DP_MUTE_RAW_LEN;

	en = v[0] ? 1 : 0;
	VpW(VP_MUTE_SW, en);
	VpW(VP_MUTE_SW2, en);
	VpW(VP_MUTE_ON_H, ClampHour(v[1]));
	VpW(VP_MUTE_ON_M, ClampMin(v[2]));
	VpW(VP_MUTE_OFF_H, ClampHour(v[3]));
	VpW(VP_MUTE_OFF_M, ClampMin(v[4]));

	if(en)
	{
		WireSendDATA3.WireSend3.MuteOnHour = ClampHour(v[1]);
		WireSendDATA3.WireSend3.MuteOnMin = ClampMin(v[2]);
		WireSendDATA3.WireSend3.MuteOffHour = ClampHour(v[3]);
		WireSendDATA3.WireSend3.MuteOffMin = ClampMin(v[4]);
	}
	else
	{
		WireSendDATA3.WireSend3.MuteOnHour = 0xFF;
		WireSendDATA3.WireSend3.MuteOnMin = 0;
		WireSendDATA3.WireSend3.MuteOffHour = 0;
		WireSendDATA3.WireSend3.MuteOffMin = 0;
	}
	s_pend_timer_ui = 1;
	Wire_MarkPageChanged(3);
	Ready_To_Save();
}

void WifiDp_SetSterTimerRaw(const u8 *v, u16 len)
{
	u8 i;
	u8 en, rep;
	u16 tgt;

	if(v == 0 || len < DP_STER_TIMER_LEN)
		return;

	for(i = 0; i < DP_STER_TIMER_LEN; i++)
		WifiDpCache.ster_timer[i] = v[i];
	WifiDpCache.ster_timer_len = DP_STER_TIMER_LEN;

	en = v[0] ? 1 : 0;
	VpW(VP_STER_TIMER_EN, en);
	VpW(VP_STER_ON_H, ClampHour(v[1]));
	VpW(VP_STER_ON_M, ClampMin(v[2]));
	rep = v[3];
	RepeatDpToVp(rep, VP_STER_REP0);
	RepeatDpToVp(rep, VP_STER_WEEK0);

	tgt = v[4];
	if(tgt < 60) tgt = 60;
	if(tgt > 75) tgt = 75;
	VpW(VP_STER_TGT_C, tgt);
	VpW(VP_STER_SET_TEMP, tgt);

	WireSendDATA3.WireSend3.SterWeek = RepeatDpToWire(rep);
	WireSendDATA3.WireSend3.SterOnHour = ClampHour(v[1]);
	WireSendDATA3.WireSend3.SterOnMin = ClampMin(v[2]);
	WireSendDATA3.WireSend3.SterT9 = TempCorrect2((s16)tgt);
	s_pend_timer_ui = 1;
	Wire_MarkPageChanged(3);
	Ready_To_Save();
}
