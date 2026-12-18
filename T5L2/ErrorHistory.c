/******************************************************************************
  ErrorHistory.c - 最多 100 条；一页 5 条显示
  序号 3070~3074 / 代码图标 3075~3079(100+码) / 月日时分 307A~308D
******************************************************************************/

#include "ErrorHistory.h"
#include "control.h"
#include "rtc.h"
#include "wirecommunicate.h"

u8 xdata ErrorHistory[ERRORHISTORYNUM][5];
static u8 s_page = 0;
static u8 s_last_code = 0;

static void VpW(u16 addr, u16 v)
{
	write_dgus_vp((u32)addr, (u8 *)&v, 1);
}

/* 超范围→0，禁止把 0xFF Clamp 成 12/31/23/59 造成假「12-31 23:59」 */
static u8 ClampOr0(u16 v, u8 maxv)
{
	if(v > maxv)
		return 0;
	return (u8)v;
}

static u8 GetCount(void)
{
	u8 i;
	u8 ec;

	for(i = 0; i < ERRORHISTORYNUM; i++)
	{
		ec = ErrorHistory[i][4];
		if(ec == 0 || ec > 66)
			break;
	}
	return i;
}

static u8 GetMaxPage(void)
{
	u8 count = GetCount();

	if(count == 0)
		return 0;
	return (u8)((count - 1) / HIST_PAGE_ROWS);
}

static void ReadNow(u8 *rec)
{
	u8 mo = 1, d = 1, h = 0, mi = 0;

	RTC_GetMDHM(&mo, &d, &h, &mi);
	rec[0] = ClampOr0(mo, 12);
	rec[1] = ClampOr0(d, 31);
	rec[2] = ClampOr0(h, 23);
	rec[3] = ClampOr0(mi, 59);
	if(rec[0] < 1)
		rec[0] = 1;
	if(rec[1] < 1)
		rec[1] = 1;
}

/* 4B: fcode(6)+min(6)+hour(5)+day(5)+month(4)+fcode_hi(1) */
static void PackRec(u8 *out, u8 *rec)
{
	u32 v;
	u8 fcode;

	fcode = rec[4];
	if(fcode == 0 || fcode > 66)
	{
		out[0] = out[1] = out[2] = out[3] = 0;
		return;
	}
	v = (u32)(fcode & 0x3F);
	v |= ((u32)(ClampOr0(rec[3], 59) & 0x3F) << 6);
	v |= ((u32)(ClampOr0(rec[2], 23) & 0x1F) << 12);
	v |= ((u32)(ClampOr0(rec[1], 31) & 0x1F) << 17);
	v |= ((u32)(ClampOr0(rec[0], 12) & 0x0F) << 22);
	if(fcode & 0x40)
		v |= ((u32)1 << 26);
	out[0] = (u8)v;
	out[1] = (u8)(v >> 8);
	out[2] = (u8)(v >> 16);
	out[3] = (u8)(v >> 24);
}

static void ClearRec(u8 *rec)
{
	rec[0] = rec[1] = rec[2] = rec[3] = rec[4] = 0;
}

/* 非法码/无日期整条清零；拒绝 Flash 垃圾解出的 12-31 23:59 假记录 */
static void SanitizeRec(u8 *rec)
{
	if(rec[4] == 0 || rec[4] > 66)
	{
		ClearRec(rec);
		return;
	}
	if(rec[0] < 1 || rec[0] > 12 || rec[1] < 1 || rec[1] > 31 ||
		rec[2] > 23 || rec[3] > 59)
	{
		ClearRec(rec);
		return;
	}
	/* 旧 Flash/0xFF 垃圾：12-31 且接近顶满的时分都当假记录 */
	if(rec[0] == 12 && rec[1] == 31)
	{
		ClearRec(rec);
		return;
	}
}

static void UnpackRec(u8 *rec, u8 *in)
{
	u32 v;

	v = (u32)in[0] | ((u32)in[1] << 8) | ((u32)in[2] << 16) | ((u32)in[3] << 24);
	if(((v & 0x3F) == 0) && ((v & ((u32)1 << 26)) == 0))
	{
		ClearRec(rec);
		return;
	}
	rec[4] = (u8)((v & 0x3F) | (((v >> 26) & 1U) << 6));
	rec[3] = (u8)((v >> 6) & 0x3F);
	rec[2] = (u8)((v >> 12) & 0x1F);
	rec[1] = (u8)((v >> 17) & 0x1F);
	rec[0] = (u8)((v >> 22) & 0x0F);
	SanitizeRec(rec);
}

void ErrorHistory_FlashWrite(u16 vp_addr)
{
	u8 i;
	u8 xdata pack[4];

	for(i = 0; i < ERRORHISTORYNUM; i++)
	{
		SanitizeRec(ErrorHistory[i]);
		PackRec(pack, ErrorHistory[i]);
		write_dgus_vp((u32)(vp_addr + (u16)i * 2), pack, 2);
	}
}

static void CompactHistory(void)
{
	u8 r, w, k;

	w = 0;
	for(r = 0; r < ERRORHISTORYNUM; r++)
	{
		SanitizeRec(ErrorHistory[r]);
		if(ErrorHistory[r][4] == 0)
			continue;
		if(w != r)
		{
			for(k = 0; k < 5; k++)
				ErrorHistory[w][k] = ErrorHistory[r][k];
		}
		w++;
	}
	for(; w < ERRORHISTORYNUM; w++)
		ClearRec(ErrorHistory[w]);
}

