#ifndef __WIFI_DP_FAULT_H__
#define __WIFI_DP_FAULT_H__

#include "sys.h"

#define WIFI_DP_FAULT_MAX		66

/* dp109：值 0=无故障，1~66 对应 E01~E66；返回 ROM 字符串（勿修改） */
char code *WifiDp_FaultText(u8 fcode);

#endif
