Code Banking 布局（备用；当前工程已关闭 useCB=0）

COMMON : main / sys / uart / wirecommunicate / wifi_dp / mcu_api / system
Bank2  : control
Bank3  : rtc
Bank5  : protocol / wifi_dp_fault
Bank6  : ErrorHistory

启用步骤
  1. uvproj：useCB=1、cBanks=8、useL251=1；加入 L51_BANK.A51
  2. STARTUP_M5.A51：#if 1 打开 ?B_SWITCH0
  3. 按上表给 Group 设 BankNo

按键约定
  模式保存 230B；模式取消/返回 2003；静音取消 3018
  时间保存：屏写 009C=5AA5
