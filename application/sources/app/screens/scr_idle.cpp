#include "scr_idle.h"

#include <vector>
#include <stdlib.h>

using namespace std;

#define SNAKE_INITIAL_LENGTH	(5)
#define SNAKE_MAX_LENGTH		(100)
#define SNAKE_CELL_SIZE		(4)
#define SNAKE_GRID_WIDTH		(LCD_WIDTH / SNAKE_CELL_SIZE)
#define SNAKE_GRID_HEIGHT		(LCD_HEIGHT / SNAKE_CELL_SIZE)

enum snake_dir_t {
	DIR_RIGHT = 0,
	DIR_LEFT,
	DIR_UP,
	DIR_DOWN
};

typedef struct {
	int x;
	int y;
} snake_point_t;

static void view_scr_idle();
static void snake_reset();
static void snake_spawn_food();
static bool snake_is_body(int x, int y);
static snake_dir_t snake_pick_direction();
static bool snake_move();
static void snake_draw();

view_dynamic_t dyn_view_idle = {
	{
		.item_type = ITEM_TYPE_DYNAMIC,
	},
	view_scr_idle
};

view_screen_t scr_idle = {
	&dyn_view_idle,
	ITEM_NULL,
	ITEM_NULL,

	.focus_item = 0,
};

static vector<snake_point_t> snake_body;
static snake_dir_t snake_dir = DIR_RIGHT;
static snake_point_t food_pos;

static void scr_idle_return_screen() {
	timer_remove_attr(AC_TASK_DISPLAY_ID, AC_DISPLAY_SHOW_IDLE_UPDATE);
	SCREEN_BACK();
}

static void snake_reset() {
	snake_body.clear();
	snake_dir = DIR_RIGHT;

	for (int i = 0; i < SNAKE_INITIAL_LENGTH; i++) {
		snake_point_t point;
		point.x = SNAKE_GRID_WIDTH / 2 - i;
		point.y = SNAKE_GRID_HEIGHT / 2;
		snake_body.push_back(point);
	}

	snake_spawn_food();
}

static void snake_spawn_food() {
	int x;
	int y;

	do {
		x = rand() % SNAKE_GRID_WIDTH;
		y = rand() % SNAKE_GRID_HEIGHT;
	} while (snake_is_body(x, y));

	food_pos.x = x;
	food_pos.y = y;
}

static bool snake_is_body(int x, int y) {
	for (unsigned int i = 0; i < snake_body.size(); i++) {
		if (snake_body[i].x == x && snake_body[i].y == y) {
			return true;
		}
	}

	return false;
}

static snake_dir_t snake_pick_direction() {
	snake_point_t head = snake_body.front();
	int dx = food_pos.x - head.x;
	int dy = food_pos.y - head.y;

	if (dx > (SNAKE_GRID_WIDTH / 2)) {
		dx -= SNAKE_GRID_WIDTH;
	}
	else if (dx < -(SNAKE_GRID_WIDTH / 2)) {
		dx += SNAKE_GRID_WIDTH;
	}

	if (dy > (SNAKE_GRID_HEIGHT / 2)) {
		dy -= SNAKE_GRID_HEIGHT;
	}
	else if (dy < -(SNAKE_GRID_HEIGHT / 2)) {
		dy += SNAKE_GRID_HEIGHT;
	}

	if (abs(dx) >= abs(dy)) {
		if (dx > 0 && snake_dir != DIR_LEFT) {
			return DIR_RIGHT;
		}
		if (dx < 0 && snake_dir != DIR_RIGHT) {
			return DIR_LEFT;
		}
	}

	if (abs(dy) > abs(dx)) {
		if (dy > 0 && snake_dir != DIR_UP) {
			return DIR_DOWN;
		}
		if (dy < 0 && snake_dir != DIR_DOWN) {
			return DIR_UP;
		}
	}

	if (snake_dir != DIR_LEFT) {
		return DIR_RIGHT;
	}
	if (snake_dir != DIR_RIGHT) {
		return DIR_LEFT;
	}
	if (snake_dir != DIR_UP) {
		return DIR_DOWN;
	}
	return DIR_UP;
}

