#include "rtc.h"
#include "uart.h"

u32 ulSystickCount = 0;
bit g_rtc_saved_goto_home = 0;

static u8 s_rtc_year;
static u8 s_rtc_month;
static u8 s_rtc_day;
static u8 s_rtc_hour;
static u8 s_rtc_min;
static u8 s_rtc_sec;
static u8 s_rtc_week;

void RTC_WriteDisplayTime(u16 year, u16 month, u16 day, u16 hour, u16 minute)
{
	/* static：避免 C51 overlay；逐字段写，禁止「月<<8|年」打成 0282 */
	static u16 w;

	if(year < 100)
		year = (u16)(year + 2000);
	else if(year < 2000)
		year = 2000;
	else if(year > 2099)
		year = 2099;
	if(month < 1 || month > 12)
		month = s_rtc_month ? s_rtc_month : 1;
	if(day < 1 || day > 31)
		day = s_rtc_day ? s_rtc_day : 1;
	if(hour > 23)
		hour = s_rtc_hour;
	if(minute > 59)
		minute = s_rtc_min;

	/* 主页 2010~2014：四位年（逐字写，避免多字写入错位） */
	w = year;
	write_dgus_vp((u32)VP_RTC_YEAR, (u8 *)&w, 1);
	w = month;
	write_dgus_vp((u32)VP_RTC_MONTH, (u8 *)&w, 1);
	w = day;
	write_dgus_vp((u32)VP_RTC_DAY, (u8 *)&w, 1);
	w = hour;
	write_dgus_vp((u32)VP_RTC_HOUR, (u8 *)&w, 1);
	w = minute;
	write_dgus_vp((u32)VP_RTC_MIN, (u8 *)&w, 1);

	/*
	 * 2250年 2251空 2252月…2256秒（DisplayConfig 无 2251）。
	 * 禁止一次写 7 字：T5L 双字写入+ADR_INC 会错位，年变成 3792 这类脏值。
	 */
	w = year;
	write_dgus_vp((u32)VP_RTC_DISP2_YEAR, (u8 *)&w, 1);
	w = 0;
	write_dgus_vp((u32)0x2251U, (u8 *)&w, 1);
	w = month;
	write_dgus_vp((u32)VP_RTC_DISP2_MONTH, (u8 *)&w, 1);
	w = day;
	write_dgus_vp((u32)VP_RTC_DISP2_DAY, (u8 *)&w, 1);
	w = hour;
	write_dgus_vp((u32)VP_RTC_DISP2_HOUR, (u8 *)&w, 1);
	w = minute;
	write_dgus_vp((u32)VP_RTC_DISP2_MIN, (u8 *)&w, 1);
	w = s_rtc_sec;
	write_dgus_vp((u32)VP_RTC_DISP2_SEC, (u8 *)&w, 1);
}

void RTC_GetMDHM(u8 *month, u8 *day, u8 *hour, u8 *minute)
{
	if(month)
		*month = s_rtc_month ? s_rtc_month : 1;
	if(day)
		*day = s_rtc_day ? s_rtc_day : 1;
	if(hour)
		*hour = (s_rtc_hour <= 23) ? s_rtc_hour : 0;
	if(minute)
		*minute = (s_rtc_min <= 59) ? s_rtc_min : 0;
}

void RTC_WriteEditTime(u16 year, u16 month, u16 day, u16 hour, u16 minute)
{
	RTC_WriteDisplayTime(year, month, day, hour, minute);
}

static u8 rtc_is_leap(u16 year)
{
	return (u8)((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0));
}

u8 RTC_DaysInMonth(u16 year, u8 month)
{
	u16 y = year;

	if(y < 100)
		y += 2000;
	if(month == 2)
		return rtc_is_leap(y) ? 29 : 28;
	if(month == 4 || month == 6 || month == 9 || month == 11)
		return 30;
	if(month >= 1 && month <= 12)
		return 31;
	return 31;
}

static void RTC_ClampYMDAt(u16 addr_y, u16 addr_m, u16 addr_d)
{
	u16 year = 0, month = 0, day = 0, maxd;

	read_dgus_vp((u32)addr_y, (u8 *)&year, 1);
	read_dgus_vp((u32)addr_m, (u8 *)&month, 1);
	read_dgus_vp((u32)addr_d, (u8 *)&day, 1);

	if(year < 100)
		year = (u16)(year + 2000);
	else if(year < 2000)
		year = 2000;
	else if(year > 2099)
		year = 2099;

	if(month < 1)
		month = 1;
	else if(month > 12)
		month = 12;

	maxd = RTC_DaysInMonth(year, (u8)month);
	if(day < 1)
		day = 1;
	else if(day > maxd)
		day = maxd;

	write_dgus_vp((u32)addr_y, (u8 *)&year, 1);
	write_dgus_vp((u32)addr_m, (u8 *)&month, 1);
	write_dgus_vp((u32)addr_d, (u8 *)&day, 1);
}

