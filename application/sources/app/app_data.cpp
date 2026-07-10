#include "app_data.h"

/* global modbus object */
#if defined (TASK_MBMASTER_EN)
xMBHandle xMBMMaster;
#endif

/* Runtime RF24 role for the game (selected on the setting screen) */
static uint8_t app_my_role = APP_RF24_ROLE_UNSET;

void app_role_set_me(uint8_t role) {
	app_my_role = role;
}

uint8_t app_role_get_me() {
	return app_my_role;
}

uint8_t app_role_get_opponent() {
	return (app_my_role == IF_TYPE_RF24_AC) ? IF_TYPE_RF24_GW : IF_TYPE_RF24_AC;
}

uint8_t app_role_is_selected() {
	return app_my_role != APP_RF24_ROLE_UNSET;
}
