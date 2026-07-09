#ifndef __SCR_GAME_H__
#define __SCR_GAME_H__

#include "screens.h"
#include "task_game.h"

extern view_dynamic_t dyn_view_game;
extern view_screen_t scr_game;
extern void scr_game_handle(ak_msg_t* msg);

/* Function to get current game state from game task */
extern const game_state_t* game_get_state();

#endif //__SCR_GAME_H__
