#ifndef __RTC_H__
#define __RTC_H__
#include "sys.h"
#include "t5los8051.h"

sbit RTC_SDA = P3 ^ 3;
sbit RTC_SCL = P3 ^ 2;

#define SetRTCSdaOutput()    {P3MDOUT|=0x08;}
#define SetRTCSdaInput()     {P3MDOUT&=0xF7;}
#define SetRTCSclOutput()    {P3MDOUT|=0x04;}

#define RTC			0x0010
#define RTC_Set		0x009C

/* 主页时间显示：0x2010年 / 0x2011月 / 0x2012日 / 0x2013时 / 0x2014分 */
#define VP_RTC_YEAR		0x2010U
#define VP_RTC_MONTH	0x2011U
#define VP_RTC_DAY		0x2012U
#define VP_RTC_HOUR		0x2013U
#define VP_RTC_MIN		0x2014U
/* 时间设置：3000年 3001空 3002月 3003日 3004时 3005分 */
#define VP_RTC_SET_YEAR		0x3000U
#define VP_RTC_SET_MONTH	0x3002U
#define VP_RTC_SET_DAY		0x3003U
#define VP_RTC_SET_HOUR		0x3004U
#define VP_RTC_SET_MIN		0x3005U
/* 当前时间显示：2250年 2251空 2252月 2253日 2254时 2255分 2256秒 */
#define VP_RTC_DISP2_YEAR	0x2250U
#define VP_RTC_DISP2_MONTH	0x2252U
#define VP_RTC_DISP2_DAY	0x2253U
#define VP_RTC_DISP2_HOUR	0x2254U
#define VP_RTC_DISP2_MIN	0x2255U
#define VP_RTC_DISP2_SEC	0x2256U

extern u32 ulSystickCount;
extern bit g_rtc_saved_goto_home;	/* 时间保存成功后由 control 回主页 */

void RTCi2cstart(void);
void RTCi2cstop(void);
void RTCmack(void);
void RTCmnak(void);
void RTCcack(void);
void RTCi2cbw(unsigned char dat);
unsigned char RTCi2cbr(void);

void init_rtc(void);
unsigned char rtc_get_week(unsigned char year,unsigned char month,unsigned char day);
void rtc_config(unsigned char* prtc_set);
void rdtime(void);
unsigned char BCD(unsigned char dat);
unsigned char IBCD(unsigned char dat);
void check_rtc_set(void);
void RTCUpdate(void);
void readRtc(unsigned char *pBuf);
u32 GetSystickTime(void);
u32 GetTimeDiff(u32 currtime,u32 lasttime);

u8 RTC_DaysInMonth(u16 year, u8 month);
void RTC_ClampEditDateVp(void);
void RTC_ClampTimeSetVp(void);
void RTC_WriteDisplayTime(u16 year, u16 month, u16 day, u16 hour, u16 minute);
void RTC_WriteEditTime(u16 year, u16 month, u16 day, u16 hour, u16 minute);
void RTC_GetMDHM(u8 *month, u8 *day, u8 *hour, u8 *minute);

#endif
