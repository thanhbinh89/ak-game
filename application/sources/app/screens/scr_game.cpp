#include "scr_game.h"

#include <stdio.h>
#include <string.h>

using namespace std;

/* Action names for display */
static const char* action_names[] = {
	"-",
	"ATTACK",
	"DEFEND",
	"SPECIAL"
};

static void view_scr_game();

view_dynamic_t dyn_view_game = {
	{
		.item_type = ITEM_TYPE_DYNAMIC,
	},
	view_scr_game
};

view_screen_t scr_game = {
	&dyn_view_game,
	ITEM_NULL,
	ITEM_NULL,

	.focus_item = 0,
};

static const char* game_role_name(uint8_t role) {
	return (role == IF_TYPE_RF24_AC) ? "ME" : "OPPONENT";
}

static const char* my_action_label(const game_state_t* state) {
	return action_names[state->my_action];
}

/* Hide the opponent's action until this board has also committed to one,
 * so seeing their move first doesn't give an unfair read on the round. */
static const char* opp_action_label(const game_state_t* state) {
	if (state->opponent_action == GAME_ACTION_IDLE) {
		return "-";
	}
	if (state->my_action == GAME_ACTION_IDLE) {
		return "...";
	}
	return action_names[state->opponent_action];
}

/**
 * @brief Draw a role radio option: outline box, filled when selected.
 */
static void draw_role_option(int y, const char* label, bool selected) {
	view_render.drawRect(4, y, 8, 8, WHITE);
	if (selected) {
		view_render.fillRect(6, y + 2, 4, 4, WHITE);
	}

	view_render.setTextSize(1);
	view_render.setTextColor(WHITE);
	view_render.setCursor(16, y);
	view_render.print(label);
}

/**
 * @brief Setting screen shown before every match: pick which physical role
 * ("ME" / "OPPONENT") this board plays. Both boards run identical firmware,
 * so this choice is what makes the two sides addressable over RF24.
 */
static void view_scr_game_role_select() {
	const game_state_t* state = game_get_state();

	view_render.setTextSize(1);
	view_render.setTextColor(WHITE);
	view_render.setCursor(2, 0);
	view_render.print("Choose your side:");

	draw_role_option(14, "ME", state->selected_role == IF_TYPE_RF24_AC);
	draw_role_option(26, "OPPONENT", state->selected_role == IF_TYPE_RF24_GW);

	view_render.setCursor(2, 40);
	view_render.print("Up=ME  Dn=OPP");

	view_render.setCursor(2, 50);
	view_render.print("Mode = Confirm");
}

/**
 * @brief Shared screen for the initial handshake (CONNECTING) and the
 * mid-match handshake after a dropped link (RECONNECTING). Makes it clear
 * to the player that the match is paused/waiting, not lost, and (while
 * reconnecting) keeps the preserved round/HP visible.
 */
static void view_scr_game_connecting() {
	const game_state_t* state = game_get_state();
	bool reconnecting = (state->phase == GAME_PHASE_RECONNECTING);
	char buffer[24];

	view_render.setTextSize(1);
	view_render.setTextColor(WHITE);
	view_render.setCursor(2, 0);
	view_render.print(reconnecting ? "LINK LOST" : "CONNECTING");

	snprintf(buffer, sizeof(buffer), "You: %s", game_role_name(state->my_role));
	view_render.setCursor(2, 12);
	view_render.print(buffer);

	snprintf(buffer, sizeof(buffer), "Opp: %s", game_role_name(state->opponent_role));
	view_render.setCursor(2, 22);
	view_render.print(buffer);

	if (reconnecting) {
		snprintf(buffer, sizeof(buffer), "Rnd:%d Y:%d O:%d",
			state->current_round, state->player_hp, state->opponent_hp);
		view_render.setCursor(2, 34);
		view_render.print(buffer);
	}

	char dots[4] = "";
	uint8_t n = state->anim_tick % 4;
	for (uint8_t i = 0; i < n; i++) {
		dots[i] = '.';
	}
	dots[n] = 0;
	snprintf(buffer, sizeof(buffer), "Waiting%s", dots);
	view_render.setCursor(2, 46);
	view_render.print(buffer);
}

/**
 * @brief Draw health bar
 */
