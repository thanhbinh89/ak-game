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
static void game_battle_init();
static void game_begin_handshake();
static void game_confirm_role(uint8_t role);
static void game_enter_reconnecting();
static void game_try_complete_handshake();
static void game_calc_round_result();
static uint8_t game_get_damage(game_action_t action);
static void game_send_control_msg(game_msg_type_t type, game_action_t action);
static uint16_t game_calc_crc(const game_rf24_msg_t* msg);

/**
 * @brief Get current game state (for display)
 */
const game_state_t* game_get_state() {
	return &game_state;
}

/**
 * @brief Calculate simple checksum for message validation
 */
static uint16_t game_calc_crc(const game_rf24_msg_t* msg) {
	uint16_t crc = 0xFFFF;
	crc ^= msg->msg_type;
	crc ^= (msg->action << 4);
	crc ^= (msg->round_num << 8);
	return crc;
}

/**
 * @brief Send a game control/action message to the opponent via RF24.
 *
 * Builds the message on a message obtained from the common pool and posts
 * that SAME message object to AC_TASK_IF_ID (matching the pattern used by
 * task_fw.cpp). Routing (if_des_type/if_des_task_id/if_sig) only survives if
 * it is set directly on the message that is actually posted - going through
 * task_post_common_msg() here would allocate a second message and silently
 * drop the routing fields while leaking the first one from the pool.
 */
static void game_send_control_msg(game_msg_type_t type, game_action_t action) {
	game_rf24_msg_t game_msg;
	game_msg.msg_type = (uint8_t)type;
	game_msg.action = (uint8_t)action;
	game_msg.round_num = game_state.current_round;
	game_msg.crc = game_calc_crc(&game_msg);

	ak_msg_t* s_msg = get_common_msg();
	set_data_common_msg(s_msg, (uint8_t*)&game_msg, sizeof(game_msg));

	set_if_des_type(s_msg, game_state.opponent_role);
	set_if_des_task_id(s_msg, AC_TASK_GAME_ID);
	set_if_sig(s_msg, AC_GAME_RF24_MSG_RECEIVED);

	set_msg_sig(s_msg, AC_IF_COMMON_MSG_OUT);
	task_post(AC_TASK_IF_ID, s_msg);

	APP_DBG_SIG("GAME: Sent msg_type %d action %d (round %d) to role %d\n",
		type, action, game_state.current_round, game_state.opponent_role);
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
 * @brief Reset handshake bookkeeping (not the radio, not the phase - callers
 * set game_state.phase themselves right before/after this).
 */
static void game_reset_handshake_bookkeeping() {
	game_state.peer_seen = 0;
	game_state.acked_by_peer = 0;
	game_state.link_lost_ticks = 0;
	game_state.anim_tick = 0;
	game_state.hello_backoff_ms = AC_GAME_HELLO_TICK_MIN_MS;

	timer_remove_attr(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT);
	timer_remove_attr(AC_TASK_GAME_ID, AC_GAME_LIVENESS_CHECK);
}

/**
 * @brief Arm the handshake ping timer and send the first HELLO right now.
 * Pure software + one real RF send - only call this once the radio is
 * actually known to be up (see game_confirm_role()'s settle delay below).
 */
static void game_send_first_hello() {
	timer_set(AC_TASK_GAME_ID, AC_GAME_HELLO_TICK, AC_GAME_HELLO_TICK_MIN_MS, TIMER_ONE_SHOT);
	game_send_control_msg(GAME_MSG_HELLO, GAME_ACTION_IDLE);
	task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);
}