void RTC_ClampEditDateVp(void)
{
	RTC_ClampYMDAt(VP_RTC_YEAR, VP_RTC_MONTH, VP_RTC_DAY);
}

void RTC_ClampTimeSetVp(void)
{
	u16 hour = 0, minute = 0;

	RTC_ClampYMDAt(VP_RTC_SET_YEAR, VP_RTC_SET_MONTH, VP_RTC_SET_DAY);
	read_dgus_vp((u32)VP_RTC_SET_HOUR, (u8 *)&hour, 1);
	read_dgus_vp((u32)VP_RTC_SET_MIN, (u8 *)&minute, 1);
	if(hour > 23)
		hour = 23;
	if(minute > 59)
		minute = 59;
	write_dgus_vp((u32)VP_RTC_SET_HOUR, (u8 *)&hour, 1);
	write_dgus_vp((u32)VP_RTC_SET_MIN, (u8 *)&minute, 1);
}

void init_rtc(void)
{
	unsigned char dat2;

	SetRTCSclOutput();
	RTCi2cstart();
	RTCi2cbw(0x64);
	RTCi2cbw(0x1d);
	RTCi2cstop();
	RTCi2cstart();
	RTCi2cbw(0x65);
	dat2 = RTCi2cbr();
	RTCmack();
	RTCi2cbr();
	RTCmnak();
	RTCi2cstop();
	if((dat2 & 0x02) == 0x02)
	{
		RTCi2cstart();
		RTCi2cbw(0x64);
		RTCi2cbw(0x30);
		RTCi2cbw(0x00);
		RTCi2cstop();
		RTCi2cstart();
		RTCi2cbw(0x64);
		RTCi2cbw(0x1c);
		RTCi2cbw(0x48);
		RTCi2cbw(0x00);
		RTCi2cbw(0x40);
		RTCi2cbw(0x10);
		RTCi2cstop();
		RTCi2cstart();
		RTCi2cbw(0x64);
		RTCi2cbw(0x10);
		RTCi2cbw(0x00);
		RTCi2cbw(0x00);
		RTCi2cbw(0x00);
		RTCi2cbw(0x20);
		RTCi2cbw(0x01);
		RTCi2cbw(0x01);
		RTCi2cbw(0x21);
		RTCi2cstop();
		RTCi2cstart();
		RTCi2cbw(0x64);
		RTCi2cbw(0x1e);
		RTCi2cbw(0x00);
		RTCi2cbw(0x10);
		RTCi2cstop();
	}
}

void delay_us(unsigned int n)
{
	int data ui, uj;
	for(ui = 0; ui < n; ui++)
		for(uj = 0; uj < 7; uj++)
			;
}

void rtc_config(unsigned char *prtc_set)
{
	RTCi2cstart();
	RTCi2cbw(0x64);
	RTCi2cbw(0x30);
	RTCi2cbw(0x00);
	RTCi2cstop();
	RTCi2cstart();
	RTCi2cbw(0x64);
	RTCi2cbw(0x1c);
	RTCi2cbw(0x48);
	RTCi2cbw(0x00);
	RTCi2cbw(0x40);
	RTCi2cbw(0x10);
	RTCi2cstop();
	RTCi2cstart();
	RTCi2cbw(0x64);
	RTCi2cbw(0x10);
	RTCi2cbw(prtc_set[0]);
	RTCi2cbw(prtc_set[1]);
	RTCi2cbw(prtc_set[2]);
	RTCi2cbw(prtc_set[3]);
	RTCi2cbw(prtc_set[4]);
	RTCi2cbw(prtc_set[5]);
	RTCi2cbw(prtc_set[6]);
	RTCi2cstop();
	RTCi2cstart();
	RTCi2cbw(0x64);
	RTCi2cbw(0x1e);
	RTCi2cbw(0x00);
	RTCi2cbw(0x10);
	RTCi2cstop();
}

