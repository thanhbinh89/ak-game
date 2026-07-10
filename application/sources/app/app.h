/**
 ******************************************************************************
 * @author: GaoKong
 * @date:   13/08/2016
 ******************************************************************************
**/

#ifndef __APP_H__
#define __APP_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include "ak.h"
#if defined (IF_NETWORK_NRF24_EN)
#include "nrf_nwk_sig.h"
#endif

#include "app_if.h"
#include "app_eeprom.h"
#include "app_data.h"

/*****************************************************************************/
/* SYSTEM task define
 */
/*****************************************************************************/
/* define timer */
/* define signal */
enum {
	SYSTEM_AK_FLASH_UPDATE_REQ = AK_USER_DEFINE_SIG,
};

/*****************************************************************************/
/* FIRMWARE task define
 */
/*****************************************************************************/
/* define timer */
#define FW_PACKED_TIMEOUT_INTERVAL			(5000)
#define FW_UPDATE_REQ_INTERVAL				(5000)

/* define signal */
enum {
	FW_CRENT_APP_FW_INFO_REQ = AK_USER_DEFINE_SIG,
	FW_CRENT_BOOT_FW_INFO_REQ,
	FW_UPDATE_REQ,
	FW_UPDATE_SM_OK,
	FW_TRANSFER_REQ,
	FW_INTERNAL_UPDATE_APP_RES_OK,
	FW_INTERNAL_UPDATE_BOOT_RES_OK,
	FW_SAFE_MODE_RES_OK,
	FW_UPDATE_SM_BUSY,
	FW_PACKED_TIMEOUT,
	FW_CHECKING_REQ
};

/*****************************************************************************/
/*  LIFE task define
 */
/*****************************************************************************/
/* define timer */
#define AC_LIFE_TASK_TIMER_LED_LIFE_INTERVAL		(1000)

/* define signal */
enum {
	AC_LIFE_SYSTEM_CHECK = AK_USER_DEFINE_SIG,
};

/*****************************************************************************/
/*  SHELL task define
 */
/*****************************************************************************/
/* define timer */

/* define signal */
enum {
	AC_SHELL_LOGIN_CMD = AK_USER_DEFINE_SIG,
	AC_SHELL_REMOTE_CMD,
};

/*****************************************************************************/
/*  RF24 task define
 */
/*****************************************************************************/
/* private define */
/* define timer */
/* define signal */
enum {
	AC_RF24_IF_INIT_NETWORK = AK_USER_DEFINE_SIG,
	AC_RF24_IF_PURE_MSG_OUT,
	AC_RF24_IF_COMMON_MSG_OUT,
	AC_RF24_IF_PURE_MSG_IN,
	AC_RF24_IF_COMMON_MSG_IN,
};

/*****************************************************************************/
/* IF task define
 */
/*****************************************************************************/
/* define timer */
/* define signal */
enum {
	AC_IF_PURE_MSG_IN = AK_USER_DEFINE_SIG,
	AC_IF_PURE_MSG_OUT,
	AC_IF_COMMON_MSG_IN,
	AC_IF_COMMON_MSG_OUT,
	AC_IF_DYNAMIC_MSG_IN,
	AC_IF_DYNAMIC_MSG_OUT,
};

/*****************************************************************************/
/* UART_IF task define
 */
/*****************************************************************************/
/* timer signal */
/* define signal */

enum {
	AC_UART_IF_INIT = AK_USER_DEFINE_SIG,
	AC_UART_IF_PURE_MSG_OUT,
	AC_UART_IF_COMMON_MSG_OUT,
	AC_UART_IF_DYNAMIC_MSG_OUT,
	AC_UART_IF_PURE_MSG_IN,
	AC_UART_IF_COMMON_MSG_IN,
	AC_UART_IF_DYNAMIC_MSG_IN,
};

/*****************************************************************************/
/*  LIFE task define
 */
/*****************************************************************************/
/* define timer */
#define AC_DISPLAY_INITIAL_INTERVAL									(100)
#define AC_DISPLAY_STARTUP_INTERVAL									(2000)
#define AC_DISPLAY_LOGO_INTERVAL									(10000)
#define AC_DISPLAY_SHOW_IDLE_BALL_MOVING_UPDATE_INTERAL				(150)
#define AC_DISPLAY_SHOW_MERRY_CHRISTMAS_SNOW_MOVING_UPDATE_INTERAL	(150)
#define AC_DISPLAY_SHOW_MERRY_CHRISTMAS_SLEEP_INTERVAL				(15000)
#define AC_DISPLAY_SHOW_MODBUS_PULL_INTERVAL						(1500)
#define AC_DISPLAY_SHOW_MODBUS_PULL_SLEEP_INTERVAL					(30000)
#define AC_DISPLAY_MINIMUM_SCREEN_RENDER_INTERVAL_MS				(50) /* 50ms => Max 20 FPS */
#define AC_DISPLAY_IDLE_INTERVAL									(60000)
#define AC_DISPLAY_WELCOME_TEXT_ANIM_TICK_INTERVAL					(120)

