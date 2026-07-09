# AK-GAME: PvP Turn-Based Combat Game

A multiplayer turn-based combat game for the AK Embedded Base Kit (STM32L151) using RF24 wireless communication.

## Game Overview

AK-GAME is a two-player competitive game where each player controls a character with 100 HP. Players battle through turn-based rounds, selecting one of three actions each round: **Attack**, **Defend**, or **Special**. The game uses a rock-paper-scissors-inspired action counter system with strategic depth.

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
6. Next round begins automatically (unless game is over)

## Game Flow

```
┌─────────────────────────────────────────┐
│      GAME START (Press any button)      │
├─────────────────────────────────────────┤
│    Display both players' HP (100/100)   │
├─────────────────────────────────────────┤
│  Player 1 selects action (3s timeout)   │
├─────────────────────────────────────────┤
│  Action transmitted via RF24 wireless   │
├─────────────────────────────────────────┤
│  Opponent receives and selects action   │
├─────────────────────────────────────────┤
│   Both actions received → Calculate     │
│          round result and damage        │
├─────────────────────────────────────────┤
│        Update HP and display            │
├─────────────────────────────────────────┤
│   Special Cooldown counter updates      │
├─────────────────────────────────────────┤
│  If any player HP = 0 → Game Over       │
│  Otherwise → Next Round                 │
└─────────────────────────────────────────┘
```

## Hardware Requirements

- **2x AK Embedded Base Kit (STM32L151)** or compatible
- **RF24 Modules** with nRF24L01+ transceivers
- **OLED Display** (1.54" 128x60 pixels)
- **3 Push Buttons** (Up, Down, Mode)
- **Power Supply** (USB or battery)

## Controls

| Button | Action | Effect |
|--------|--------|--------|
| **UP** | ATTACK | Deal 15-25 damage to opponent |
| **DOWN** | DEFEND | Reduce incoming damage by 75% |
| **MODE** | SPECIAL | Deal 30-40 damage (2-round cooldown) |

**Game End:**
- Press **any button** to restart when game is over

## Display Information

The OLED displays:
- **Game Title**: "GAME" at top
- **Your HP Bar**: Left side with HP value
- **Opponent HP Bar**: Right side with HP value
- **Round Number**: Current round counter
- **Your Action**: Currently selected action
- **Opponent Action**: Opponent's action (after they select)
- **Game Status**: Win/Lose/Waiting messages
- **Special Cooldown**: Cooldown counter (if applicable)
- **Instructions**: Button mapping hints

Example Display:
```
┌────────────────────────────────────┐
│ Up:ATK Dn:DEF Mo:SPC       GAME    │
├────────────────────────────────────┤
│ You           Opp                  │
│ [████████--]  [████████--]         │
│ 80/100        80/100               │
│                                    │
│ Round: 5                           │
│ You: ATTACK    Opp: DEFEND         │
│ Waiting...     Cool:1              │
└────────────────────────────────────┘
```

## RF24 Wireless Protocol

### Message Format

```c
typedef struct {
    uint8_t action;      // IDLE, ATTACK, DEFEND, SPECIAL (0-3)
    uint8_t round_num;   // Current round number
    uint16_t crc;        // CRC16 checksum for validation
} game_rf24_msg_t;
```

### Communication Flow

1. **Player Action Selection**: Player presses button → Game task prepares message
2. **Message Transmission**: Message sent via RF24 to opponent's device
3. **Message Routing**: RF24 network layer → Destination game task on opponent board
4. **Message Reception**: Opponent's game task receives and validates message
5. **Round Resolution**: Both players' actions combined → Calculate damage

### Device Addressing

- **Board 1** (AC): `IF_TYPE_RF24_AC` (0x01)
- **Board 2** (GW): `IF_TYPE_RF24_GW` (0x00)
- **Opponent Auto-Detection**: Automatically determined based on this board's type

## Software Architecture

### Task Structure

- **task_game**: Core game logic, state management, action resolution
- **scr_game**: Screen rendering for game display
- **task_rf24_if**: RF24 wireless interface (existing)
- **task_display**: OLED display management (existing)

### Key Files

```
application/sources/app/
├── task_game.h                 # Game task header with structures
├── task_game.cpp               # Game logic implementation
├── screens/
│   ├── scr_game.h             # Game screen header
│   └── scr_game.cpp           # Game screen rendering
└── app.h                       # Game signals (AC_GAME_*)
```

### State Machine

The game operates as a finite state machine:

```
IDLE → ROUND_ACTIVE → WAITING_OPPONENT → CALCULATING → RESULT_DISPLAY → ROUND_ACTIVE
         ↓                 ↓                    ↓
      [Timeout]      [Opponent Action]   [Calculate Damage]
         |__________________|__________________|
                          ↓
                    [Next Round]
```

## Building the Game

### Prerequisites

```bash
# Ensure the AK framework is installed
cd /home/binh/Research/the-ak-foundation/ak-game
```

### Compile

```bash
cd application/
make clean
make -j4
```

### Result

- **Output**: `build_ak-base-kit-stm32l151-application/ak-base-kit-stm32l151-application.bin`
- **Size**: ~61KB Flash (51.71% of available space)
- **RAM Usage**: ~14KB (87.77% of available space)

### Flash to Device

```bash
# Using ak_flash tool
ak_flash /dev/ttyUSB0 build_ak-base-kit-stm32l151-application/ak-base-kit-stm32l151-application.bin 0x08003000
```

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

### Game Won't Start

1. Verify RF24 module is properly connected to both boards
2. Check that both boards have game firmware flashed
3. Ensure OLED display is working (run existing demos first)

### No Response from Opponent

1. Check RF24 transmission range (typically 100m line-of-sight)
2. Verify RF24 modules are on same channel
3. Check for RF interference from other wireless devices
4. Verify opponent board has game application running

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
| Round Duration | ~3 seconds | Timeout if opponent doesn't respond |
| Message Size | 4 bytes | Very efficient wireless protocol |
| Display Update Rate | ~20 FPS | Smooth OLED rendering |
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
- [ ] Optimize RAM usage (currently 87.77%)
- [ ] Add data logging for game events
- [ ] Implement game replay functionality
- [ ] Add checksum validation for all messages
- [ ] Support multiple RF24 channels

## Developer Notes

### Code Organization

**Game Logic** (`task_game.cpp`):
- Game state management
- Action resolution and damage calculation
- RF24 message sending/receiving
- Cooldown tracking

**Display** (`scr_game.cpp`):
- HP bar rendering
- Action display
- Game status messages
- Real-time screen updates

**Button Input** (`app_bsp.cpp`):
- Button press detection
- Message routing to game task
- Long-press handling (reserved for future)

### Message Flow

```
Button Press
    ↓
Button Callback (app_bsp.cpp)
    ↓
Task Message to game_task
    ↓
game_send_action_to_opponent()
    ↓
RF24 Network Layer
    ↓
Opponent Board RF24
    ↓
Task IF Router
    ↓
Opponent game_task receives AC_GAME_RF24_MSG_RECEIVED
```

### Adding New Features

To add a new game feature:

1. Define new signals in `app.h` (AC_GAME_*)
2. Add state variables to `game_state_t` in `task_game.h`
3. Implement handlers in `task_game.cpp`
4. Update display in `scr_game.cpp`
5. Test with both boards wirelessly connected

## License

Part of the AK Embedded Base Kit project.

## Credits

Implemented for the AK Foundation embedded training program.

---

**Last Updated**: July 2026
**Game Version**: 1.0
**Firmware Version**: See app.h APP_VER
