# AK-GAME: PvP Turn-Based Combat Game

A multiplayer turn-based combat game for the AK Embedded Base Kit (STM32L151) using RF24 wireless communication.

## Game Overview

AK-GAME is a two-player competitive game where each player controls a character with 100 HP. Both boards run the **identical firmware image** — before a match starts, each player picks which physical role their board plays (**ME** or **OPPONENT**) from an on-screen setting, the two boards perform a wireless handshake to confirm they can see each other, and only then does the battle begin. Players battle through turn-based rounds, selecting one of three actions each round: **Attack**, **Defend**, or **Special**, using a rock-paper-scissors-inspired action counter system.

## Game Setup & Connection Flow

Every time you enter the game screen, it walks through up to four phases:

1. **Role Select** — pick **ME** or **OPPONENT** for this board (UP/DOWN), then confirm with MODE. This only happens **once per power-on**: the nRF24 radio can only be brought up safely one time per boot, so once confirmed the role can't be changed again until the board is reset. Pick the *opposite* role on the other board.
2. **Connecting** — the two boards exchange `HELLO`/`HELLO_ACK` packets until each has seen the other. This is what guarantees "both players are ready" before HP/rounds ever start — the match cannot begin with only one board present.
3. **Playing** — the actual battle. A lightweight keepalive beacon runs in the background the whole time.
4. **Reconnecting** — if the keepalive detects the other board went quiet (or that board restarted its own handshake), the match **pauses in place** — HP, round number, and cooldowns are preserved — and phase 2 (Connecting) runs again automatically. As soon as both boards see each other again, the paused round resumes.

Game over (win/lose) offers a rematch: pressing any button re-runs the handshake (phase 2) directly, since the role is already known, and starts a fresh battle once reconnected.

## Game Mechanics

### Health System
- **Initial HP**: 100 points per player
- **Health Display**: Real-time HP bar on OLED for both players
- **Victory Condition**: First player to reach 0 HP loses
- **Loss Condition**: Opponent reaches 0 HP first

### Actions

#### 1. **ATTACK** (Up Button)
- **Damage**: 15-25 HP (random)
- **Effect**: Standard offensive move
- **Counter**: Beats Defend, Loses to Special
- **Cooldown**: None

#### 2. **DEFEND** (Down Button)
- **Damage Reduction**: 75% damage reduction
- **Damage Dealt**: 0 HP
- **Effect**: Blocks incoming damage
- **Counter**: Beats Special (reflection), Loses to Attack
- **Cooldown**: None

#### 3. **SPECIAL** (Mode Button)
- **Damage**: 30-40 HP (random, highest damage)
- **Effect**: Powerful offensive move
- **Counter**: Beats Attack, Loses to Defend (gets reflected)
- **Cooldown**: 2 rounds after use

Your opponent's chosen action is hidden on your screen (shown as `...`) until you've also committed to an action for the round, so seeing their move first never gives you an unfair read.

### Action Counter Matrix

```
        vs Attack  vs Defend  vs Special
Attack    Draw      Hits       Loses
Defend    Loses     Draw       Hits (reflect)
Special   Hits      Loses      Draw
```

**Interaction Examples:**
- **Attack vs Defend**: Attacker's damage is reduced by 75%; Defender takes 25% of damage
- **Special vs Defend**: Defender reflects ~50% of damage back to attacker
- **Special vs Attack**: Special user deals full special damage; Attacker takes 0 damage
- **Same Actions**: Both players deal 0 damage (draw round)

### Round System

1. Each round lasts up to **3 seconds**
2. Player selects an action by pressing a button
3. Player waits for opponent's action (via RF24 wireless)
4. Once both actions received (or timeout), round result is calculated
5. Damage is applied, HP updated, cooldowns decrease
6. Next round begins automatically (unless game is over, or the link drops — see Reconnecting above)

## Game Flow

```
┌────────────────────────────────────────────────────────────┐
│                     ROLE SELECT (once/boot)                 │
│         Up = pick ME     Down = pick OPPONENT                │
│                    Mode = confirm                             │
└───────────────────────────┬───────────────────────────────────┘
                             ▼
┌────────────────────────────────────────────────────────────┐
│                        CONNECTING                             │
│     Send HELLO (backoff 800ms → 4s) · wait for HELLO_ACK      │
│         both boards must see each other to proceed             │
└───────────────────────────┬───────────────────────────────────┘
                             ▼
┌────────────────────────────────────────────────────────────┐
│                          PLAYING                               │
│  Select action → transmit → wait opponent → resolve round      │
│         keepalive beacon runs every 2.5s in background         │
└──────────┬───────────────────────────────────┬─────────────────┘
           │ link lost (peer silent, or                            
           │ peer restarted its handshake)          HP = 0
           ▼                                          │
┌───────────────────────────┐                          ▼
│      RECONNECTING          │              ┌───────────────────┐
│  HP/round/cooldown kept -  │              │     GAME OVER       │
│  re-run the handshake      │              │  any button = re-   │
│  above, then resume        │◄─────────────│  handshake + rematch│
└───────────────────────────┘              └───────────────────┘
```

