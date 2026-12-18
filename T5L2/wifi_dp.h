#ifndef __WIFI_DP_H__
#define __WIFI_DP_H__

#include "sys.h"

/*
 * 采暖热泵 DP（vlc6nh1duywsucao / mcu_sdk/protocol.h）
 * 1开关 2模式 24温标 36环境 101~108热水/温区/经济离家
 * 109故障 110热水定时RAW 111静音RAW 112杀菌RAW
 * 114~118 热水/一区/二区 状态与模式
 * 勿与七寸屏1同号异名（除霜/历史故障/内外机定时）混淆。
 */

/* APP 模式枚举（DPID_MODE） */
#define DP_MODE_COOLING			0
#define DP_MODE_HEATING			1
#define DP_MODE_WATER			2
#define DP_MODE_COOLING_WATER	3
#define DP_MODE_HEATING_WATER	4

/* 温标（DPID_TEMP_UNIT_CONVERT） */
#define DP_UNIT_C				0
#define DP_UNIT_F				1

/* 状态（water/first/second_status） */
#define DP_ST_RUN				0
#define DP_ST_STANDBY			1
#define DP_ST_OFF				2

/* 温区模式：一区冷/热随主机；二区仅制热（DP118 固定报制热） */
#define DP_ZONE_COOL			0
#define DP_ZONE_HEAT			1

/* RAW 定时固定长度 */
#define WIFI_DP_RAW_MAX			32
#define DP_WATER_TIMER_LEN		7	/* dp110 */
#define DP_MUTE_RAW_LEN			5	/* dp111 */
#define DP_STER_TIMER_LEN		5	/* dp112 */

/*
 * dp110 生活热水定时 7B: en, onH, onM, offH, offM, repeat, temp
 * dp111 静音模式     5B: en, onH, onM, offH, offM
 * dp112 杀菌定时     5B: en, onH, onM, repeat, temp（仅开始时间，无结束时分）
 * repeat: 0=一次；bit0一 … bit5六 bit6日
 * 温度上报：环境=整数℃×10；热水/一区/二区当前=屏 VP(0.1℃，已是×10)原值上报
 * 环境变化超过1℃再报；热水/温区当前变化≥1℃再报
 */

typedef struct
{
	u8 switch_on;
	u8 mode;			/* DP 枚举 */
	u8 unit;			/* 0C 1F */
	s16 around_temp;	/* 环境：整数℃，上报时×10 */
	s16 water_cur;		/* 热水当前：0.1℃（与 2018 同），上报原值 */
	u16 water_set;
	s16 first_cur;		/* 一区当前：0.1℃（201A） */
	u16 first_set;
	s16 second_cur;		/* 二区当前：0.1℃（201C） */
	u16 second_set;
	u8 eco;
	u8 leave;
	u16 failure;		/* 0=无故障 */
	u8 water_status;
	u8 first_status;
	u8 first_mode;
	u8 second_status;
	u8 second_mode;
	u8 water_timer[WIFI_DP_RAW_MAX];
	u8 water_timer_len;
	u8 mute_raw[WIFI_DP_RAW_MAX];
	u8 mute_raw_len;
	u8 ster_timer[WIFI_DP_RAW_MAX];
	u8 ster_timer_len;
} WIFI_DP_CACHE;

/* 分项上报标志：线控/触控变更后置位，WifiDp_Service 清零上报 */
typedef struct
{
	u8 all;
	u8 sw;
	u8 mode;
	u8 unit;
	u8 around;
	u8 water_cur;
	u8 water_set;
	u8 first_cur;
	u8 first_set;
	u8 second_cur;
	u8 second_set;
	u8 eco;
	u8 leave;
	u8 failure;
	u8 water_timer;
	u8 mute;
	u8 ster_timer;
	u8 water_status;
	u8 first_status;
	u8 first_mode;
	u8 second_status;
	u8 second_mode;
} WIFI_DP_FLAG;

extern WIFI_DP_CACHE WifiDpCache;
extern WIFI_DP_FLAG WifiDpFlag;

void WifiDp_Init(void);
void WifiDp_Service(void);			/* ~200ms 步进，每次最多 1 条 DP（同七寸屏1） */
void WifiDp_MarkAll(void);			/* 启动分步全量 */
void WifiDp_SyncFromDevice(void);	/* 从 VP/线控缓存刷新 WifiDpCache */
void WifiDp_ReportAll(void);		/* all_data_update：改分步，不一次打满 */

/* App 下发：短路径 + 静默窗（暂停主动上报，延后翻页/动图/定时 UI） */
void WifiDp_NoteAppCmd(void);		/* 每条下发入口调用，刷新 ~600ms 静默 */
u8 WifiDp_AppBusy(void);			/* 1=静默中，勿写 NOR / 可少做重活 */

/* 线控模式 0x01/02/08/09/0A ↔ APP 枚举 */
u8 WifiDp_WireModeToApp(u8 wire_mode);
u8 WifiDp_AppModeToWire(u8 app_mode);

/* 下发入口（protocol.c 调用） */
void WifiDp_SetSwitch(u8 on);
void WifiDp_SetMode(u8 app_mode);
void WifiDp_SetUnit(u8 unit);
void WifiDp_SetWaterTemp(u16 t);
void WifiDp_SetFirstTemp(u16 t);
void WifiDp_SetSecondTemp(u16 t);
void WifiDp_SetEco(u8 on);
void WifiDp_SetLeave(u8 on);
/* RAW 下发解析 + 上报打包 */
void WifiDp_SetWaterTimerRaw(const u8 *v, u16 len);
void WifiDp_SetMuteRaw(const u8 *v, u16 len);
void WifiDp_SetSterTimerRaw(const u8 *v, u16 len);
void WifiDp_PackTimersFromUi(void);	/* VP → RAW 缓存，供上报 */

#endif
