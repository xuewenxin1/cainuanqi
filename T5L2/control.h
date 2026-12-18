#ifndef __CONTROL_H
#define __CONTROL_H

#include "sys.h"

#define DHW_0F00	0x0F00
#define SCREENSAVETIME	(20*1000)

/*========== 页面（中文；英文界面暂空） ==========*/
#define PAGE_HOME_C			0	/* 摄氏度主页 */
#define PAGE_HOME_F			1	/* 华氏度主页 */
#define PAGE_SET_DHW		2	/* 生活热水温度设定(摄氏) */
#define PAGE_SET_ZONE1		3	/* 第一温区制冷设定(摄氏) */
#define PAGE_SET_ZONE2		4	/* 第二温区温度设定(摄氏) */
#define PAGE_MENU			5	/* 菜单 */
#define PAGE_WIFI_FAIL		7
#define PAGE_WIFI_WAIT		8	/* 重置 WiFi 等待（对齐七寸屏1 等待页） */
#define PAGE_WIFI_OK		9
#define PAGE_STATUS_C		13	/* 状态查询摄氏度 */
#define PAGE_DEFROST_OFF	26
#define PAGE_EH_C			27	/* 摄氏度手动电加热 */
#define PAGE_STER_OFF		28
#define PAGE_DEFROST_ON		29
#define PAGE_STER_ON		30
#define PAGE_STER_ON_F		69	/* 华氏杀菌模式（TouchConfig 20C2） */
#define PAGE_MUTE_TIMER_C	20	/* 摄氏静音定时（TouchConfig） */
#define PAGE_DHW_TIMER_C	21	/* 摄氏生活热水定时：3030~3037 */
#define PAGE_STER_TIMER_C	22	/* 摄氏杀菌定时：3038~303F */
#define PAGE_SETTING_C		31	/* 定时/静音等保存取消返回(摄氏) */
#define PAGE_MODE_SEL_UI	50	/* 模式选择页：230A/230B */
#define PAGE_HIST_FAULT		32	/* 历史故障 */
#define PAGE_PARAM_C		33	/* 参数设置(摄氏) */
#define PAGE_DI1_CFG		36	/* DI1 配置页(摄氏) */
#define PAGE_DI_CFG			37	/* DI2/3/4 或 DO1/2 */
#define PAGE_DO3_CFG		38	/* DO3 配置页 */
#define PAGE_DI1_CFG_F		61	/* DI1 配置页(华氏) */
#define PAGE_DHW_TIMER_F	51	/* 华氏度生活热水定时 */
#define PAGE_STER_TIMER_F	52	/* 华氏度杀菌定时 */
#define PAGE_EH_F			53	/* 华氏度手动电加热 */
#define PAGE_STATUS_F		54	/* 华氏度状态查询 */
#define PAGE_PARAM_F		58	/* 参数设置(华氏) */
#define PAGE_SETTING_F		65	/* 定时/静音等保存取消返回(华氏) */
#define PAGE_SET_DHW_F		66	/* 生活热水温度设定(华氏) */
#define PAGE_SET_ZONE1_F	67	/* 第一温区制冷设定(华氏) */
#define PAGE_SET_ZONE2_F	68	/* 第二温区温度设定(华氏) */
#define PAGE_LOCK_C			70	/* 童锁页(摄氏) */
#define PAGE_LOCK_F			71	/* 童锁页(华氏) */
#define PAGE_SET_ZONE1_HEAT_C	72	/* 第一温区制热设定(摄氏) */
#define PAGE_SET_ZONE1_HEAT_F	73	/* 第一温区制热设定(华氏) */

/*========== 主页状态 / 模式图标（开=1 关=0） ==========*/
#define VP_BACK_HOME		0x2003U	/* 返回主页 / 模式选择取消（不保存） */
#define VP_BACK_DI1_CFG		0x2502U	/* 返回 DI1 配置：℃→36  ℉→61 */

/*
 * 主页小图标：2005~200F、2016
 * 2005 WiFi  2006经济  2007离家  2008排气  2009热水定时
 * 200A静音  200B防冻  200C水箱电辅热  200D主水路电辅热
 * 200E外部热源  200F除霜  2016杀菌
 */
