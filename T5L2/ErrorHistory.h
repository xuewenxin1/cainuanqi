#ifndef __ERRORHISTORY_H__
#define __ERRORHISTORY_H__

#include "sys.h"

#ifndef ERRORHISTORYNUM
#define ERRORHISTORYNUM	100
#endif

/* 每条：月 日 时 分 故障码(1~66)；Flash 按 4 字节打包 */
extern u8 xdata ErrorHistory[ERRORHISTORYNUM][5];

void DecodeErrorHistory(void);
void ErrorHistoryDisplay(void);
void ClearErrorHistory(void);
void ErrorHistory_ResetPage(void);
void ErrorHistory_PagePrev(void);
void ErrorHistory_PageNext(void);
void ErrorHistory_PushCode(u8 fcode);

/* 掉电：打包写入 / 读出（len 单位：字，固定 200） */
#define ERRORHISTORY_FLASH_WORDS	(ERRORHISTORYNUM * 2)
void ErrorHistory_FlashWrite(u16 vp_addr);
void ErrorHistory_FlashRead(u16 vp_addr);

#endif
