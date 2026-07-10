#ifndef __APP_DATA_H__
#define __APP_DATA_H__

#include <stdint.h>

#include "sys_boot.h"
#include "sys_dbg.h"
#include "app.h"
#include "buzzer.h"

#if defined (TASK_MBMASTER_EN)
#include "mbport.h"
#include "mbm.h"
#include "common/mbportlayer.h"
#endif

/******************************************************************************
* IF Type
*******************************************************************************/
/** RF24 interface for modules
 *
*/
#define IF_TYPE_RF24_MIN					(0)
#define IF_TYPE_RF24_GW						(0)
#define IF_TYPE_RF24_AC						(1)
#define IF_TYPE_RF24_MAX					(99)

/* Both boards run the identical firmware image, so which physical role
 * ("ME" vs "OPPONENT") this board plays is picked at runtime from the
 * game's setting screen instead of being fixed at compile time.
 */
#define APP_RF24_ROLE_UNSET				(0xFF)

#ifdef __cplusplus
extern "C" {
#endif

extern void app_role_set_me(uint8_t role);			/* role: IF_TYPE_RF24_AC or IF_TYPE_RF24_GW */
extern uint8_t app_role_get_me();						/* APP_RF24_ROLE_UNSET until selected */
extern uint8_t app_role_get_opponent();
extern uint8_t app_role_is_selected();

#ifdef __cplusplus
}
#endif

/** APP interface, communication via socket interface
 *
 */
#define IF_TYPE_APP_MIN						(100)
#define IF_TYPE_APP_GW						(100)
#define IF_TYPE_APP_GI						(101)
#define IF_TYPE_APP_MAX						(119)

/** UART interface
 *
 */
#define IF_TYPE_UART_GW_MIN					(120)
#define IF_TYPE_UART_GW						(120)
#define IF_TYPE_UART_AC						(121)
#define IF_TYPE_UART_GW_MAX					(140)


typedef struct {
	uint8_t is_power_on_reset;
} boot_app_share_data_t;

/******************************************************************************
* RS485-MODBUS
*******************************************************************************/
#if defined (TASK_MBMASTER_EN)
extern xMBHandle xMBMMaster;
#endif

#endif //__APP_DATA_H__