#define VP_ICO_WIFI			0x2005U
#define VP_ECO_ICON			0x2006U	/* 经济模式 */
#define VP_AWAY_ICON		0x2007U	/* 离家模式 */
#define VP_PURGE_ICON		0x2008U	/* 排气 */
#define VP_ICO_DHW_TIMER	0x2009U	/* 生活热水定时 */
#define VP_ICO_MUTE			0x200AU	/* 静音 */
#define VP_ICO_ANTIFREEZE	0x200BU	/* 防冻 */
#define VP_ICO_TANK_EH		0x200CU	/* 水箱电辅热 */
#define VP_ICO_MAIN_EH		0x200DU	/* 主水路电辅热 */
#define VP_ICO_EXHEAT		0x200EU	/* 外部热源 */
#define VP_ICO_DEFROST		0x200FU	/* 除霜 */
#define VP_ICO_STER			0x2016U	/* 杀菌 */

#define VP_HOME_ICON1		VP_ICO_WIFI
#define VP_HOME_ICON12		VP_ICO_STER

/* 主页时间显示 年/月/日/时/分 */
#define VP_DISP_YEAR		0x2010U
#define VP_DISP_MONTH		0x2011U
#define VP_DISP_DAY			0x2012U
#define VP_DISP_HOUR		0x2013U
#define VP_DISP_MIN			0x2014U

#define VP_POWER_BTN_OLD	0x2015U	/* 旧开关机，兼容 */
#define VP_FAULT_CODE_OLD	0x2017U	/* 旧故障码 */
#define VP_HOME_AMB_TEMP_OLD	0x201EU

#define VP_HOME_DHW_TEMP	0x2018U	/* 主页生活热水当前温：0.1℃（屏一位小数） */
#define VP_HOME_Z1_TEMP		0x201AU	/* 主页一区当前温：0.1℃ */
#define VP_HOME_Z2_TEMP		0x201CU	/* 主页二区当前温：0.1℃ */
#define VP_HOME_DHW_TEMP_F	0x2406U	/* 同上 0.1℉ */
#define VP_HOME_Z1_TEMP_F	0x2408U
#define VP_HOME_Z2_TEMP_F	0x240AU

#define VP_SET_DHW			0x2020U	/* 生活热水设置温度 */
#define VP_SET_ZONE1		0x2022U	/* 第一温区制冷设定温度(摄氏) */
#define VP_SET_ZONE2		0x2024U	/* 第二温区设置温度 */
#define VP_SET_DHW_F		0x2410U
#define VP_SET_ZONE1_F		0x2412U	/* 第一温区制冷设定温度(华氏) */
#define VP_SET_ZONE2_F		0x2414U
#define VP_SET_ZONE1_HEAT	0x30A2U	/* 第一温区制热设定温度(摄氏)设置页 */
#define VP_SET_ZONE1_HEAT_F	0x30A4U	/* 第一温区制热设定温度(华氏)设置页 */
#define VP_HOME_SET_Z1		0x30A6U	/* 主页第一温区设定温度(摄氏) */
#define VP_HOME_SET_Z1_F	0x30A8U	/* 主页第一温区设定温度(华氏) */

/*
 * 童锁（对齐七寸屏1 的 2030/2031/2032 长按逻辑）：
 *   3060=同步目标/检测（按下写0、松开写1）
 *   3061=按下键  3062=松开键  3063=锁状态图标
 * 本工程 2030/2031/2032 已改作主页设温跳转，勿再当童锁。
 * 2026~2028 旧地址兼容。
 */
#define VP_LOCK0_OLD		0x2026U
#define VP_LOCK1_OLD		0x2027U
#define VP_LOCK2_OLD		0x2028U

#define VP_GOTO_SET_DHW		0x2030U	/* 主页设温：摄氏→2 华氏→66（非童锁） */
#define VP_GOTO_SET_Z1		0x2031U	/* 键0：3052=0制热→72/73；=1制冷→3/67 */
#define VP_GOTO_SET_Z2		0x2032U	/* 摄氏→4 华氏→68 */

#define VP_UNIT				0x2033U	/* 1摄氏度 2华氏度 */
#define VP_LANG				0x2034U	/* 1中文 2英文(暂空) */
#define VP_GOTO_STATUS		0x2035U	/* 状态查询：摄氏→13 华氏→54 */
#define VP_DHW_TIMER_EN		0x2036U	/* 生活热水定时开启 */
#define VP_DHW_TIMER_EN_F	0x2110U
#define VP_STER_TIMER_EN	0x2037U	/* 杀菌模式定时开启 */
#define VP_STER_TIMER_EN_F	0x2114U
#define VP_DHW_SAVE_OK		0x2038U	/* 保存生效→31/65 */
#define VP_STER_SAVE_OK		0x2039U	/* 保存生效→31/65 */

