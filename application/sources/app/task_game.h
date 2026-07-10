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

/* Game flow phase - drives which sub-screen/controls are active.
 * ROLE_SELECT and CONNECTING gate the match on requirement "both boards ready";
 * RECONNECTING pauses an in-progress match until the handshake succeeds again.
 */
typedef enum {
	GAME_PHASE_ROLE_SELECT = 0,
	GAME_PHASE_CONNECTING,
	GAME_PHASE_PLAYING,		/* game_result != GAME_RESULT_IDLE means the match just ended */
	GAME_PHASE_RECONNECTING,
} game_phase_t;

/* Game RF24 control message types (carried in game_rf24_msg_t.msg_type) */
typedef enum {
	GAME_MSG_HELLO = 0,		/* handshake request, sent while (re)connecting */
	GAME_MSG_HELLO_ACK,		/* handshake reply */
	GAME_MSG_ACTION,			/* in-round action */
	GAME_MSG_KEEPALIVE,		/* periodic liveness beacon while playing */
} game_msg_type_t;

/* Game damage values */
#define GAME_ATTACK_DMG_MIN		(15)
#define GAME_ATTACK_DMG_MAX		(25)
#define GAME_SPECIAL_DMG_MIN	(30)
#define GAME_SPECIAL_DMG_MAX	(40)
#define GAME_DEFEND_REDUCTION	(75) /* 75% damage reduction */

/* Game RF24 message format */
typedef struct {
	uint8_t msg_type;		/* game_msg_type_t */
	uint8_t action;			/* game_action_t, valid when msg_type == GAME_MSG_ACTION */
	uint8_t round_num;
	uint16_t crc;			/* Simple CRC for data integrity */
} game_rf24_msg_t;

/* Game state structure */
typedef struct {
	uint8_t active;					/* game screen currently entered */
	game_phase_t phase;

	uint8_t selected_role;			/* role currently highlighted on the setting screen */
	uint8_t my_role;					/* confirmed local RF24 role (IF_TYPE_RF24_AC/GW) */
	uint8_t opponent_role;			/* confirmed opponent RF24 role */

	uint8_t peer_seen;				/* handshake: received HELLO from opponent */
	uint8_t acked_by_peer;			/* handshake: received HELLO_ACK from opponent */
	uint8_t link_lost_ticks;			/* consecutive missed liveness checks while playing */
	uint8_t anim_tick;				/* drives the connecting/reconnecting animation */
	uint16_t hello_backoff_ms;		/* next handshake ping delay (grows while no peer answers) */

	uint8_t player_hp;
	uint8_t opponent_hp;
	uint8_t current_round;
	uint8_t special_cooldown;		/* Countdown to next special available */
	game_action_t my_action;
	game_action_t opponent_action;
	game_result_t game_result;
	uint8_t waiting_opponent_action;
} game_state_t;

void task_game(ak_msg_t*);
const game_state_t* game_get_state();

#endif // __TASK_GAME_H__