void rdtime(void)
{
	unsigned char rtcdata[8];
	unsigned char i, n, m;

	SetRTCSclOutput();
	RTCi2cstart();
	RTCi2cbw(0x64);
	RTCi2cbw(0x10);
	RTCi2cstop();
	RTCi2cstart();
	RTCi2cbw(0x65);
	for(i = 6; i > 0; i--)
	{
		rtcdata[i] = RTCi2cbr();
		RTCmack();
	}
	rtcdata[0] = RTCi2cbr();
	RTCmnak();
	RTCi2cstop();
	for(i = 0; i < 3; i++)
	{
		n = rtcdata[i] / 16;
		m = rtcdata[i] % 16;
		rtcdata[i] = n * 10 + m;
	}
	for(i = 4; i < 7; i++)
	{
		n = rtcdata[i] / 16;
		m = rtcdata[i] % 16;
		rtcdata[i] = n * 10 + m;
	}
	n = 0;
	m = rtcdata[3];
	for(i = 0; i < 7; i++)
	{
		if(m & 0x01)
			break;
		n++;
		m = (m >> 1);
	}
	rtcdata[3] = n;
	rtcdata[7] = 0;
	s_rtc_week = rtcdata[3];
	/*
	 * 系统 RTC 0x0010~0x0016：每项独立 1 个字（年/月/日/星期/时/分/秒）。
	 * 若按 6 字节塞进 3 字，会变成「月<<8|年」≈0282，屏绑 RTC/2250 就乱。
	 */
	{
		static u16 rtc_w[7];
		/* 系统 RTC 年必须 0~99；写 20xx 会把绑 0x0010/2250 的显示弄乱 */
		rtc_w[0] = rtcdata[0];
		rtc_w[1] = rtcdata[1];
		rtc_w[2] = rtcdata[2];
		rtc_w[3] = rtcdata[3];
		rtc_w[4] = rtcdata[4];
		rtc_w[5] = rtcdata[5];
		rtc_w[6] = rtcdata[6];
		write_dgus_vp(0x0010, (u8 *)rtc_w, 7);
	}
	s_rtc_year = rtcdata[0];
	s_rtc_month = rtcdata[1];
	s_rtc_day = rtcdata[2];
	s_rtc_hour = rtcdata[4];
	s_rtc_min = rtcdata[5];
	s_rtc_sec = rtcdata[6];
	/* 应用层 2010/2250 写四位年；与系统 RTC 分开 */
	{
		u16 yfull = (u16)s_rtc_year + 2000;
		RTC_WriteDisplayTime(yfull, s_rtc_month, s_rtc_day, s_rtc_hour, s_rtc_min);
	}
	check_rtc_set();
}

unsigned char BCD(unsigned char dat)
{
	return ((dat / 10) << 4) | (dat % 10);
}

unsigned char rtc_get_week(unsigned char year, unsigned char month, unsigned char day)
{
	unsigned int tmp, mon, y;
	unsigned char week;

	if((month == 1) || (month == 2))
	{
		mon = month + 12;
		y = year - 1;
	}
	else
	{
		mon = month;
		y = year;
	}
	tmp = y + (y / 4) + (((mon + 1) * 26) / 10) + day - 36;
	week = tmp % 7;
	return week;
}

void check_rtc_set(void)
{
	u8 rtc_parm[8] = {0};
	u8 rtc_set[8] = {0};
	u16 year_full, month, day, hour, minute, year;

	read_dgus_vp((u32)0x009c, (u8 *)&rtc_parm[0], 4);
	if((rtc_parm[0] == 0x5A) && (rtc_parm[1] == 0xA5))
	{
		/* 时间设置页 3000~3004 → RTC，并刷新主页 2010~2014 */
		RTC_ClampTimeSetVp();
		read_dgus_vp((u32)VP_RTC_SET_YEAR, (u8 *)&year_full, 1);
		read_dgus_vp((u32)VP_RTC_SET_MONTH, (u8 *)&month, 1);
		read_dgus_vp((u32)VP_RTC_SET_DAY, (u8 *)&day, 1);
		read_dgus_vp((u32)VP_RTC_SET_HOUR, (u8 *)&hour, 1);
		read_dgus_vp((u32)VP_RTC_SET_MIN, (u8 *)&minute, 1);
		if(year_full >= 2000)
			year = (u16)(year_full - 2000);
		else
			year = year_full;
		rtc_parm[2] = (u8)year;
		rtc_parm[3] = (u8)month;
		rtc_parm[4] = (u8)day;
		rtc_parm[5] = (u8)hour;
		rtc_parm[6] = (u8)minute;
		rtc_parm[7] = 0;

		rtc_set[6] = BCD(rtc_parm[2]);
		rtc_set[5] = BCD(rtc_parm[3]);
		rtc_set[4] = BCD(rtc_parm[4]);
		rtc_set[3] = (u8)(1 << rtc_get_week(rtc_parm[2], rtc_parm[3], rtc_parm[4]));
		rtc_set[2] = BCD(rtc_parm[5]);
		rtc_set[1] = BCD(rtc_parm[6]);
		rtc_set[0] = BCD(rtc_parm[7]);
		rtc_config(rtc_set);

		s_rtc_year = rtc_parm[2];
		if(s_rtc_year >= 100)
			s_rtc_year = (u8)(s_rtc_year - 2000);
		s_rtc_month = rtc_parm[3];
		s_rtc_day = rtc_parm[4];
		s_rtc_hour = rtc_parm[5];
		s_rtc_min = rtc_parm[6];
		s_rtc_sec = rtc_parm[7];
		s_rtc_week = rtc_get_week(s_rtc_year, s_rtc_month, s_rtc_day);
		{
			u16 yfull = rtc_parm[2];
			if(yfull < 100)
				yfull += 2000;
			RTC_WriteDisplayTime(yfull, rtc_parm[3], rtc_parm[4], rtc_parm[5], rtc_parm[6]);
		}
		rtc_parm[0] = 0;
		rtc_parm[1] = 0;
		write_dgus_vp((u32)0x009c, rtc_parm, 1);
		g_rtc_saved_goto_home = 1;	/* control 回主页，避免屏工程跳错页 */
	}
}

