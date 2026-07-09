#include "ak.h"
#include "message.h"
#include "timer.h"
#include "app.h"
#include "app_dbg.h"
#include "app_data.h"
#include "app_if.h"
#include "task_list.h"
#include "task_game.h"
#include "task_rf24_if.h"

#include <stdlib.h>
#include <string.h>

/* Game state storage */
static game_state_t game_state = {0};

/* Forward declarations */
static void game_calc_round_result();
static uint8_t game_get_damage(game_action_t action);
static void game_send_action_to_opponent(game_action_t action);
static uint16_t game_calc_crc(const game_rf24_msg_t* msg);

/**
 * @brief Get current game state (for display)
 */
const game_state_t* game_get_state() {
	return &game_state;
}

/**
 * @brief Initialize game state
 */
static void game_init_state() {
	game_state.player_hp = AC_GAME_INIT_HP;
	game_state.opponent_hp = AC_GAME_INIT_HP;
	game_state.current_round = 0;
	game_state.special_cooldown = 0;
	game_state.my_action = GAME_ACTION_IDLE;
	game_state.opponent_action = GAME_ACTION_IDLE;
	game_state.game_result = GAME_RESULT_IDLE;
	game_state.waiting_opponent_action = 0;
	
	APP_DBG_SIG("GAME: Initialized - HP: %d vs %d\n", 
		game_state.player_hp, game_state.opponent_hp);
	
	/* Start first round */
	game_state.current_round = 1;
	timer_set(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT, AC_GAME_ROUND_TIMEOUT_MS, TIMER_ONE_SHOT);
}

/**
 * @brief Calculate simple CRC16 for message validation
 */
static uint16_t game_calc_crc(const game_rf24_msg_t* msg) {
	uint16_t crc = 0xFFFF;
	crc ^= msg->action;
	crc ^= (msg->round_num << 8);
	return crc;
}

/**
 * @brief Send game action via RF24
 */
static void game_send_action_to_opponent(game_action_t action) {
	game_rf24_msg_t game_msg;
	game_msg.action = action;
	game_msg.round_num = game_state.current_round;
	game_msg.crc = game_calc_crc(&game_msg);
	
	/* Create a common message with interface fields set for RF24 routing */
	ak_msg_common_t* common_msg = (ak_msg_common_t*)get_common_msg();
	if (common_msg) {
		/* Set interface fields for routing through RF24 */
		common_msg->msg_header.if_des_type = IF_TYPE_RF24_OPPONENT;   /* Send to opponent */
		common_msg->msg_header.if_des_task_id = AC_TASK_GAME_ID;      /* Destination task is game */
		common_msg->msg_header.if_sig = AC_GAME_RF24_MSG_RECEIVED;    /* Signal on receive */
		common_msg->msg_header.if_src_task_id = AC_TASK_GAME_ID;      /* Source task is game */
		
		/* Copy game message data */
		memcpy(common_msg->data, (uint8_t*)&game_msg, sizeof(game_rf24_msg_t));
		common_msg->len = sizeof(game_rf24_msg_t);
		
		/* Send through interface layer */
		task_post_common_msg(AC_TASK_IF_ID, AC_IF_COMMON_MSG_OUT, 
			common_msg->data, common_msg->len);
		APP_DBG_SIG("GAME: Sent action %d (round %d) via RF24 to device %d\n", 
			action, game_state.current_round, IF_TYPE_RF24_OPPONENT);
	}
}

/**
 * @brief Get damage for an action
 */
static uint8_t game_get_damage(game_action_t action) {
	switch (action) {
	case GAME_ACTION_ATTACK:
		return GAME_ATTACK_DMG_MIN + (rand() % (GAME_ATTACK_DMG_MAX - GAME_ATTACK_DMG_MIN + 1));
	case GAME_ACTION_SPECIAL:
		return GAME_SPECIAL_DMG_MIN + (rand() % (GAME_SPECIAL_DMG_MAX - GAME_SPECIAL_DMG_MIN + 1));
	case GAME_ACTION_DEFEND:
	case GAME_ACTION_IDLE:
	default:
		return 0;
	}
}

/**
 * @brief Resolve round based on both players' actions
 * Action matrix: Special > Attack > Defend > Special (rock-paper-scissors variant)
 * - Special beats Attack
 * - Attack beats Defend
 * - Defend beats Special (counterattack)
 */