static void draw_health_bar(int x, int y, int width, int height, uint8_t current_hp, uint8_t max_hp) {
	int bar_width = (current_hp * width) / max_hp;

	/* Draw border */
	view_render.drawRect(x, y, width, height, WHITE);

	/* Draw filled bar */
	if (bar_width > 2) {
		view_render.fillRect(x + 1, y + 1, bar_width - 2, height - 2, WHITE);
	}

	/* Draw HP text underneath the bar */
	char hp_text[8];
	snprintf(hp_text, sizeof(hp_text), "%d/%d", current_hp, max_hp);
	view_render.setTextSize(1);
	view_render.setTextColor(WHITE);
	view_render.setCursor(x, y + height + 2);
	view_render.print(hp_text);
}

/**
 * @brief Battle screen: HP bars, round, actions, and the win/lose overlay.
 * Layout is on an 8px row grid within the 124x60 panel so nothing overlaps.
 */
static void view_scr_game_playing() {
	const game_state_t* state = game_get_state();
	char buffer[24];

	view_render.setTextSize(1);
	view_render.setTextColor(WHITE);

	/* Row 0: round counter (left) + cooldown / rematch hint (right) */
	snprintf(buffer, sizeof(buffer), "GAME Rnd:%-2d", state->current_round);
	view_render.setCursor(2, 0);
	view_render.print(buffer);

	if (state->game_result != GAME_RESULT_IDLE) {
		view_render.setCursor(86, 0);
		view_render.print("M:OK");
	}
	else if (state->special_cooldown > 0) {
		snprintf(buffer, sizeof(buffer), "CD:%d", state->special_cooldown);
		view_render.setCursor(86, 0);
		view_render.print(buffer);
	}

	/* Row 1: HP bar labels */
	view_render.setCursor(2, 10);
	view_render.print("You");
	view_render.setCursor(78, 10);
	view_render.print("Opp");

	/* HP bars (+ numeric HP printed just underneath by draw_health_bar) */
	draw_health_bar(2, 19, 40, 8, state->player_hp, AC_GAME_INIT_HP);
	draw_health_bar(78, 19, 40, 8, state->opponent_hp, AC_GAME_INIT_HP);

	if (state->game_result == GAME_RESULT_YOUR_WIN || state->game_result == GAME_RESULT_YOUR_LOSE) {
		const char* text = (state->game_result == GAME_RESULT_YOUR_WIN) ? "YOU WIN!" : "YOU LOSE!";
		view_render.setTextSize(2);
		view_render.setTextColor(WHITE);
		view_render.setCursor((LCD_WIDTH - (int)strlen(text) * 12) / 2, 39);
		view_render.print(text);
	}
	else {
		/* Your action / opponent action, each on its own row */
		snprintf(buffer, sizeof(buffer), "You: %s", my_action_label(state));
		view_render.setCursor(2, 39);
		view_render.print(buffer);

		snprintf(buffer, sizeof(buffer), "Opp: %s", opp_action_label(state));
		view_render.setCursor(2, 48);
		view_render.print(buffer);
	}
}

/**
 * @brief Draw game screen: dispatch to the sub-view for the current phase.
 */
static void view_scr_game() {
	const game_state_t* state = game_get_state();

	switch (state->phase) {
	case GAME_PHASE_ROLE_SELECT:
		view_scr_game_role_select();
		break;

	case GAME_PHASE_CONNECTING:
	case GAME_PHASE_RECONNECTING:
		view_scr_game_connecting();
		break;

	case GAME_PHASE_PLAYING:
	default:
		view_scr_game_playing();
		break;
	}
}

/**
 * @brief Game screen handler
 */
void scr_game_handle(ak_msg_t *msg) {
	switch (msg->sig) {
	case SCREEN_ENTRY: {
		APP_DBG_SIG("SCREEN_ENTRY: Game Screen\n");
		timer_set(AC_TASK_DISPLAY_ID, AC_GAME_DISPLAY_UPDATE,
				  AC_GAME_DISPLAY_UPDATE_MS, TIMER_PERIODIC);
		/* Initialize game: always starts at the role setting step */
		task_post_pure_msg(AC_TASK_GAME_ID, AC_GAME_INIT);
	}
		break;

	case SCREEN_EXIT: {
		APP_DBG_SIG("SCREEN_EXIT: Game Screen\n");
		timer_remove_attr(AC_TASK_DISPLAY_ID, AC_GAME_DISPLAY_UPDATE);
		task_post_pure_msg(AC_TASK_GAME_ID, AC_GAME_EXIT);
	}
		break;

	case AC_DISPLAY_RENDER_SCREEN: {
		/* Screen update triggered by game task; the screen manager already
		 * re-renders after dispatching every message routed to it. */
	}
		break;

	case AC_GAME_DISPLAY_UPDATE: {
		/* Periodic display update, also paces the connecting animation */
	}
		break;

	default:
		break;
	}
}