## Hardware Requirements

- **2x AK Embedded Base Kit (STM32L151)** or compatible
- **RF24 Modules** with nRF24L01+ transceivers
- **OLED Display** (1.54" OLED, 124x60 usable pixels)
- **3 Push Buttons** (Up, Down, Mode)
- **Power Supply** (USB or battery)

## Controls

| Phase | Up | Down | Mode |
|-------|----|------|------|
| Role Select | Highlight **ME** | Highlight **OPPONENT** | Confirm role (starts connecting) |
| Connecting / Reconnecting | *(ignored)* | *(ignored)* | *(ignored — resolves automatically)* |
| Playing | ATTACK (15-25 dmg) | DEFEND (-75% dmg taken) | SPECIAL (30-40 dmg, 2-round cooldown) |
| Game Over | Re-handshake + rematch | Re-handshake + rematch | Re-handshake + rematch |

## Display Information

The OLED is laid out on an 8px row grid per screen so nothing overlaps, regardless of phase.

**Role Select**
```
┌────────────────────────────┐
│ Choose your side:            │
│ [x] ME                       │
│ [ ] OPPONENT                 │
│                               │
│ Up=ME  Dn=OPP                │
│ Mode = Confirm                │
└────────────────────────────┘
```

**Connecting / Reconnecting** (reconnecting also shows the preserved round/HP so it's clear the match isn't lost)
```
┌────────────────────────────┐
│ CONNECTING                    │
│ You: ME                       │
│ Opp: OPPONENT                 │
│ Rnd:5 Y:83 O:45  (reconnect only)
│ Waiting...                    │
└────────────────────────────┘
```

**Playing**
```
┌────────────────────────────┐
│ GAME Rnd:5           CD:1     │
│ You            Opp            │
│ [██████----]   [████------]   │
│ 80/100         50/100         │
│ You: ATTACK                   │
│ Opp: ...                      │
└────────────────────────────┘
```
On game over, the action rows are replaced by a large centered `YOU WIN!` / `YOU LOSE!` and the header shows `M:OK` as the rematch hint.

## RF24 Wireless Protocol

### Message Format

```c
typedef struct {
    uint8_t msg_type;    // HELLO, HELLO_ACK, ACTION, KEEPALIVE (0-3)
    uint8_t action;      // IDLE, ATTACK, DEFEND, SPECIAL - valid when msg_type == ACTION
    uint8_t round_num;   // Current round number
    uint16_t crc;        // Checksum for validation
} game_rf24_msg_t;
```

### Handshake Protocol

- **HELLO**: sent while Connecting/Reconnecting, on a timer that starts at 800ms and doubles up to a 4s cap each time it fires without a reply. This backoff exists because the nRF24 network layer's PDU pool is only **3 slots** (`networks/rf_protocols/rf24/nwk/nrf_config.h:NRF_NWK_MSG_POOL_SIZE`) — pinging a peer that isn't there yet at a constant fast rate can outrun it.
- **HELLO_ACK**: sent immediately in reply to a received HELLO.
- Once a board has both **sent** a HELLO that got ACK'd and **received** a HELLO from the other side, the link is considered up and the match starts (or resumes, if reconnecting).
- **KEEPALIVE**: sent every 2.5s while Playing. If 4 consecutive keepalive intervals (~10s) pass with nothing heard from the opponent, or a HELLO arrives mid-match (meaning the peer restarted its own handshake), the board drops into Reconnecting.
- **ACTION**: the actual game move, sent once per button press during Playing.

### Communication Flow

1. **Player Action Selection**: Player presses button → Game task prepares message
2. **Message Transmission**: Message sent via RF24 to the opponent's confirmed role address
3. **Message Routing**: RF24 network layer → destination game task on the opponent board
4. **Message Reception**: Opponent's game task validates the checksum and dispatches by `msg_type`
5. **Round Resolution**: Both players' actions combined → damage calculated

### Device Addressing

Both boards run the **same firmware** — there is no compile-time "which board am I" macro. The RF24 address is picked at runtime from the Role Select screen and stored via `app_role_set_me()` / `app_role_get_me()` / `app_role_get_opponent()` (`app_data.cpp`):

- **ME**: `IF_TYPE_RF24_AC` (0x01)
- **OPPONENT**: `IF_TYPE_RF24_GW` (0x00)

The radio is only brought up (GPIO/SPI/nRF24 power-up) once per boot, on the first role confirmation — re-running that hardware sequence while the kernel is already live is not something the PHY driver supports, and doing so left sends permanently stuck. A short settle delay (`AC_GAME_NETWORK_SETTLE_MS`, 300ms) runs between requesting that bring-up and the first actual send, since the bring-up chain is asynchronous with a ~100ms blocking step buried in it.

## Software Architecture

### Task Structure

- **task_game**: Core game logic — role select, handshake, liveness/reconnect, round resolution
- **scr_game**: Screen rendering, one view function per phase (role select / connecting-reconnecting / playing)
- **task_rf24_if**: RF24 wireless interface — brings up the radio using the runtime-selected role
- **task_display**: OLED display management (existing)

### Key Files

```
application/sources/app/
├── task_game.h / .cpp          # Game state machine, handshake, round logic
├── app_data.h / .cpp           # Runtime RF24 role selection API (app_role_*)
├── app.h                       # Game signals (AC_GAME_*) and timing constants
├── task_rf24_if.cpp            # Radio bring-up using the confirmed role
├── shell.cpp                   # "game" debug command + extended "fatal R"
├── screens/
│   ├── scr_game.h
│   └── scr_game.cpp            # Role select / connecting / playing views
```

### State Machine

```
ROLE_SELECT → CONNECTING → PLAYING ⇄ RECONNECTING
                  ▲                       │
                  └───────────────────────┘
        (link lost, or rematch after game over)
```

`game_phase_t` and the full state (`game_state_t`) live in `task_game.h`; the current snapshot is read-only outside `task_game.cpp` via `game_get_state()`.

## Building the Game

### Compile

```bash
cd application/
make clean
make -j4
```

### Result

- **Output**: `build_ak-base-kit-stm32l151-application/ak-base-kit-stm32l151-application.bin`
- **Flash usage**: ~68% of available space
- **RAM usage**: ~87% of available space

### Flash to Device

```bash
# Using the ak-flash tool (also available as `make flash dev=/dev/ttyUSB0`)
ak-flash /dev/ttyUSB0 build_ak-base-kit-stm32l151-application/ak-base-kit-stm32l151-application.bin 0x08003000
```

## Debug & Diagnostics

The UART console (115200 8N1) exposes two debug-only additions on top of the standard AK shell:

- **`game u` / `game d` / `game m`** — simulate the Up/Down/Mode buttons over UART, so the role-select/connect/reconnect flow can be driven and tested without physically pressing buttons on two boards.
- **`game s`** — dump the current `game_state_t` (phase, roles, HP, handshake flags, backoff timers).
- **`fatal R <columns> <ram_addr> <length>`** — inspect a specific slice of the RAM-at-FATAL-time snapshot (in addition to the existing full-RAM `fatal R <columns>`), useful for checking specific structures (e.g. the nRF24 PDU pool) without dumping all 16KB over UART.

See `fatal l` / `fatal m` / `fatal e` for the standard FATAL diagnostics (last error, message history, IRQ log).

## Gameplay Strategy Tips

### Beginner Strategies

1. **Alternating Attacks**: Mix Attack and Special to keep opponent guessing
2. **Predictive Defending**: Use Defend when you anticipate opponent's Strong attack
3. **Special Usage**: Save Special for when opponent is at low HP or predictable

### Advanced Strategies

1. **Action Prediction**: Watch opponent's patterns to predict next action
2. **Damage Calculation**: Optimize damage output vs risk of Defend
3. **Cooldown Management**: Plan Special attacks 2 rounds in advance
4. **HP Awareness**: Adjust strategy based on remaining HP gap

## Troubleshooting

### Stuck on "Choose your side"

- Both boards must pick **opposite** roles (one ME, one OPPONENT). Picking the same role on both boards means they'll never see each other on the network.
- Role selection is **one-time per power-on** — if you need to change it, reset the board.

### Stuck on "CONNECTING" / "LINK LOST"

1. Verify the RF24 module is properly connected to both boards (check the IRQ/CE/CSN/SPI wiring — see `application/sources/platform/stm32l/io_cfg.c:nrf24l01_io_ctrl_init()`).
2. Confirm both boards are powered, have the game firmware flashed, and both completed Role Select.
3. Check RF24 range/interference — typical line-of-sight range is ~100m.
4. Use `game s` over UART on each board to compare `peer_seen`/`acked_by_peer` — if one board never sees `peer_seen=1`, it isn't hearing the other board's HELLO at all (range/interference/wiring); if it sees `peer_seen` but never `acked_by_peer`, its own HELLO isn't reaching the other side.

### Board resets / FATAL

1. Run `fatal l` then `fatal m` over UART and check the tag+code.
2. A `NWK_PDU` FATAL means the RF24 network layer's 3-slot PDU pool got exhausted — check whether something is sending faster than the pool can drain (see the Handshake Protocol section above).

### Display Issues

1. Confirm OLED is receiving power
2. Check I2C connection (SDA/SCL)
3. Run display test from existing AK examples

### Compilation Errors

1. Ensure ARM GCC toolchain is installed
2. Verify all source files are in correct directories
3. Check that all header includes are correct
4. Try `make clean && make` to force full rebuild

## Performance Specifications

| Metric | Value | Notes |
|--------|-------|-------|
| Role select | Once per power-on | Radio hardware can only be brought up once per boot |
| Handshake ping | 800ms → 4s (backoff) | Grows while unanswered, resets once connected |
| Keepalive (Playing) | 2.5s | 4 missed (~10s) → Reconnecting |
| Round Duration | ~3 seconds | Timeout if opponent doesn't respond |
| Message Size | 6 bytes | msg_type + action + round_num + crc |
| Display Update Rate | ~20 FPS (capped) | Refreshed every 100ms while in the game screen |
| Min Game Duration | ~15-30 seconds | Depends on player skill |
| Max Game Duration | ~5+ minutes | 100 HP, 15+ min damage per round |
| Wireless Range | ~100m | Line-of-sight, depends on environment |

## Future Enhancements

### Planned Features
- [ ] Difficulty levels with AI opponent
- [ ] Power-ups and special items
- [ ] Multiple game modes (Best of 3, Time Attack)
- [ ] Score tracking and statistics
- [ ] Sound effects and buzzer feedback
- [ ] Player names and custom HP settings
- [ ] Network tournament support (4+ players)

### Technical Improvements
- [ ] Optimize RAM usage (currently ~87%)
- [ ] Add data logging for game events
- [ ] Implement game replay functionality
- [ ] Support multiple RF24 channels

## Developer Notes

### Code Organization

**Game Logic** (`task_game.cpp`):
- Phase state machine (role select / connecting / playing / reconnecting)
- Handshake (HELLO/HELLO_ACK) and liveness (KEEPALIVE) protocol
- Action resolution and damage calculation
- RF24 message sending/receiving, all through `game_send_control_msg()`

**Role Selection** (`app_data.cpp`):
- Runtime RF24 role storage (`app_role_set_me/get_me/get_opponent/is_selected`)

**Display** (`scr_game.cpp`):
- One view function per phase, laid out on a fixed row grid to avoid overlap
- HP bar rendering, action display, game status messages

**Button Input** (`app_bsp.cpp`):
- Button press detection
- Message routing to game task and display task

### Message Flow

```
Button Press
    ↓
Button Callback (app_bsp.cpp)
    ↓
Task Message to task_game
    ↓
game_send_control_msg()             (builds + posts the message directly to
    ↓                                 AC_TASK_IF_ID - routing fields must be
RF24 Network Layer                    set on the SAME message that gets
    ↓                                 posted, see the comment above that
Opponent Board RF24                   function for why)
    ↓
Task IF Router
    ↓
Opponent task_game receives AC_GAME_RF24_MSG_RECEIVED, dispatches by msg_type
```

### Adding New Features

To add a new game feature:

1. Define new signals in `app.h` (AC_GAME_*)
2. Add state variables to `game_state_t` in `task_game.h`
3. Implement handlers in `task_game.cpp` (remember to gate on `game_state.active` and the relevant `game_state.phase`)
4. Update the matching view function in `scr_game.cpp`
5. Test with both boards wirelessly connected — use `game s` over UART to inspect state without a debugger

## License

Part of the AK Embedded Base Kit project.

## Credits

Implemented for the AK Foundation embedded training program.

---

**Last Updated**: July 2026
**Game Version**: 1.0
**Firmware Version**: See app.h APP_VER