static void game_calc_round_result() {
	uint8_t my_damage = 0;
	uint8_t opponent_damage = 0;
	
	APP_DBG_SIG("GAME: Round %d - My action: %d, Opponent action: %d\n",
		game_state.current_round, game_state.my_action, game_state.opponent_action);
	
	/* Determine damage based on action matrix */
	if (game_state.my_action == GAME_ACTION_IDLE || 
		game_state.opponent_action == GAME_ACTION_IDLE) {
		/* If anyone didn't choose, no damage */
		APP_DBG_SIG("GAME: Round timeout - no damage\n");
		goto round_end;
	}
	
	/* Calculate my damage to opponent */
	if (game_state.my_action == GAME_ACTION_ATTACK && 
		game_state.opponent_action == GAME_ACTION_DEFEND) {
		/* Attack beats Defend */
		my_damage = game_get_damage(GAME_ACTION_ATTACK);
		opponent_damage = 0;
	} else if (game_state.my_action == GAME_ACTION_DEFEND && 
			   game_state.opponent_action == GAME_ACTION_SPECIAL) {
		/* Defend beats Special (counterattack) */
		my_damage = game_get_damage(GAME_ACTION_SPECIAL) / 2; /* Reflect half damage */
		opponent_damage = 0;
	} else if (game_state.my_action == GAME_ACTION_SPECIAL && 
			   game_state.opponent_action == GAME_ACTION_ATTACK) {
		/* Special beats Attack */
		my_damage = game_get_damage(GAME_ACTION_SPECIAL);
		opponent_damage = 0;
	} else if (game_state.my_action == game_state.opponent_action) {
		/* Same action = draw, no damage */
		my_damage = 0;
		opponent_damage = 0;
	} else {
		/* Default to rock-paper-scissors logic */
		my_damage = game_get_damage(game_state.my_action);
		opponent_damage = game_get_damage(game_state.opponent_action);
	}
	
	/* Apply damage reduction for Defend */
	if (game_state.my_action == GAME_ACTION_DEFEND) {
		opponent_damage = (opponent_damage * (100 - GAME_DEFEND_REDUCTION)) / 100;
		my_damage = 0;
	}
	if (game_state.opponent_action == GAME_ACTION_DEFEND) {
		my_damage = (my_damage * (100 - GAME_DEFEND_REDUCTION)) / 100;
		opponent_damage = 0;
	}
	
	/* Apply damage */
	if (my_damage > 0) {
		game_state.opponent_hp = (game_state.opponent_hp > my_damage) ? 
									(game_state.opponent_hp - my_damage) : 0;
		APP_DBG_SIG("GAME: You dealt %d damage. Opponent HP: %d\n", my_damage, game_state.opponent_hp);
	}
	if (opponent_damage > 0) {
		game_state.player_hp = (game_state.player_hp > opponent_damage) ? 
								(game_state.player_hp - opponent_damage) : 0;
		APP_DBG_SIG("GAME: Opponent dealt %d damage. Your HP: %d\n", opponent_damage, game_state.player_hp);
	}

round_end:
	/* Update cooldown */
	if (game_state.special_cooldown > 0) {
		game_state.special_cooldown--;
	}
	
	/* Check for game end */
	if (game_state.player_hp == 0) {
		game_state.game_result = GAME_RESULT_YOUR_LOSE;
		APP_DBG_SIG("GAME: You lost!\n");
	} else if (game_state.opponent_hp == 0) {
		game_state.game_result = GAME_RESULT_YOUR_WIN;
		APP_DBG_SIG("GAME: You won!\n");
	} else {
		/* Prepare next round */
		game_state.current_round++;
		game_state.my_action = GAME_ACTION_IDLE;
		game_state.opponent_action = GAME_ACTION_IDLE;
		game_state.waiting_opponent_action = 1;
		timer_set(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT, AC_GAME_ROUND_TIMEOUT_MS, TIMER_ONE_SHOT);
	}
	
	/* Notify display to update */
	task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);
}

/**
 * @brief Main game task handler
 */