#define VP_DHW_WEEK0		0x2040U	/* 定时热水 星期一~天 */
#define VP_DHW_WEEK6		0x2046U
#define VP_STER_WEEK0		0x2047U	/* 杀菌模式 星期一~天 */
#define VP_STER_WEEK6		0x204DU

#define VP_DHW_SAVE_CANCEL	0x2050U	/* 取消→31/65 */
#define VP_STER_SAVE_CANCEL	0x2051U

#define VP_BRIGHTNESS		0x2060U	/* 屏幕亮度 */

/*
 * 状态查询 35 项：0x2070 ~ 0x20B4，每项 2 字节，步进 +2
 *  VP = 0x2070 + (序号-1)*2
 */
#define VP_STATUS_BASE		0x2070U
#define VP_STATUS_STRIDE	2U
#define VP_STATUS_END		0x20B4U
#define VP_STATUS_F_BASE	0x2170U
#define VP_STATUS_F_END		0x21B4U
/* idx = 序号-1；地址 = BASE + idx*2 */
#define ST_HP			0	/* 1  2070 匹数 */
#define ST_POWER_NEED		1	/* 2  2072 */
#define ST_CAP_DEMAND		2	/* 3  2074 */
#define ST_TARGET_FREQ		3	/* 4  2076 */
#define ST_RUN_FREQ		4	/* 5  2078 */
#define ST_AC_CURR		5	/* 6  207A */
#define ST_AC_VOLT		6	/* 7  207C */
#define ST_T1			7	/* 8  207E */
#define ST_TW2			8	/* 9  2080 */
#define ST_T7			9	/* 10 2082 */
#define ST_T5			10	/* 11 2084 */
#define ST_SUCTION		11	/* 12 2086 */
#define ST_T4			12	/* 13 2088 */
#define ST_T3			13	/* 14 208A */
#define ST_T2B			14	/* 15 208C */
#define ST_TIN			15	/* 16 208E */
#define ST_TOUT			16	/* 17 2090 */
#define ST_IPM			17	/* 18 2092 */
#define ST_T1B			18	/* 19 2094 */
#define ST_PMV			19	/* 20 2096 */
#define ST_FAN_UP		20	/* 21 2098 */
#define ST_FAN_DN		21	/* 22 209A */
#define ST_PUMP_SPD		22	/* 23 209C 变频水泵 */
#define ST_LIM1			23	/* 24 209E 限频原因1 十六进制 */
#define ST_LIM2			24	/* 25 20A0 限频原因2 十六进制 */
#define ST_PWM			25	/* 26 20A2 PWM */
#define ST_IDU_OUT1		26	/* 27 20A4 内机输出1 十六进制 */
#define ST_IDU_OUT2		27	/* 28 20A6 */
#define ST_IDU_OUT3		28	/* 29 20A8 */
#define ST_IDU_IN		29	/* 30 20AA 内机输入 十六进制 */
#define ST_ODU_OUT		30	/* 31 20AC 外机输出 十六进制 */
#define ST_ODU_IN		31	/* 32 20AE 外机输入 十六进制 */
#define ST_IDU_VER		32	/* 33 20B0 */
#define ST_ODU_VER		33	/* 34 20B2 */
#define ST_ODU_EE		34	/* 35 20B4 */

/*========== 设置区 0x3000 ==========*/
/* 时间设置：3000年(字) 3001空 3002月 3003日 3004时 3005分 */
#define VP_TIMESET_YEAR		0x3000U
#define VP_TIMESET_MONTH	0x3002U
#define VP_TIMESET_DAY		0x3003U
#define VP_TIMESET_HOUR		0x3004U
#define VP_TIMESET_MIN		0x3005U
#define VP_TIME_SAVE_OK		0x3006U	/* 可选；主路径为屏写 009C=5AA5 */
#define VP_TIME_SAVE_CANCEL	0x3007U	/* 时间取消→回主页 */