static bool snake_move() {
	snake_point_t next;
	snake_point_t head = snake_body.front();

	snake_dir = snake_pick_direction();
	next = head;

	switch (snake_dir) {
	case DIR_UP:
		next.y--;
		break;
	case DIR_DOWN:
		next.y++;
		break;
	case DIR_LEFT:
		next.x--;
		break;
	case DIR_RIGHT:
		next.x++;
		break;
	default:
		break;
	}

	if (next.x < 0) {
		next.x = SNAKE_GRID_WIDTH - 1;
	}
	else if (next.x >= SNAKE_GRID_WIDTH) {
		next.x = 0;
	}

	if (next.y < 0) {
		next.y = SNAKE_GRID_HEIGHT - 1;
	}
	else if (next.y >= SNAKE_GRID_HEIGHT) {
		next.y = 0;
	}

	if (snake_body.size() > 1) {
		for (unsigned int i = 1; i < snake_body.size() - 1; i++) {
			if (snake_body[i].x == next.x && snake_body[i].y == next.y) {
				snake_reset();
				return false;
			}
		}
	}

	snake_body.insert(snake_body.begin(), next);

	if (next.x == food_pos.x && next.y == food_pos.y) {
		if (snake_body.size() >= SNAKE_MAX_LENGTH) {
			snake_reset();
			return true;
		}

		snake_spawn_food();
		return true;
	}

	snake_body.pop_back();
	return true;
}

static void snake_draw() {
	view_render.setTextSize(1);
	view_render.setTextColor(WHITE);
	view_render.setCursor(2, 2);
	view_render.print("Snake");

	for (unsigned int i = 0; i < snake_body.size(); i++) {
		int pixel_x = snake_body[i].x * SNAKE_CELL_SIZE;
		int pixel_y = snake_body[i].y * SNAKE_CELL_SIZE;
		if (i == 0) {
			view_render.fillRect(pixel_x, pixel_y, SNAKE_CELL_SIZE, SNAKE_CELL_SIZE, WHITE);
		}
		else {
			view_render.fillRect(pixel_x + 1, pixel_y + 1, SNAKE_CELL_SIZE - 2, SNAKE_CELL_SIZE - 2, WHITE);
		}
	}

	view_render.fillRect(food_pos.x * SNAKE_CELL_SIZE + 1, food_pos.y * SNAKE_CELL_SIZE + 1,
					SNAKE_CELL_SIZE - 2, SNAKE_CELL_SIZE - 2, WHITE);
}

void view_scr_idle() {
	snake_draw();
}

void scr_idle_handle(ak_msg_t *msg) {
	switch (msg->sig) {
	case SCREEN_ENTRY: {
		APP_DBG_SIG("SCREEN_ENTRY\n");
		snake_reset();
		timer_remove_attr(AC_TASK_DISPLAY_ID, AC_DISPLAY_SHOW_IDLE);
		timer_set(AC_TASK_DISPLAY_ID, \
				  AC_DISPLAY_SHOW_IDLE_UPDATE, \
				  AC_DISPLAY_SHOW_IDLE_BALL_MOVING_UPDATE_INTERAL, \
				  TIMER_PERIODIC);
	} break;

	case AC_DISPLAY_SHOW_IDLE_UPDATE: {
		snake_move();
	} break;

	case AC_DISPLAY_BUTON_MODE_PRESSED: {
		APP_DBG_SIG("AC_DISPLAY_BUTON_MODE_PRESSED\n");
		scr_idle_return_screen();
	} break;

	case AC_DISPLAY_BUTON_UP_PRESSED: {
		APP_DBG_SIG("AC_DISPLAY_BUTON_UP_PRESSED\n");
	} break;

	case AC_DISPLAY_BUTON_DOWN_PRESSED: {
		APP_DBG_SIG("AC_DISPLAY_BUTON_DOWN_PRESSED\n");
	} break;

	default:
		break;
	}
}
