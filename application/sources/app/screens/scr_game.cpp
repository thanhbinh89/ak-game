#include "scr_game.h"

#include <stdio.h>
#include <string.h>

using namespace std;

/* Action names for display */
static const char* action_names[] = {
	"IDLE",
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

/**
 * @brief Draw health bar
 */
static void draw_health_bar(int x, int y, int width, int height, uint8_t current_hp, uint8_t max_hp) {
	int bar_width = (current_hp * width) / max_hp;
	
	/* Draw border */
	view_render.drawRect(x, y, width, height, WHITE);
	
	/* Draw filled bar */
	if (bar_width > 0) {
		view_render.fillRect(x + 1, y + 1, bar_width - 2, height - 2, WHITE);
	}
	
	/* Draw HP text */
	char hp_text[20];
	snprintf(hp_text, sizeof(hp_text), "%d/%d", current_hp, max_hp);
	view_render.setTextSize(1);
	view_render.setTextColor(WHITE);
	view_render.setCursor(x + 2, y + height + 2);
	view_render.print(hp_text);
}

/**
 * @brief Draw game screen
 */
static void view_scr_game() {
	const game_state_t* state = game_get_state();
	
	char buffer[32];
	
	/* Title */
	view_render.setTextSize(2);
	view_render.setTextColor(WHITE);
	view_render.setCursor(35, 2);
	view_render.print("GAME");
	
	/* Your HP bar - left side */
	view_render.setTextSize(1);
	view_render.setTextColor(WHITE);
	view_render.setCursor(2, 18);
	view_render.print("You");
	draw_health_bar(2, 26, 30, 6, state->player_hp, AC_GAME_INIT_HP);
	
	/* Opponent HP bar - right side */
	view_render.setCursor(92, 18);
	view_render.print("Opp");
	draw_health_bar(92, 26, 30, 6, state->opponent_hp, AC_GAME_INIT_HP);
	
	/* Current round */
	snprintf(buffer, sizeof(buffer), "Round: %d", state->current_round);
	view_render.setTextSize(1);
	view_render.setCursor(45, 40);
	view_render.print(buffer);
	
	/* Your action */
	snprintf(buffer, sizeof(buffer), "You: %s", 
		(state->my_action < 4) ? action_names[state->my_action] : "???");
	view_render.setCursor(2, 48);
	view_render.print(buffer);
	
	/* Opponent action */
	snprintf(buffer, sizeof(buffer), "Opp: %s", 
		(state->opponent_action < 4) ? action_names[state->opponent_action] : "???");
	view_render.setCursor(60, 48);
	view_render.print(buffer);
	
	/* Game status */
	if (state->game_result == GAME_RESULT_YOUR_WIN) {
		view_render.setTextSize(2);
		view_render.setTextColor(WHITE);
		view_render.setCursor(35, 48);
		view_render.print("YOU WIN!");
	} else if (state->game_result == GAME_RESULT_YOUR_LOSE) {
		view_render.setTextSize(2);
		view_render.setTextColor(WHITE);
		view_render.setCursor(30, 48);
		view_render.print("YOU LOST!");
	} else if (state->waiting_opponent_action && state->my_action != GAME_ACTION_IDLE) {
		/* Waiting for opponent */
		view_render.setTextSize(1);
		view_render.setCursor(2, 56);
		view_render.print("Waiting...");
	}
	
	/* Special cooldown indicator */
	if (state->special_cooldown > 0) {
		snprintf(buffer, sizeof(buffer), "Cool:%d", state->special_cooldown);
		view_render.setTextSize(1);
		view_render.setCursor(85, 56);
		view_render.print(buffer);
	}
	
	/* Instructions */
	view_render.setTextSize(1);
	view_render.setCursor(2, 5);
	view_render.print("Up:ATK Dn:DEF Mo:SPC");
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
		/* Initialize game */
		task_post_pure_msg(AC_TASK_GAME_ID, AC_GAME_INIT);
	} 
		break;

	case SCREEN_EXIT: {
		APP_DBG_SIG("SCREEN_EXIT: Game Screen\n");
		timer_remove_attr(AC_TASK_DISPLAY_ID, AC_GAME_DISPLAY_UPDATE);
	}
		break;

	case AC_DISPLAY_RENDER_SCREEN: {
		/* Screen update triggered by game task */
	}
		break;

	case AC_GAME_DISPLAY_UPDATE: {
		/* Periodic display update */
	}
		break;

	default:
		break;
	}
}
