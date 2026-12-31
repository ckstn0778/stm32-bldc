#ifndef DEBUG_H
#define DEBUG_H

#include <stdint.h>
#include <stdarg.h>

int USB_DebugPrintf(const char *fmt, ...);

void USB_DebugTask(void);

void USB_Debug_TxCompleteCallback(void);

void USB_Debug_SetHostReady(uint8_t ready);

#endif /* DEBUG_H */