#define VP_MUTE_SW			0x3010U	/* 静音定时开关 */
#define VP_MUTE_SAVE		0x3011U	/* 保存静音定时→31/65 */
#define VP_MUTE_CANCEL		0x3018U	/* 静音定时取消→31/65 */
#define VP_ECO_SW			0x3012U	/* 经济模式开关 */
#define VP_ECO_SAVE			0x3013U
#define VP_AWAY_SW			0x3014U	/* 离家模式开关 */
#define VP_AWAY_SAVE		0x3015U
#define VP_PURGE_SW			0x3016U	/* 手动排气开关 */
#define VP_PURGE_SAVE		0x3017U

#define VP_WIFI_RESET		0x3020U	/* 重置wifi：等待8 → 成功9 / 失败7 */
#define VP_GOTO_TIMER_SET	0x30A0U	/* 定时设置：℃→31 ℉→65 */
/* 30A2/30A4 设置页制热；30A6/30A8 主页一区设定 */

#define VP_MUTE_ON_H		0x3022U
#define VP_MUTE_ON_M		0x3023U
#define VP_MUTE_OFF_H		0x3024U
#define VP_MUTE_OFF_M		0x3025U

#define VP_DHW_TGT_C		0x3026U	/* 生活热水定时目标温度摄氏度 */
#define VP_DHW_TGT_F		0x2112U
#define VP_DHW_ON_H			0x3028U
#define VP_DHW_ON_M			0x3029U
#define VP_DHW_OFF_H		0x302AU
#define VP_DHW_OFF_M		0x302BU

#define VP_DHW_REP0			0x3030U	/* 生活热水重复 星期一~天 */
#define VP_DHW_REP6			0x3036U
#define VP_DHW_REP_ALL		0x3037U	/* 生活热水重复全选 */
#define VP_STER_REP0		0x3038U	/* 杀菌定时重复 星期一~天 */
#define VP_STER_REP6		0x303EU
#define VP_STER_REP_ALL		0x303FU

#define VP_STER_TGT_C		0x3040U
#define VP_STER_TGT_F		0x2116U
#define VP_STER_ON_H		0x3042U	/* 杀菌仅开始时分；3044/3045 已删除 */
#define VP_STER_ON_M		0x3043U

#define VP_TANK_EH_TEMP		0x3046U	/* 水箱电辅热当前水温 */
#define VP_TANK_EH_TEMP_F	0x2118U
#define VP_MAIN_EH_TEMP		0x3047U	/* 主水路电辅热当前水温 */
#define VP_MAIN_EH_TEMP_F	0x211AU
#define VP_TANK_EH_SW		0x3048U
#define VP_TANK_EH_SW_F		0x211CU
#define VP_MAIN_EH_SW		0x3049U
#define VP_MAIN_EH_SW_F		0x211EU
#define VP_STER_CUR_TEMP	0x304AU	/* 手动杀菌当前水温℃ */
#define VP_STER_SET_TEMP	0x304BU	/* 手动杀菌设定水温℃ */
#define VP_STER_CUR_TEMP_F	0x20C0U	/* 华氏度手动杀菌当前温度 */
#define VP_STER_SET_TEMP_F	0x20C2U	/* 华氏度杀菌温度设置 */
#define VP_STER_GOTO		0x304CU	/* 已开启→30 未开启→28；华氏同页用 20C0/20C2 */

#define VP_DEFROST_SW		0x3050U	/* 手动除霜开关 */
#define VP_DEFROST_GOTO		0x3051U	/* 已开启→29 未开启→26 */

/* 主页扩展（3052 文档有静音/温区两处，按第一温区模式） */
#define VP_ZONE1_MODE		0x3052U	/* 第一温区模式：0制热 1制冷 */
#define VP_DHW_ANIM			0x3054U	/* 生活热水动图 */
#define VP_DHW_ANIM_F		0x2400U
#define VP_ZONE1_ANIM		0x3056U	/* 第一温区动图 */
#define VP_ZONE1_ANIM_F		0x2402U
#define VP_ZONE2_ANIM		0x3058U	/* 第二温区动图 */
#define VP_ZONE2_ANIM_F		0x2404U
/* 与 DGUS 配置一致：开始值=0 播放，停止值=1 停 */
#define ANIM_VP_START		0U
#define ANIM_VP_STOP		1U
/* 一区动图 SP（指南建议 SP 用高端；须与 14ShowFile Desc 一致） */
#define SP_ZONE1_ANIM_C		0x8200U
#define SP_ZONE1_ANIM_F		0x8210U
#define ANIM_Z1_STOP_ICON	34U
/* 一区动图图标段：制热 9~16，制冷 17~24 */
#define ANIM_Z1_HEAT_START	9U
#define ANIM_Z1_HEAT_END	16U
#define ANIM_Z1_COOL_START	17U
#define ANIM_Z1_COOL_END	24U
/* SP+9：高字节=库号 0x35/0x30，低字节=Mode 0=透明 */
#define ANIM_Z1_LIB_C		0x3500U
#define ANIM_Z1_LIB_F		0x3000U
#define VP_SET_MODE_ICON	0x305AU	/* 设置模式图标 */
#define VP_RUN_MODE_ICON	0x305BU	/* 运行模式图标 */
#define VP_AMB_TEMP_ICON	0x305CU	/* 外环境温度图标 */