void task_game(ak_msg_t* msg) {
	switch (msg->sig) {
	case AC_GAME_INIT: {
		APP_DBG_SIG("AC_GAME_INIT\n");
		game_init_state();
		task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);
	}
		break;

	case AC_GAME_BUTTON_MODE_PRESSED: {
		/* Mode button = Special action */
		APP_DBG_SIG("AC_GAME_BUTTON_MODE_PRESSED\n");
		
		if (game_state.game_result != GAME_RESULT_IDLE) {
			/* Game over, Mode button restarts */
			game_init_state();
			break;
		}
		
		if (game_state.my_action != GAME_ACTION_IDLE) {
			/* Already selected action */
			break;
		}
		
		if (game_state.special_cooldown > 0) {
			APP_DBG_SIG("GAME: Special still on cooldown (%d)\n", game_state.special_cooldown);
			break;
		}
		
		game_state.my_action = GAME_ACTION_SPECIAL;
		game_state.special_cooldown = AC_GAME_SPECIAL_COOLDOWN_ROUNDS;
		game_send_action_to_opponent(GAME_ACTION_SPECIAL);
		
		/* Wait for opponent or timeout */
		if (!game_state.waiting_opponent_action) {
			game_state.waiting_opponent_action = 1;
			timer_set(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT, AC_GAME_ROUND_TIMEOUT_MS, TIMER_ONE_SHOT);
		}
	}
		break;

	case AC_GAME_BUTTON_UP_PRESSED: {
		/* Up button = Attack action */
		APP_DBG_SIG("AC_GAME_BUTTON_UP_PRESSED\n");
		
		if (game_state.game_result != GAME_RESULT_IDLE) {
			/* Game over, Up button restarts */
			game_init_state();
			break;
		}
		
		if (game_state.my_action != GAME_ACTION_IDLE) {
			/* Already selected action */
			break;
		}
		
		game_state.my_action = GAME_ACTION_ATTACK;
		game_send_action_to_opponent(GAME_ACTION_ATTACK);
		
		/* Wait for opponent or timeout */
		if (!game_state.waiting_opponent_action) {
			game_state.waiting_opponent_action = 1;
			timer_set(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT, AC_GAME_ROUND_TIMEOUT_MS, TIMER_ONE_SHOT);
		}
	}
		break;

	case AC_GAME_BUTTON_DOWN_PRESSED: {
		/* Down button = Defend action */
		APP_DBG_SIG("AC_GAME_BUTTON_DOWN_PRESSED\n");
		
		if (game_state.game_result != GAME_RESULT_IDLE) {
			/* Game over, Down button restarts */
			game_init_state();
			break;
		}
		
		if (game_state.my_action != GAME_ACTION_IDLE) {
			/* Already selected action */
			break;
		}
		
		game_state.my_action = GAME_ACTION_DEFEND;
		game_send_action_to_opponent(GAME_ACTION_DEFEND);
		
		/* Wait for opponent or timeout */
		if (!game_state.waiting_opponent_action) {
			game_state.waiting_opponent_action = 1;
			timer_set(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT, AC_GAME_ROUND_TIMEOUT_MS, TIMER_ONE_SHOT);
		}
	}
		break;

	case AC_GAME_ROUND_TIMEOUT: {
		APP_DBG_SIG("AC_GAME_ROUND_TIMEOUT\n");
		timer_remove_attr(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT);
		
		if (game_state.waiting_opponent_action && game_state.opponent_action == GAME_ACTION_IDLE) {
			/* Opponent didn't respond in time - treat as idle */
			APP_DBG_SIG("GAME: Opponent timeout\n");
		}
		
		game_calc_round_result();
	}
		break;

	case AC_GAME_RF24_MSG_RECEIVED: {
		APP_DBG_SIG("AC_GAME_RF24_MSG_RECEIVED\n");
		
		/* Message is common message with data */
		if (get_msg_type(msg) == (AK_MSG_TYPE_MASK & (msg->ref_count))) {
			ak_msg_common_t* common_msg = (ak_msg_common_t*)msg;
			game_rf24_msg_t* game_msg = (game_rf24_msg_t*)common_msg->data;
			
			/* Validate message length */
			if (common_msg->len != sizeof(game_rf24_msg_t)) {
				APP_DBG("[Game] Invalid message length\n");
				break;
			}
			
			/* Validate CRC */
			uint16_t calc_crc = game_calc_crc(game_msg);
			if (calc_crc != game_msg->crc) {
				APP_DBG("[Game] CRC mismatch, dropping packet\n");
				break;
			}
			
			game_state.opponent_action = (game_action_t)game_msg->action;
			APP_DBG_SIG("GAME: Received opponent action: %d\n", game_state.opponent_action);
			
			/* If we already selected an action and waiting, calculate result */
			if (game_state.my_action != GAME_ACTION_IDLE && 
				game_state.opponent_action != GAME_ACTION_IDLE) {
				timer_remove_attr(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT);
				game_calc_round_result();
			}
		}
	}
		break;

	case AC_GAME_DISPLAY_UPDATE: {
		/* Periodic display update */
		task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);
	}
		break;

	default:
		break;
	}
}