/**
 * @brief (Re)start the handshake ping loop with the opponent. Pure software:
 * does not touch the radio hardware, so it is safe to call repeatedly (game
 * over rematch, re-entering the game screen with a role already picked,
 * mid-match reconnect) - the radio is already known to be up by then.
 *
 * The ping is a one-shot timer that re-arms itself with a growing delay
 * (see AC_GAME_HELLO_TICK below) instead of a fixed fast TIMER_PERIODIC.
 * Confirmed via a captured on-device FATAL log (fatal l / fatal m): pinging
 * at a constant fast rate while waiting alone for a peer that isn't there
 * yet exhausts the nRF24 network PDU pool - it is only 3 slots
 * (networks/rf_protocols/rf24/nwk/nrf_config.h:NRF_NWK_MSG_POOL_SIZE, shared
 * by TX and RX, not app-owned) - which FATALs as NWK_PDU 0x01. Backing off
 * keeps a fast response when the peer answers quickly while bounding traffic
 * during a long, unanswered wait.
 */
static void game_begin_handshake() {
	game_state.phase = GAME_PHASE_CONNECTING;
	game_reset_handshake_bookkeeping();
	game_send_first_hello();
}

/**
 * @brief Confirm the local RF24 role and bring the radio up. Only ever runs
 * once per boot (see AC_GAME_INIT's app_role_is_selected() guard) - the
 * nRF24 PHY driver does a hardware bring-up (GPIO/SPI1 config + radio
 * power-up) that this driver is not designed to have re-run while the
 * system is already live.
 *
 * The first HELLO is delayed by AC_GAME_NETWORK_SETTLE_MS instead of being
 * sent immediately: AC_RF24_IF_INIT_NETWORK only *queues* the PHY/MAC/NWK
 * bring-up chain, which includes a blocking ~100ms hardware delay a few
 * message-hops downstream (nrf_phy.cpp, AC_RF24_PHY_INIT). Sending right
 * away raced ahead of that - confirmed via a captured FATAL + memory-at-
 * fatal-time dump showing the send's MAC state stuck forever with its retry
 * counters still at 0 (no completion IRQ ever arrived, not even once),
 * which exhausted the tiny 3-slot PDU pool after just 3 such stuck sends.
 */
static void game_confirm_role(uint8_t role) {
	app_role_set_me(role);
	game_state.my_role = role;
	game_state.opponent_role = app_role_get_opponent();

	game_state.phase = GAME_PHASE_CONNECTING;
	game_reset_handshake_bookkeeping();

	task_post_pure_msg(AC_TASK_RF24_IF_ID, AC_RF24_IF_INIT_NETWORK);
	timer_set(AC_TASK_GAME_ID, AC_GAME_NETWORK_SETTLE, AC_GAME_NETWORK_SETTLE_MS, TIMER_ONE_SHOT);

	task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);
}

/**
 * @brief Link to the opponent was lost mid-match: pause the round and re-run
 * the handshake without touching HP/round/cooldown, so the match can resume
 * where it left off once both boards see each other again.
 */
static void game_enter_reconnecting() {
	if (game_state.phase != GAME_PHASE_PLAYING) {
		return;
	}

	APP_DBG_SIG("GAME: Link lost, waiting for handshake to resume\n");

	game_begin_handshake();
	game_state.phase = GAME_PHASE_RECONNECTING;
}

/**
 * @brief Once both boards have seen each other's HELLO, the link is up:
 * either start a fresh battle (from CONNECTING) or resume the paused one
 * (from RECONNECTING).
 */
static void game_try_complete_handshake() {
	if (game_state.phase != GAME_PHASE_CONNECTING && game_state.phase != GAME_PHASE_RECONNECTING) {
		return;
	}
	if (!(game_state.peer_seen && game_state.acked_by_peer)) {
		return;
	}

	bool resuming = (game_state.phase == GAME_PHASE_RECONNECTING);

	timer_remove_attr(AC_TASK_GAME_ID, AC_GAME_HELLO_TICK);
	game_state.phase = GAME_PHASE_PLAYING;
	game_state.link_lost_ticks = 0;

	if (resuming) {
		APP_DBG_SIG("GAME: Handshake OK, resuming match at round %d\n", game_state.current_round);
		game_state.my_action = GAME_ACTION_IDLE;
		game_state.opponent_action = GAME_ACTION_IDLE;
		game_state.waiting_opponent_action = 0;
		timer_set(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT, AC_GAME_ROUND_TIMEOUT_MS, TIMER_ONE_SHOT);
	}
	else {
		game_battle_init();
	}

	timer_set(AC_TASK_GAME_ID, AC_GAME_LIVENESS_CHECK, AC_GAME_LIVENESS_CHECK_MS, TIMER_PERIODIC);
	task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);
}