#define VP_LOCK0			0x3060U	/* 同步目标（同七寸屏1的2030） */
#define VP_LOCK1			0x3061U	/* 按下键（同2031） */
#define VP_LOCK2			0x3062U	/* 松开键（同2032） */
#define VP_LOCK_ICON		0x3063U	/* 锁状态图标 */
#define VP_LOCK_STATUS		VP_LOCK_ICON

#define VP_POWER_BTN		0x3064U	/* 电源开关 */
#define VP_SET_MODE			0x3065U	/* 设置模式数值 */
#define VP_RUN_MODE			0x3066U	/* 运行模式数值 */
#define VP_HOME_AMB_TEMP	0x3067U	/* 外环境温度 */
#define VP_HOME_AMB_TEMP_F	0x240CU
#define VP_FAULT_CODE		0x3068U	/* 主页错误代码(图标：200+码) */

/* 历史故障一页 5 条 */
#define VP_HIST_SN0			0x3070U	/* 序号 3070~3074 */
#define VP_HIST_CODE0		0x3075U	/* 故障代码 3075~3079（图标：100+码） */
#define VP_HIST_TIME0		0x307AU	/* 月日时分×5：307A~308D */
#define VP_HIST_PREV		0x3090U	/* 上一页 */
#define VP_HIST_NEXT		0x3091U	/* 下一页 */
#define HIST_PAGE_ROWS		5

/*========== 参数设置 ==========*/
#define VP_GOTO_PARAM		0x3092U	/* 摄氏→33 华氏→58 */
#define VP_DHW_START_DT		0x3093U	/* 生活热水启动温差 */
#define VP_DHW_START_DT_F	0x2122U
#define VP_HEAT_START_DT	0x3094U	/* 制热启动温差 */
#define VP_HEAT_START_DT_F	0x2124U
#define VP_COOL_START_DT	0x3095U	/* 制冷启动温差 */
#define VP_COOL_START_DT_F	0x2126U
#define VP_DHW_PRIORITY		0x3096U	/* 生活热水优先 */
#define VP_AUX_HEAT			0x3097U	/* 辅热功能(主) */
#define VP_AUX_HEAT_EDIT	0x3098U	/* 辅热功能(编辑) */
#define VP_AUX_HEAT_KEY		0x3099U	/* 1:3097→3098  2:3098→3097 */
#define VP_ZONE2_SEL		0x309AU	/* 第二温区选择 */
#define VP_ECO_COOL_ADJ		0x309BU	/* 经济制冷修正 */
#define VP_ECO_COOL_ADJ_F	0x2210U
#define VP_AWAY_COOL_ADJ	0x309CU	/* 离家制冷修正 */
#define VP_AWAY_COOL_ADJ_F	0x2212U
#define VP_ECO_HEAT_ADJ		0x309DU	/* 经济制热修正 */
#define VP_ECO_HEAT_ADJ_F	0x2214U

#define VP_AWAY_HEAT_ADJ	0x2100U	/* 离家制热修正 */
#define VP_AWAY_HEAT_ADJ_F	0x2216U
#define VP_ECO_DHW_ADJ		0x2102U	/* 经济热水修正 */
#define VP_ECO_DHW_ADJ_F	0x2218U
#define VP_HEAT_MIN_T4		0x2104U	/* 加热最小外环温度 */
#define VP_HEAT_MIN_T4_F	0x221AU
#define VP_EXHEAT_T4		0x2106U	/* 外部热源开启环温 */
#define VP_EXHEAT_T4_F		0x221CU
#define VP_EXHEAT_TIME		0x2108U	/* 外部热源开启前运行时间 */
#define VP_EXHEAT_DT		0x210AU	/* 外部热源开启温差 */
#define VP_EXHEAT_DT_F		0x221EU
#define VP_PUMP_DT			0x210BU	/* 水泵调节温度差 35~80（0.1℃） */
#define VP_PUMP_DT_F		0x2220U
#define VP_PUMP_DT_DISP		0x210CU	/* =210B/10 */
#define VP_PUMP_DT_DISP_F	0x2222U
#define VP_HEAT_CURVE_ADJ	0x210DU	/* 制热曲线修正 */
#define VP_COOL_CURVE_ADJ	0x210EU	/* 制冷曲线修正 */
#define VP_HEAT_DHW_SW_DT	0x210FU	/* 制热-生活热水切换温差 */
#define VP_COOL_DHW_SW_DT	0x2111U	/* 制冷-生活热水切换温差 */