void ErrorHistory_FlashRead(u16 vp_addr)
{
	u8 i;
	u8 xdata pack[4];

	for(i = 0; i < ERRORHISTORYNUM; i++)
	{
		read_dgus_vp((u32)(vp_addr + (u16)i * 2), pack, 2);
		UnpackRec(ErrorHistory[i], pack);
	}
	CompactHistory();
	/* 仍有 12-31 假日期 / 解包异常 → 整表清空，空行显示 00-00 00:00 */
	for(i = 0; i < ERRORHISTORYNUM; i++)
	{
		if(ErrorHistory[i][4] == 0)
			continue;
		if(ErrorHistory[i][0] == 12 && ErrorHistory[i][1] == 31)
		{
			ClearErrorHistory();
			break;
		}
	}
}

void ErrorHistory_PushCode(u8 fcode)
{
	u8 j, k;
	u8 time_rec[4];

	if(fcode == 0 || fcode > 66)
		return;

	ReadNow(time_rec);
	for(j = ERRORHISTORYNUM - 1; j > 0; j--)
	{
		for(k = 0; k < 5; k++)
			ErrorHistory[j][k] = ErrorHistory[j - 1][k];
	}
	for(k = 0; k < 4; k++)
		ErrorHistory[0][k] = time_rec[k];
	ErrorHistory[0][4] = fcode;
	s_page = 0;
	Ready_To_Save();
	ErrorHistoryDisplay();
}

void ErrorHistoryDisplay(void)
{
	u8 i, row;
	u8 fcode;
	u8 mo, d, h, mi;
	u16 sn, icon;

	if(s_page > GetMaxPage())
		s_page = GetMaxPage();

	/* 先整页时间/码清 0，避免屏 RAM 残留 12-31 23:xx */
	for(i = 0; i < HIST_PAGE_ROWS; i++)
	{
		VpW((u16)(VP_HIST_SN0 + i), (u16)(i + 1));
		VpW((u16)(VP_HIST_CODE0 + i), 0);
		VpW((u16)(VP_HIST_TIME0 + i * 4 + 0), 0);
		VpW((u16)(VP_HIST_TIME0 + i * 4 + 1), 0);
		VpW((u16)(VP_HIST_TIME0 + i * 4 + 2), 0);
		VpW((u16)(VP_HIST_TIME0 + i * 4 + 3), 0);
	}

	for(i = 0; i < HIST_PAGE_ROWS; i++)
	{
		row = (u8)(s_page * HIST_PAGE_ROWS + i);
		fcode = 0;
		mo = d = h = mi = 0;
		/* 显示只读，禁止 Sanitize 改表，否则翻页时记录被清、时间乱跳 */
		if(row < ERRORHISTORYNUM)
		{
			fcode = ErrorHistory[row][4];
			mo = ErrorHistory[row][0];
			d = ErrorHistory[row][1];
			h = ErrorHistory[row][2];
			mi = ErrorHistory[row][3];
			if(fcode == 0 || fcode > 66 ||
				mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 ||
				(mo == 12 && d == 31))
			{
				fcode = 0;
				mo = d = h = mi = 0;
			}
		}
		/* 本页序号 1~5；无记录码/时间 0 占位（冻结发生时间，不跟当前钟走） */
		sn = (u16)(i + 1);
		if(fcode == 0)
		{
			VpW((u16)(VP_HIST_SN0 + i), sn);
			VpW((u16)(VP_HIST_CODE0 + i), 0);
			VpW((u16)(VP_HIST_TIME0 + i * 4 + 0), 0);
			VpW((u16)(VP_HIST_TIME0 + i * 4 + 1), 0);
			VpW((u16)(VP_HIST_TIME0 + i * 4 + 2), 0);
			VpW((u16)(VP_HIST_TIME0 + i * 4 + 3), 0);
		}
		else
		{
			icon = (u16)(100 + fcode);
			if(icon < 101 || icon > 166)
				icon = (u16)fcode;
			VpW((u16)(VP_HIST_SN0 + i), sn);
			VpW((u16)(VP_HIST_CODE0 + i), icon);
			VpW((u16)(VP_HIST_TIME0 + i * 4 + 0), mo);
			VpW((u16)(VP_HIST_TIME0 + i * 4 + 1), d);
			VpW((u16)(VP_HIST_TIME0 + i * 4 + 2), h);
			VpW((u16)(VP_HIST_TIME0 + i * 4 + 3), mi);
		}
	}
}

void ErrorHistory_ResetPage(void)
{
	s_page = 0;
	ErrorHistoryDisplay();
}

void ErrorHistory_PagePrev(void)
{
	u8 maxp = GetMaxPage();

	if(GetCount() == 0)
	{
		s_page = 0;
		ErrorHistoryDisplay();
		return;
	}
	if(s_page > maxp)
		s_page = maxp;
	if(s_page > 0)
		s_page--;
	ErrorHistoryDisplay();
}

void ErrorHistory_PageNext(void)
{
	u8 maxp;

	if(GetCount() == 0)
	{
		s_page = 0;
		ErrorHistoryDisplay();
		return;
	}
	maxp = GetMaxPage();
	if(s_page < maxp)
		s_page++;
	else
		s_page = maxp;
	ErrorHistoryDisplay();
}

void ClearErrorHistory(void)
{
	u8 i, j;

	for(i = 0; i < ERRORHISTORYNUM; i++)
	{
		for(j = 0; j < 5; j++)
			ErrorHistory[i][j] = 0;
	}
	s_page = 0;
	s_last_code = 0;
	Ready_To_Save();
	ErrorHistoryDisplay();
}

void DecodeErrorHistory(void)
{
	u8 fcode;

	fcode = WireReceivedData1.WireReceive1.ErrorCode;
	if(fcode && fcode != s_last_code)
		ErrorHistory_PushCode(fcode);
	s_last_code = fcode;
}
