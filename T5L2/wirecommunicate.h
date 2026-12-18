#ifndef __WIRECOMMUNICATE_H__
#define __WIRECOMMUNICATE_H__

#include "sys.h"

/* 温度编解码：协议 2T+30 / 2T+60（整数℃；0.5℃按截断） */
#define TempCorrect(x)		((u8)(2 * (x) + 60))
#define TempAntiCor(x)		((s16)(((s16)(x) - 60) / 2))
#define TempCorrect2(x)		((u8)(2 * (x) + 30))
#define TempAntiCor2(x)		((s16)(((s16)(x) - 30) / 2))
/* 状态查询一位小数：直接得到 0.1℃ */
#define TempAntiCor10(x)	((s16)(((s16)(x) - 60) * 5))
#define TempAntiCor210(x)	((s16)(((s16)(x) - 30) * 5))

#define Bit0	0x01
#define Bit1	0x02
#define Bit2	0x04
#define Bit3	0x08
#define Bit4	0x10
#define Bit5	0x20
#define Bit6	0x40
#define Bit7	0x80

/*========== 线控器→主板 第1页 WSend1~22 ==========*/
typedef struct
{
	u8 PowerOn;			/* B1.0 开/关；B1.1 排气 */
	u8 SetZone1Temp;	/* 2T+30 */
	u8 SetDHWTemp;		/* 2T+30 */
	u8 SetMode;			/* 00/01/02/08/09/0A */
	u8 CtrlTempT1;		/* 预留 */
	u8 SetTestModeNum;
	u8 SetBusinessTestCtrl;
	u8 SetPumpDeltaTemp;	/* 2T+60 */
	u8 Reserve9;
	u8 Pages1Ctrl;		/* 电辅热/杀菌/经济离家/除霜等 */
	u8 SetForcePumpLevel;
	u8 DHWPriority;		/* 0热水优先 1冷暖优先 */
	u8 DHWStartDelta;	/* 2T+60 */
	u8 HeatStartDelta;
	u8 CoolStartDelta;
	u8 HeatDHWSwitchDelta;
	u8 CoolDHWSwitchDelta;
	u8 Reserve18;
	u8 Reserve19;
	u8 Reserve20;
	u8 Reserve21;
	u8 Reserve22;
} STR_WireSend1;

typedef union
{
	STR_WireSend1 WireSend1;
	u8 buffer[22];
} UnionWireSendDATA1;

/* 通讯第2页：仅时钟 星期/时/分，WSend4~22 预留 00H */
typedef struct
{
	u8 Week;	/* 0=日 … 6=六 */
	u8 Hour;
	u8 Min;
	u8 R4, R5, R6, R7, R8, R9, R10, R11, R12, R13, R14, R15, R16, R17, R18, R19, R20, R21, R22;
} STR_WireSend2;

typedef union
{
	STR_WireSend2 WireSend2;
	u8 buffer[22];
} UnionWireSendDATA2;

/* 第3页：定时/IO */
typedef struct
{
	u8 DHWWeek;
	u8 DHWOnHour;
	u8 DHWOnMin;
	u8 DHWOffHour;
	u8 DHWOffMin;
	u8 SterWeek;
	u8 SterOnHour;
	u8 SterOnMin;
	u8 SterT9;			/* 2T+30 */
	u8 MuteOnHour;		/* 关静音=0xFF */
	u8 MuteOnMin;
	u8 MuteOffHour;
	u8 MuteOffMin;
	u8 DI1, DI2, DI3, DI4;
	u8 DO1, DO2, DO3;
	u8 FunctionSet;
	u8 IDUTs3;
} STR_WireSend3;

typedef union
{
	STR_WireSend3 WireSend3;
	u8 buffer[22];
} UnionWireSendDATA3;

/* 第4页：曲线/经济 */
typedef struct
{
	u8 HeatCurves;
	u8 HeatCurvesPara1, HeatCurvesPara2, HeatCurvesPara3, HeatCurvesPara4;
	u8 CoolCurves;
	u8 CoolCurvesPara1, CoolCurvesPara2, CoolCurvesPara3, CoolCurvesPara4;
	u8 HeatCurvesAdj, CoolCurvesAdj;
	u8 EcoCoolAdj, AwayCoolAdj, EcoHeatAdj, AwayHeatAdj, EcoDHWAdj;
	u8 ExHeatTemp, ExHeatT4S, ExHeatTime0, ExHeatDeltaT;
	u8 EcoAway;	/* B22.1:0 经济/离家 */
} STR_WireSend4;

typedef union
{
	STR_WireSend4 WireSend4;
	u8 buffer[22];
} UnionWireSendDATA4;

/* 第5页：第二温区 */
typedef struct
{
	u8 R1, R2;
	u8 SetZone2Temp;	/* 2T+30 */
	u8 R4, R5, R6, R7, R8, R9, R10, R11, R12, R13, R14, R15, R16, R17, R18, R19, R20, R21, R22;
} STR_WireSend5;

typedef union
{
	STR_WireSend5 WireSend5;
	u8 buffer[22];
} UnionWireSendDATA5;

/*========== 主板→线控器 第1页 ==========*/
typedef struct
{
	u8 PowerOnFunctions;
	u8 ModeSet;
	u8 T1Temp;			/* 2T+60 */
	u8 T1BTemp;
	u8 T2Temp;
	u8 T2BTemp;
	u8 T7Temp;
	u8 MachineType;
	u8 Zone1TempSet;	/* 2T+30 */
	u8 ErrorCode;
	u8 CapacityDemand;
	u8 TinTemp;
	u8 ToutTemp;
	u8 T4Temp;
	u8 DHWSetTemp;		/* 2T+30 */
	u8 CapacityHP;
	u8 PowerNeed;
	u8 OutputStatus1;
	u8 Status;
	u8 PumpLevel;
	u8 ModeRun;
	u8 TestModeReturn;
} STR_WireReceive1;