#define VP_GOTO_EH			0x2120U	/* 手动电加热跳转：摄氏27 华氏53 */

#define VP_FORCE_PUMP		0x2200U	/* 强制水泵运行档位 0-100 */
#define VP_FORCE_PUMP_F		0x2224U
#define VP_COOL_CURVE_SEL	0x2201U	/* 制冷环温曲线选择 0~4 */
#define VP_CLIMATE_CURVE	0x2504U	/* 制热环温曲线选择 0~11（原2202） */
#define VP_CLIMATE_KEY		0x2203U	/* 1:2504→2204  2:2204→2504保存 */
#define VP_CLIMATE_EDIT		0x2204U	/* 编辑区 0~11 */
#define VP_PUMP_CTRL		0x2205U	/* 水泵控制类型：0无强制 1强制开 2强制关 */
#define VP_PUMP_CTRL_KEY	0x2206U	/* 1:2205→2207  2:2207→2205 */
#define VP_PUMP_CTRL_EDIT	0x2207U
#define VP_DI1				0x2508U	/* DI1 输入端口配置（原2208） */
#define VP_DI_KEY			0x2209U	/* 1~4 选 DI，同步到 2300 */
#define VP_DI2				0x220AU
#define VP_DI3				0x220BU
#define VP_DI4				0x220CU
#define VP_DI_EDIT			0x2300U
#define VP_DI_SAVE			0x2301U	/* 0:2300→DIx 并回 36/37 */

#define VP_DO1				0x2302U
#define VP_DO2				0x2303U
#define VP_DO3				0x2304U
#define VP_DO_KEY			0x2305U	/* 1~3 选 DO→2306 */
#define VP_DO_EDIT			0x2306U
#define VP_DO_SAVE			0x2307U	/* 0:2306→DOx 并回 37/38 */
#define VP_TEST_MODE		0x2308U	/* 测试模式 */
#define VP_FACTORY_RESET	0x2309U	/* 恢复出厂 */
#define VP_MODE_SEL			0x230AU	/* 模式选择 */
#define VP_MODE_SEL_SAVE	0x230BU	/* 保存模式选择并回主页 */
/* 模式取消：屏绑 2003=VP_BACK_HOME，不另占地址 */

/* 气候自定义曲线：摄氏 2230~223E / 华氏 2240~224E */
#define VP_HEAT_CURVE1		0x2230U
#define VP_HEAT_CURVE2		0x2232U
#define VP_HEAT_CURVE3		0x2234U
#define VP_HEAT_CURVE4		0x2236U
#define VP_COOL_CURVE1		0x2238U
#define VP_COOL_CURVE2		0x223AU
#define VP_COOL_CURVE3		0x223CU
#define VP_COOL_CURVE4		0x223EU
#define VP_HEAT_CURVE1_F	0x2240U
#define VP_HEAT_CURVE2_F	0x2242U
#define VP_HEAT_CURVE3_F	0x2244U
#define VP_HEAT_CURVE4_F	0x2246U
#define VP_COOL_CURVE1_F	0x2248U
#define VP_COOL_CURVE2_F	0x224AU
#define VP_COOL_CURVE3_F	0x224CU
#define VP_COOL_CURVE4_F	0x224EU