/* define signal */
enum {
	AC_DISPLAY_RENDER_SCREEN = AK_SYS_DEFINE_SIG,
	AC_DISPLAY_INITIAL = AK_USER_DEFINE_SIG,
	AC_DISPLAY_BUTON_MODE_PRESSED,
	AC_DISPLAY_BUTON_UP_PRESSED,
	AC_DISPLAY_BUTON_DOWN_PRESSED,
	AC_DISPLAY_SHOW_IDLE,
	AC_DISPLAY_SHOW_IDLE_UPDATE,
	AC_DISPLAY_SHOW_FW_UPDATE,
	AC_DISPLAY_SHOW_FW_UPDATE_ERR,
};

/*****************************************************************************/
/*  GAME task define
 */
/*****************************************************************************/
/* define timer */
#define AC_GAME_ROUND_TIMEOUT_MS				(3000)
#define AC_GAME_DISPLAY_UPDATE_MS				(100)
#define AC_GAME_INIT_HP							(100)
#define AC_GAME_SPECIAL_COOLDOWN_ROUNDS			(2)
/* Handshake ping while (re)connecting backs off exponentially instead of a
 * fixed fast period: the nRF24 network PDU pool is only 3 slots
 * (networks/rf_protocols/rf24/nwk/nrf_config.h - NOT app-owned, do not
 * lower this rate below what the pool can drain without asking first),
 * so pinging into the void at a constant fast rate while waiting alone for
 * a peer that hasn't shown up yet exhausts it (FATAL NWK_PDU 0x01). */
#define AC_GAME_HELLO_TICK_MIN_MS				(800)
#define AC_GAME_HELLO_TICK_MAX_MS				(4000)
#define AC_GAME_LIVENESS_CHECK_MS				(2500)	/* keepalive/liveness check period while playing */
#define AC_GAME_LINK_LOST_TICKS					(4)		/* missed liveness checks before link is declared lost */
/* Gap between requesting AC_RF24_IF_INIT_NETWORK and sending the first real
 * RF message. Confirmed via a captured on-device FATAL + memory-at-fatal-time
 * dump: sending immediately after requesting init races the async PHY bring
 * up chain (nrf_phy.cpp AC_RF24_PHY_INIT has a blocking ~100ms hardware
 * power-up sequence buried a few message-hops downstream) - the send's MAC
 * state got stuck forever with its retry counters at 0 (no completion IRQ
 * ever arrived, not even once), exhausting the tiny 3-slot nRF24 PDU pool
 * after just 3 such stuck sends. This margin is well above that ~100ms. */
#define AC_GAME_NETWORK_SETTLE_MS				(300)

/* define signal */
enum {
	AC_GAME_INIT = AK_USER_DEFINE_SIG,	/* enter the game screen -> role select */
	AC_GAME_EXIT,							/* leaving the game screen */
	AC_GAME_BUTTON_MODE_PRESSED,
	AC_GAME_BUTTON_UP_PRESSED,
	AC_GAME_BUTTON_DOWN_PRESSED,
	AC_GAME_ROUND_TIMEOUT,
	AC_GAME_DISPLAY_UPDATE,
	AC_GAME_RF24_MSG_RECEIVED,
	AC_GAME_HELLO_TICK,
	AC_GAME_LIVENESS_CHECK,
	AC_GAME_NETWORK_SETTLE,
};

/*****************************************************************************/
/*  ZIGBEE task define
 */
/*****************************************************************************/
/* define timer */
/* define signal */
enum {
	AC_ZIGBEE_INIT = AK_USER_DEFINE_SIG,
	AC_ZIGBEE_FORCE_START_COODINATOR,
	AC_ZIGBEE_START_COODINATOR,
	AC_ZIGBEE_PERMIT_JOINING_REQ,
	AC_ZIGBEE_ZCL_CMD_HANDLER
};

/*****************************************************************************/
/* DBG task define
 */
/*****************************************************************************/
/* define timer */
/* define signal */
enum {
	AC_DBG_TEST_1 = AK_USER_DEFINE_SIG,
};

/*****************************************************************************/
/*  app function declare
 */
/*****************************************************************************/
#define APP_MAGIC_NUMBER	0xAABBCCDD
#define APP_VER				{0, 0, 0, 3}

typedef struct {
	uint32_t magic_number;
	uint8_t version[4];
} app_info_t;

extern const app_info_t app_info;

extern void* app_get_boot_share_data();
extern int  main_app();

#ifdef __cplusplus
}
#endif

#endif //__APP_H__
