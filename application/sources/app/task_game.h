#ifndef __TASK_GAME_H__
#define __TASK_GAME_H__

#include <stdint.h>

/* Game action types */
typedef enum {
	GAME_ACTION_IDLE = 0,
	GAME_ACTION_ATTACK = 1,		/* Up button */
	GAME_ACTION_DEFEND = 2,		/* Down button */
	GAME_ACTION_SPECIAL = 3,	/* Mode button */
} game_action_t;

/* Game result types */
typedef enum {
	GAME_RESULT_IDLE,
	GAME_RESULT_YOUR_WIN,
	GAME_RESULT_YOUR_LOSE,
	GAME_RESULT_DRAW,
} game_result_t;

/* Game damage values */
#define GAME_ATTACK_DMG_MIN		(15)
#define GAME_ATTACK_DMG_MAX		(25)
#define GAME_SPECIAL_DMG_MIN	(30)
#define GAME_SPECIAL_DMG_MAX	(40)
#define GAME_DEFEND_REDUCTION	(75) /* 75% damage reduction */

/* Game RF24 message format */
typedef struct {
	uint8_t action;			/* game_action_t */
	uint8_t round_num;
	uint16_t crc;			/* Simple CRC for data integrity */
} game_rf24_msg_t;

/* Game state structure */
typedef struct {
	uint8_t player_hp;
	uint8_t opponent_hp;
	uint8_t current_round;
	uint8_t special_cooldown;		/* Countdown to next special available */
	game_action_t my_action;
	game_action_t opponent_action;
	uint32_t round_start_time_ms;
	game_result_t game_result;
	uint8_t waiting_opponent_action;
} game_state_t;

void task_game(ak_msg_t*);
const game_state_t* game_get_state();

#endif // __TASK_GAME_H__