/* 时间/定时显示镜像（屏面控件） */
#define VP_TDISP_YEAR		0x2250U
#define VP_TDISP_MONTH		0x2252U
#define VP_TDISP_DAY		0x2253U
#define VP_TDISP_HOUR		0x2254U
#define VP_TDISP_MIN		0x2255U
#define VP_TDISP_SEC		0x2256U
#define VP_MUTE_ON_H2		0x2257U
#define VP_MUTE_ON_M2		0x2258U
#define VP_MUTE_OFF_H2		0x2259U
#define VP_MUTE_OFF_M2		0x225AU
#define VP_DHW_ON_H2		0x225BU
#define VP_DHW_ON_M2		0x225CU
#define VP_DHW_OFF_H2		0x225DU
#define VP_DHW_OFF_M2		0x225EU
#define VP_STER_ON_H2		0x2260U	/* 杀菌开始时分显示；2262/2263 已删除 */
#define VP_STER_ON_M2		0x2261U
#define VP_DHW_TIMER_CUR	0x2264U	/* 生活热水定时当前水温 */
#define VP_DHW_TIMER_CUR_F	0x2278U
#define VP_STER_TIMER_CUR	0x2266U	/* 杀菌定时当前水温 */
#define VP_STER_TIMER_CUR_F	0x227AU
#define VP_DHW_WEEK_DISP0	0x2268U	/* 生活热水定时星期一~天 */
#define VP_DHW_WEEK_DISP6	0x226EU
#define VP_STER_WEEK_DISP0	0x2270U	/* 杀菌定时星期一~天 */
#define VP_STER_WEEK_DISP6	0x2276U

/* 静音仅 3010；兼容旧宏 */
#define VP_MUTE_SW2			VP_MUTE_SW

void Para_ApplyDefaults(void);
void Para_SaveToFlashBuf(u16 *addr);
void Para_LoadFromFlashBuf(u16 *addr);
#define PARA_FLASH_WORDS	48U	/* 参数+定时/模式等可调项 */
#define NOR_MEM_BASIC_WORDS	16U	/* 温标~屏保 */
#define NOR_MEM_HIST_BASE	(NOR_FLASH_FIRST + 1U + NOR_MEM_BASIC_WORDS + PARA_FLASH_WORDS)

extern u16 getDar1;
extern u16 key_dowm;
extern u16 Language_Num;
extern bit TimerEnable;
extern u8 TimerSet[4];
extern bit LockKeyCountEnalbe;
extern u16 LockKeyCount;
void Control_LockKeyService(void);
extern u8 SetTempOld_HeatC, SetTempOld_HeatF, SetTempOld_CoolC, SetTempOld_CoolF;
extern u8 SetTempOld_AutoC, SetTempOld_AutoF;
extern u8 SetTemp_CoolLower_C, SetTemp_CoolUpper_C, SetTemp_HeatLower_C, SetTemp_HeatUpper_C;
extern u8 SetTemp_CoolLower_F, SetTemp_CoolUpper_F, SetTemp_HeatLower_F, SetTemp_HeatUpper_F;
extern bit Screensaver_Enable;
extern u16 Screensaver_Count;
extern bit OTAReload_Delay;
extern bit WiFi_Tuya_Reseting;
extern u16 Defrosting;
extern u16 Electric_Heating;
extern u8 SetPara_Addr;

char GetValue0F00(void);
u16 GetPageID(void);
void Control_Function1(void);
void Basefunction_Init(void);
void Ready4WriteRTC(void);
void Control_SyncTimeSetFromDisplay(void);
void Control_WeekStateReloadFromVp(void);	/* 线控回写星期后同步软件真值 */
void Control_RefreshTimerUiFromApp(void);	/* App 改定时后刷屏显示镜像/图标/备份 */
void Control_ApplyAppModeUi(void);		/* App 改模式：一区设定/主页温度跟随 */
void Control_SetUnitLast(u16 unit);	/* 1℃ 2℉，同步 s_unit_last */
void Temp_Limit(unsigned short Addr, unsigned char TempType);
void HomeAnim_Init(void);
void HomeAnim_UpdateZone1Icons(void);	/* 检测 SP 被翻页盖回时补装起止 */
void HomeAnim_ApplyWireMode(u8 wire_mode);	/* 只装一区起止：冷17~24 / 热9~16 */
void HomeAnim_SyncPowered(u8 wire_mode);	/* 开机态：按模式装起止并启停热水/一区/二区 */
void HomeAnim_StopAll(void);			/* 关机：六路动图写停止值 */
void HomeAnim_SetTriplet(u8 dhw_on, u8 z1_on, u8 z2_on);
void Control_RememberSetMode(u8 wire_mode);	/* 关机前记住设定模式 */
u8 Control_RecallSetMode(void);
void Wifi_Resting_Pro(void);			/* 重置 WiFi 等待结果（同七寸屏1） */

#endif