/**
 * @brief Reset HP/round/cooldown for a fresh battle. Only called once both
 * boards are confirmed connected.
 */
static void game_battle_init() {
	game_state.player_hp = AC_GAME_INIT_HP;
	game_state.opponent_hp = AC_GAME_INIT_HP;
	game_state.current_round = 1;
	game_state.special_cooldown = 0;
	game_state.my_action = GAME_ACTION_IDLE;
	game_state.opponent_action = GAME_ACTION_IDLE;
	game_state.game_result = GAME_RESULT_IDLE;
	game_state.waiting_opponent_action = 0;

	APP_DBG_SIG("GAME: Battle start - HP: %d vs %d\n",
		game_state.player_hp, game_state.opponent_hp);

	timer_set(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT, AC_GAME_ROUND_TIMEOUT_MS, TIMER_ONE_SHOT);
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
		/* Entering the game screen: role select only the first time this boot -
		 * the radio can only be brought up once (see game_confirm_role()), so
		 * once a role has been picked we go straight back to (re)connecting. */
		APP_DBG_SIG("AC_GAME_INIT\n");
		memset(&game_state, 0, sizeof(game_state));
		game_state.active = 1;

		if (app_role_is_selected()) {
			game_state.my_role = app_role_get_me();
			game_state.opponent_role = app_role_get_opponent();
			game_state.selected_role = game_state.my_role;
			game_begin_handshake();
		}
		else {
			game_state.phase = GAME_PHASE_ROLE_SELECT;
			game_state.selected_role = IF_TYPE_RF24_AC;
		}
		task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);
	}
		break;

	case AC_GAME_EXIT: {
		APP_DBG_SIG("AC_GAME_EXIT\n");
		game_state.active = 0;
		timer_remove_attr(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT);
		timer_remove_attr(AC_TASK_GAME_ID, AC_GAME_NETWORK_SETTLE);
		timer_remove_attr(AC_TASK_GAME_ID, AC_GAME_HELLO_TICK);
		timer_remove_attr(AC_TASK_GAME_ID, AC_GAME_LIVENESS_CHECK);
	}
		break;

	case AC_GAME_BUTTON_MODE_PRESSED: {
		/* Mode button = Special action / confirm role / restart */
		APP_DBG_SIG("AC_GAME_BUTTON_MODE_PRESSED\n");
		if (!game_state.active) {
			break;
		}

		switch (game_state.phase) {
		case GAME_PHASE_ROLE_SELECT: {
			/* First-ever confirm this boot: brings the radio up. Cannot be
			 * undone/re-picked afterwards - see game_confirm_role(). */
			game_confirm_role(game_state.selected_role);
		}
			break;

		case GAME_PHASE_PLAYING: {
			if (game_state.game_result != GAME_RESULT_IDLE) {
				/* Game over, Mode button starts a rematch (re-handshake only,
				 * role/radio are already set up - do not touch them again) */
				game_begin_handshake();
				break;
			}

			if (game_state.my_action != GAME_ACTION_IDLE) {
				break;
			}

			if (game_state.special_cooldown > 0) {
				APP_DBG_SIG("GAME: Special still on cooldown (%d)\n", game_state.special_cooldown);
				break;
			}

			game_state.my_action = GAME_ACTION_SPECIAL;
			game_state.special_cooldown = AC_GAME_SPECIAL_COOLDOWN_ROUNDS;
			game_send_control_msg(GAME_MSG_ACTION, GAME_ACTION_SPECIAL);

			if (!game_state.waiting_opponent_action) {
				game_state.waiting_opponent_action = 1;
				timer_set(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT, AC_GAME_ROUND_TIMEOUT_MS, TIMER_ONE_SHOT);
			}
			task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);
		}
			break;

		default: /* CONNECTING / RECONNECTING: ignore, handshake resolves automatically */
			break;
		}
	}
		break;

	case AC_GAME_BUTTON_UP_PRESSED: {
		/* Up button = pick "ME" role / Attack action */
		APP_DBG_SIG("AC_GAME_BUTTON_UP_PRESSED\n");
		if (!game_state.active) {
			break;
		}

		switch (game_state.phase) {
		case GAME_PHASE_ROLE_SELECT: {
			game_state.selected_role = IF_TYPE_RF24_AC;
			task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);
		}
			break;

		case GAME_PHASE_PLAYING: {
			if (game_state.game_result != GAME_RESULT_IDLE) {
				game_begin_handshake();
				break;
			}

			if (game_state.my_action != GAME_ACTION_IDLE) {
				break;
			}

			game_state.my_action = GAME_ACTION_ATTACK;
			game_send_control_msg(GAME_MSG_ACTION, GAME_ACTION_ATTACK);

			if (!game_state.waiting_opponent_action) {
				game_state.waiting_opponent_action = 1;
				timer_set(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT, AC_GAME_ROUND_TIMEOUT_MS, TIMER_ONE_SHOT);
			}
			task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);
		}
			break;

		default:
			break;
		}
	}
		break;

	case AC_GAME_BUTTON_DOWN_PRESSED: {
		/* Down button = pick "OPPONENT" role / Defend action */
		APP_DBG_SIG("AC_GAME_BUTTON_DOWN_PRESSED\n");
		if (!game_state.active) {
			break;
		}

		switch (game_state.phase) {
		case GAME_PHASE_ROLE_SELECT: {
			game_state.selected_role = IF_TYPE_RF24_GW;
			task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);
		}
			break;

		case GAME_PHASE_PLAYING: {
			if (game_state.game_result != GAME_RESULT_IDLE) {
				game_begin_handshake();
				break;
			}

			if (game_state.my_action != GAME_ACTION_IDLE) {
				break;
			}

			game_state.my_action = GAME_ACTION_DEFEND;
			game_send_control_msg(GAME_MSG_ACTION, GAME_ACTION_DEFEND);

			if (!game_state.waiting_opponent_action) {
				game_state.waiting_opponent_action = 1;
				timer_set(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT, AC_GAME_ROUND_TIMEOUT_MS, TIMER_ONE_SHOT);
			}
			task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);
		}
			break;

		default:
			break;
		}
	}
		break;

	case AC_GAME_ROUND_TIMEOUT: {
		APP_DBG_SIG("AC_GAME_ROUND_TIMEOUT\n");
		timer_remove_attr(AC_TASK_GAME_ID, AC_GAME_ROUND_TIMEOUT);

		if (!game_state.active || game_state.phase != GAME_PHASE_PLAYING) {
			break;
		}

		if (game_state.waiting_opponent_action && game_state.opponent_action == GAME_ACTION_IDLE) {
			/* Opponent didn't respond in time - treat as idle */
			APP_DBG_SIG("GAME: Opponent timeout\n");
		}

		game_calc_round_result();
	}
		break;

	case AC_GAME_NETWORK_SETTLE: {
		/* Radio bring-up requested in game_confirm_role() has now had time to
		 * finish; safe to actually put the first bytes on air. */
		if (!game_state.active || game_state.phase != GAME_PHASE_CONNECTING) {
			break;
		}
		game_send_first_hello();
	}
		break;

	case AC_GAME_HELLO_TICK: {
		if (!game_state.active) {
			break;
		}
		if (game_state.phase != GAME_PHASE_CONNECTING && game_state.phase != GAME_PHASE_RECONNECTING) {
			break;
		}

		game_state.anim_tick++;
		game_send_control_msg(GAME_MSG_HELLO, GAME_ACTION_IDLE);
		task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);

		/* re-arm with a growing delay (one-shot, not periodic) so pinging a
		 * peer that never answers cannot outrun the 3-slot nRF24 PDU pool */
		game_state.hello_backoff_ms = (uint16_t)(game_state.hello_backoff_ms * 2);
		if (game_state.hello_backoff_ms > AC_GAME_HELLO_TICK_MAX_MS) {
			game_state.hello_backoff_ms = AC_GAME_HELLO_TICK_MAX_MS;
		}
		timer_set(AC_TASK_GAME_ID, AC_GAME_HELLO_TICK, game_state.hello_backoff_ms, TIMER_ONE_SHOT);
	}
		break;

	case AC_GAME_LIVENESS_CHECK: {
		if (!game_state.active || game_state.phase != GAME_PHASE_PLAYING) {
			break;
		}

		game_send_control_msg(GAME_MSG_KEEPALIVE, GAME_ACTION_IDLE);
		game_state.link_lost_ticks++;
		if (game_state.link_lost_ticks >= AC_GAME_LINK_LOST_TICKS) {
			game_enter_reconnecting();
		}
	}
		break;

	case AC_GAME_RF24_MSG_RECEIVED: {
		APP_DBG_SIG("AC_GAME_RF24_MSG_RECEIVED\n");

		if (!game_state.active) {
			break;
		}

		/* Message is a common message with data */
		if (get_msg_type(msg) != COMMON_MSG_TYPE) {
			break;
		}

		ak_msg_common_t* common_msg = (ak_msg_common_t*)msg;

		/* Validate message length */
		if (common_msg->len != sizeof(game_rf24_msg_t)) {
			APP_DBG("[Game] Invalid message length\n");
			break;
		}

		game_rf24_msg_t* game_msg = (game_rf24_msg_t*)common_msg->data;

		/* Validate checksum */
		uint16_t calc_crc = game_calc_crc(game_msg);
		if (calc_crc != game_msg->crc) {
			APP_DBG("[Game] CRC mismatch, dropping packet\n");
			break;
		}

		if (game_state.phase == GAME_PHASE_PLAYING) {
			/* any valid packet from the opponent proves the link is alive */
			game_state.link_lost_ticks = 0;
		}

		switch ((game_msg_type_t)game_msg->msg_type) {
		case GAME_MSG_HELLO: {
			if (game_state.phase == GAME_PHASE_PLAYING) {
				/* opponent (re)started their handshake mid-match: pause and follow */
				game_enter_reconnecting();
			}
			if (game_state.phase == GAME_PHASE_CONNECTING || game_state.phase == GAME_PHASE_RECONNECTING) {
				game_state.peer_seen = 1;
				game_send_control_msg(GAME_MSG_HELLO_ACK, GAME_ACTION_IDLE);
				game_try_complete_handshake();
			}
		}
			break;

		case GAME_MSG_HELLO_ACK: {
			if (game_state.phase == GAME_PHASE_CONNECTING || game_state.phase == GAME_PHASE_RECONNECTING) {
				game_state.acked_by_peer = 1;
				game_try_complete_handshake();
			}
		}
			break;

		case GAME_MSG_ACTION: {
			if (game_state.phase != GAME_PHASE_PLAYING) {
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
			else {
				task_post_pure_msg(AC_TASK_DISPLAY_ID, AC_DISPLAY_RENDER_SCREEN);
			}
		}
			break;

		case GAME_MSG_KEEPALIVE:
		default:
			break;
		}
	}
		break;

	default:
		break;
	}
}
