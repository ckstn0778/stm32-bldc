#include "debug.h"

#include "usb_device.h"
#include "usbd_cdc_if.h"

/* Ring Buffer 설정 */
#define DEBUG_RB_SIZE       1024U
#define DEBUG_RB_MASK       (DEBUG_RB_SIZE - 1U)

/* 문자열 포맷팅 임시 버퍼 */
#define DEBUG_FORMAT_SIZE   160U

/* USB 전송 버퍼 */
#define DEBUG_TX_SIZE       64U

#if ((DEBUG_RB_SIZE & (DEBUG_RB_SIZE - 1U)) != 0U)
#error "DEBUG_RB_SIZE must be a power of two"
#endif

/* Ring Buffer */
static uint8_t ring_buffer[DEBUG_RB_SIZE];

static volatile uint32_t head = 0U;
static volatile uint32_t tail = 0U;

/* USB TX Buffer */
static uint8_t usb_tx_buffer[DEBUG_TX_SIZE];

/* USB 전송 상태 */
static volatile uint8_t usb_tx_busy = 0U;

/* 로그 유실 횟수 */
static volatile uint32_t dropped_messages = 0U;

/* PC 터미널의 연결 상태 */
static volatile uint8_t usb_host_ready = 0U;

extern USBD_HandleTypeDef hUsbDeviceFS;

/*--------------------------------------------------
 * USB_DebugPrintf
 *
 * printf 형식으로 로그를 생성하고
 * Ring Buffer에 저장
 *--------------------------------------------------*/
 int USB_DebugPrintf(const char *fmt, ...)
{
    char temp_buffer[DEBUG_FORMAT_SIZE];

    va_list args;

    va_start(args, fmt);

    int formatted_len = vsnprintf(
        temp_buffer,
        sizeof(temp_buffer),
        fmt,
        args
    );

    va_end(args);

    if (formatted_len < 0)
    {
        return -1;
    }

    /* 임시 버퍼 크기에 맞게 길이 제한 */
    uint32_t len = (formatted_len >= DEBUG_FORMAT_SIZE)
                 ? (DEBUG_FORMAT_SIZE - 1U)
                 : (uint32_t)formatted_len;

    if (len == 0U)
    {
        return 0;
    }

    uint32_t current_head = head;
    uint32_t current_tail = tail;

    /* 현재 사용 중인 공간 */
    uint32_t used = current_head - current_tail;

    /* Ring Buffer 공간 부족 확인 */
    if ((used > DEBUG_RB_SIZE) ||
        (len > (DEBUG_RB_SIZE - used)))
    {
        dropped_messages++;
        return -1;
    }

    /* 데이터 저장 */
    for (uint32_t i = 0U; i < len; i++)
    {
        ring_buffer[(current_head + i) & DEBUG_RB_MASK]
            = (uint8_t)temp_buffer[i];
    }

    /* 데이터 저장 완료 후 Head 갱신 */
    __DMB();

    head = current_head + len;

    return (int)len;
}


/*--------------------------------------------------
 * USB_DebugTask
 *
 * Ring Buffer의 데이터를 USB로 전송
 *--------------------------------------------------*/
void USB_DebugTask(void)
{
    /* USB Enumeration 완료 확인 */
    if (hUsbDeviceFS.dev_state != USBD_STATE_CONFIGURED)
    {
        return;
    }

    /* Serial Monitor가 준비되었는지 확인 */
    if (usb_host_ready == 0U)
    {
        return;
    }

    /* 이전 USB 전송이 완료되지 않았다면 대기 */
    if (usb_tx_busy != 0U)
    {
        return;
    }

    uint32_t current_head = head;

    __DMB();

    uint32_t current_tail = tail;

    uint32_t available = current_head - current_tail;

    if (available == 0U)
    {
        return;
    }

    /* 한 번에 최대 DEBUG_TX_SIZE만큼 전송 */
    uint32_t len = (available > DEBUG_TX_SIZE)
                 ? DEBUG_TX_SIZE
                 : available;

    /* Ring Buffer -> USB TX Buffer 복사 */
    for (uint32_t i = 0U; i < len; i++)
    {
        usb_tx_buffer[i] =
            ring_buffer[(current_tail + i) & DEBUG_RB_MASK];
    }

    /* 전송 시작 준비 */
    usb_tx_busy = 1U;

    __DMB();

    uint8_t result = CDC_Transmit_FS(
        usb_tx_buffer,
        (uint16_t)len
    );

    if (result == USBD_OK)
    {
        /*
         * 데이터가 USB 전송 요청에 정상적으로 접수됨.
         * USB TX Buffer에 별도 복사했으므로
         * Ring Buffer 공간은 반환해도 됨.
         */
        __DMB();

        tail = current_tail + len;
    }
    else
    {
        /*
         * USBD_BUSY 또는 기타 오류:
         * Ring Buffer의 데이터는 유지하고
         * 다음 Task 실행에서 재시도
         */
        usb_tx_busy = 0U;
    }
}


/*--------------------------------------------------
 * USB_Debug_TxCompleteCallback
 *
 * USB 전송 완료 시 호출
 *--------------------------------------------------*/
void USB_Debug_TxCompleteCallback(void)
{
    usb_tx_busy = 0U;
}

/*--------------------------------------------------
 * USB_Debug_SetHostReady
 *
 * PC 터미널의 연결 상태 변경 함수
 *--------------------------------------------------*/
void USB_Debug_SetHostReady(uint8_t ready)
{
    usb_host_ready = ready;
}