void RTCi2cstart(void)
{
	SetRTCSdaOutput();
	RTC_SDA = 1;
	RTC_SCL = 1;
	delay_us(15);
	RTC_SDA = 0;
	delay_us(15);
	RTC_SCL = 0;
	delay_us(15);
}

void RTCi2cstop(void)
{
	SetRTCSdaOutput();
	RTC_SDA = 0;
	RTC_SCL = 1;
	delay_us(15);
	RTC_SDA = 1;
	delay_us(15);
	SetRTCSdaInput();
}

void RTCmack(void)
{
	SetRTCSdaOutput();
	RTC_SDA = 0;
	delay_us(5);
	RTC_SCL = 1;
	delay_us(5);
	RTC_SCL = 0;
	delay_us(5);
}

void RTCmnak(void)
{
	SetRTCSdaOutput();
	RTC_SDA = 1;
	delay_us(5);
	RTC_SCL = 1;
	delay_us(5);
	RTC_SCL = 0;
	delay_us(5);
}

void RTCcack(void)
{
	unsigned char i;

	SetRTCSdaInput();
	RTC_SDA = 1;
	delay_us(5);
	RTC_SCL = 1;
	delay_us(5);
	for(i = 0; i < 50; i++)
	{
		if(!RTC_SDA)
			break;
		delay_us(5);
	}
	RTC_SCL = 0;
	delay_us(5);
	SetRTCSdaOutput();
}

void RTCi2cbw(unsigned char dat)
{
	char i;

	SetRTCSdaOutput();
	for(i = 0; i < 8; i++)
	{
		RTC_SDA = (dat & 0x80) ? 1 : 0;
		dat = (dat << 1);
		delay_us(5);
		RTC_SCL = 1;
		delay_us(5);
		RTC_SCL = 0;
		delay_us(5);
	}
	RTCcack();
}

unsigned char RTCi2cbr(void)
{
	unsigned char i;
	unsigned char dat = 0;

	SetRTCSdaInput();
	for(i = 0; i < 8; i++)
	{
		delay_us(5);
		RTC_SCL = 1;
		delay_us(5);
		dat = (dat << 1);
		if(RTC_SDA)
			dat |= 0x01;
		RTC_SCL = 0;
		delay_us(5);
	}
	return dat;
}

void RTCUpdate(void)
{
	static u32 ulUpdateTime = 0;
	u16 year, month, day, hour, minute;

	if(GetTimeDiff(GetSystickTime(), ulUpdateTime) > 500)
	{
		ulUpdateTime = GetSystickTime();
		rdtime();
		year = (u16)s_rtc_year + 2000;
		month = s_rtc_month;
		day = s_rtc_day;
		hour = s_rtc_hour;
		minute = s_rtc_min;
		RTC_WriteDisplayTime(year, month, day, hour, minute);
	}
}

u32 GetSystickTime(void)
{
	return ulSystickCount;
}

u32 GetTimeDiff(u32 currtime, u32 lasttime)
{
	if(currtime >= lasttime)
		return currtime - lasttime;
	return 0xffffffffUL - lasttime + currtime;
}