typedef union
{
	STR_WireReceive1 WireReceive1;
	u8 buffer[22];
} UnionWireReceiveDATA1;

typedef struct
{
	u8 DumpDeltaT;
	u8 TargetFreq;
	u8 RuningFreq;
	u8 WaterRate;
	u8 IPMTemp;
	u8 T3Temp;
	u8 T5Temp;
	u8 Reserve8;
	u8 PMVOpenDegree;
	u8 FanSpeed;
	u8 ACCurrent;
	u8 ACVolt;
	u8 FreqLimitReason1;
	u8 TW2In;
	u8 ODUErrorCode;
	u8 AlarmCode;
	u8 OutputStatus2;
	u8 FreqLimitReason2;
	u8 FanUp;
	u8 FanDown;
	u8 SuctionTemp;
	u8 Zone2TempSet;
} STR_WireReceive2;

typedef union
{
	STR_WireReceive2 WireReceive2;
	u8 buffer[22];
} UnionWireReceiveDATA2;

typedef struct
{
	u8 DHWWeek, DHWOnHour, DHWOnMinute, DHWOffHour, DHWOffMinute;
	u8 SterWeek, SterOnHour, SterOnMinute, SterTemp;
	u8 MuteOnHour, MuteOnMinute, MuteOffHour, MuteOffMinute;
	u8 DI1, DI2, DI3, DI4, DO1, DO2, DO3;
	u8 FunctionSet2;
	u8 TS3;
} STR_WireReceive3;

typedef union
{
	STR_WireReceive3 WireReceive3;
	u8 buffer[22];
} UnionWireReceiveDATA3;

typedef struct
{
	u8 HeatCurves;
	u8 HeatCurvesPara1, HeatCurvesPara2, HeatCurvesPara3, HeatCurvesPara4;
	u8 CoolCurves;
	u8 CoolCurvesPara1, CoolCurvesPara2, CoolCurvesPara3, CoolCurvesPara4;
	u8 HeatCurvesAdj, CoolCurvesAdj;
	u8 EcoCoolAdj, AwayCoolAdj, EcoHeatAdj, AwayHeatAdj, EcoDHWAdj;
	u8 ExHeatTemp, ExHeatT4S, ExHeatTime0, ExHeatDeltaT;
	u8 EcoAway;
} STR_WireReceive4;

typedef union
{
	STR_WireReceive4 WireReceive4;
	u8 buffer[22];
} UnionWireReceiveDATA4;

typedef struct
{
	u8 SW12, SW34, SW1;
	u8 ODUCRCH, ODUCRCL, IDUCRCH, IDUCRCL;
	u8 ODUSoftVersion, ODUEEPROMVersion, IDUSoftVersion;
	u8 IDUOut1, IDUOut2, IDUOut3, IDUIn, ODUOut, ODUIn;
	u8 DHWPriority;
	u8 DHWStartDelta, HeatStartDelta, CoolStartDelta;
	u8 HeatDHWSwitchDelta, CoolDHWSwitchDelta;
} STR_WireReceive5;

typedef union
{
	STR_WireReceive5 WireReceive5;
	u8 buffer[22];
} UnionWireReceiveDATA5;

extern UnionWireSendDATA1 WireSendDATA1;
extern UnionWireSendDATA2 WireSendDATA2;
extern UnionWireSendDATA3 WireSendDATA3;
extern UnionWireSendDATA4 WireSendDATA4;
extern UnionWireSendDATA5 WireSendDATA5;

extern UnionWireReceiveDATA1 WireReceivedData1;
extern UnionWireReceiveDATA2 WireReceivedData2;
extern UnionWireReceiveDATA3 WireReceivedData3;
extern UnionWireReceiveDATA4 WireReceivedData4;
extern UnionWireReceiveDATA5 WireReceivedData5;

extern bit Page1Changed;
extern bit Page2Changed;
extern bit Page3Changed;
extern bit Page4Changed;
extern bit Page5Changed;
extern bit Send200msFlag;
extern u8 RuningMode;

void WireCtrlSend(void);
void WireReceivedHandle(void);
void Wire_MarkPageChanged(u8 page);	/* 1~5，触控改参后调用 */
void Wire_Page3EditHold(void);		/* 定时编辑：挡回包但不下发 */
void Wire_Page4EditHold(void);		/* 气候曲线编辑：挡回包但不下发 */
void Wire_SyncSendFromUi(void);
void Wire_TriggerSterOnce(void);
void Wire_TriggerDefrostOnce(void);
void Wire_PowerCmd(u8 on);		/* 开关机并保持若干帧防回包冲掉 */
void Wire_PumpCtrlHold(void);	/* 2205 保存后短时不被回包覆盖 */
void Wire_ModeHold(void);		/* 改模式后短时不被回包冲掉 */
void Wire_NoteAnimMode(u8 wire_mode);	/* 本机已按该模式刷过动图，避免回包再误判 */

/* 首页 3065：0关机 1制冷 2制热 3热水 4制冷热水 5制热热水 */
/* 230A：1制热 2制冷 3热水 4制热热水 5制冷热水 */
/* 线控：01制冷 02制热 08热水 09制冷热水 0A制热热水 */
u8 Mode_WireToHome(u8 wire);
u8 Mode_HomeToWire(u8 home);
u8 Mode_SelToWire(u8 sel);
u8 Mode_WireToSel(u8 wire);

#endif
