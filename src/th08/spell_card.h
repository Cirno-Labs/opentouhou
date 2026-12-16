#pragma once

#include "th08/anm.h"
#include "th08/effect_pool.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the spell card in play: its bonus, its capture and the time orbs
// that a capture adds, its ring, and the banners of spell cards and bombs.

// The bonus that a card whose boss keeps the spell card through its
// callbacks may climb back to.
#define SPELL_CARD_KEPT_BONUS 99999990

// Holds the banner that a bomb shows: the character's portrait in its
// frame, and the bomb's name on its bar.
typedef struct {
    ANM_VM portrait;
    ANM_VM glow;
    ANM_VM frame;
    ANM_VM name;
    ANM_VM bar;
} SPELL_CARD_BOMB_BANNER;

// Holds the banner of the spell card: the boss's portrait, the name on its
// bar, and the bonus with the captures and attempts on the score bar. A
// practised Last Word shows its name twice more.
typedef struct {
    ANM_VM portrait;
    ANM_VM name;
    ANM_VM last_word_names[2];
    ANM_VM bar;
    ANM_VM score_bar;
    ANM_VM score_digit;
} SPELL_CARD_SPELL_BANNER;

typedef struct {
    bool active;
    bool capture; // the bonus is still to win
    bool timed_out;
    bool last_spell; // started while a Last Spell runs
    bool effect_fixed; // the ring stays where opcode 164 put it
    bool bombed; // lost to a bomb
    bool bonus_pending; // the last capture's bonus is not paid yet
    bool captured;
    bool name_only; // shows a name, without a bonus or a capture
    bool bonus_frozen;
    bool boss_faces_swapped; // faces 2 and 3 trade places
    struct ENEMY *enemy; // the boss whose card it is
    int32_t enemy_index; // enemy->index at the start
    int32_t card;
    // Holds the time orbs that the capture adds. The ring drops them
    // around the player before they count.
    int32_t time_orb_bonus;
    // Hold the UTF-8 texts that the start got, which outlive the card:
    // its name, and the notes that a capture in practice stores.
    const char *name;
    const char *note;
    const char *note2;
    EFFECT *effect; // the ring around the boss
    EFFECT *capture_effect; // the ring that closes on the player
    uint32_t bonus;
    uint32_t bonus_step; // what the bonus loses each second
    uint32_t start_bonus; // the most the bonus climbs back to
    int32_t captured_bonus; // paid once capture_effect ends
    TIMER time_left; // counts down from the boss's time callback
    TIMER time_limit;
    SPELL_CARD_BOMB_BANNER bomb_banner;
    SPELL_CARD_SPELL_BANNER spell_banner;
    uint32_t name_color; // fades while the player is under the name
} SPELL_CARD;

extern const SPELL_CARD *const g_SpellCard;

// Adds the update element (priority 12) and the draw element (priority
// 15). Adding clears g_SpellCard and loads face_cdbg.anm and the faces of
// the player's team, except on the next stage, which keeps them, and of
// the stage's bosses or the practised card's; spell card practice loads no
// team faces. The faces take the numbers of GUI_FACE_FIRST_SPRITE.
RESULT SpellCard_Register(void);

// Removes both elements. Removing releases the boss faces, and the rest
// unless the next stage keeps them.
void SpellCard_Remove(void);

// Starts spell card card named name for enemy, with bonus, and the boss's
// portrait face. Clears the bullets to items, starts the stage's spell
// backgrounds and the ring around enemy, and pays the bonus that the last
// capture left. Counts the attempt in the progress with comment; a capture
// in practice stores note and note2. The time limit is enemy's time
// callback, which must be a second or more. The texts must outlive the
// card.
void SpellCard_Start(
    int32_t card, const char *name, int32_t face, uint32_t bonus,
    struct ENEMY *enemy, const char *comment, const char *note,
    const char *note2);

// Shows name on the spell card banner, without a bonus or a capture.
void SpellCard_StartNameOnly(const char *name);

// Ends the spell card. Unless it timed out, clears the bullets and enemies
// for a bonus, and a capture counts in the session and the progress and
// moves the ring onto the player, which pays the bonus and the time orbs
// as it ends; a lost card shows the failed popup and ends a Last Spell.
// Either way, holds the player's bombs for 16 frames, makes the player
// invulnerable for 70 and ends the stage's spell backgrounds.
void SpellCard_End(void);

// Ends the card without a bonus, and its banners: the boss died or its
// slot changed.
void SpellCard_Abort(void);

// Ends the name and the score bar of the spell card banner.
void SpellCard_EndName(void);

// Shows name on the bomb banner, with sprite of face_cdbg.anm and the
// portrait of the team's character face, 0 or 1, or none.
void SpellCard_ShowBombName(int32_t face, const char *name, int32_t sprite);

// Ends the bomb banner.
void SpellCard_EndBombName(void);

// Adds amount to the bonus, up to start_bonus; below it, the bonus also
// loses amount / 120 more each second. Does nothing while the bonus is
// frozen. A collected time orb adds 8000.
void SpellCard_AddBonus(int32_t amount);

// Loses the capture and the bonus as the boss's time callback runs.
void SpellCard_TimeOut(void);

// Loses the capture and the bonus as the player dies.
void SpellCard_LoseCapture(void);

// Loses the capture and the bonus as the player bombs, and marks an active
// card bombed.
void SpellCard_LoseCaptureToBomb(void);

// Makes the bonus climb back to SPELL_CARD_KEPT_BONUS, as a boss starts
// keeping its spell card.
void SpellCard_KeepBonus(void);

// Holds the bonus while frozen is set.
void SpellCard_FreezeBonus(bool frozen);

// Keeps the ring where it is while fixed is set, else lets it follow the
// boss again.
void SpellCard_FixEffect(bool fixed);

// Moves the ring to pos.
void SpellCard_SetEffectPos(VEC3 pos);

// Swaps the boss's two faces, 2 and 3, in the spell card's portrait and
// in the dialogue, as the first dialogue of stage 6B and the Extra stage
// starts. Adding the spell card unswaps them.
void SpellCard_SwapBossFaces(void);

// Returns the first sprite and script of face 0 to 3, as swapped.
int32_t SpellCard_FaceSprite(int32_t face);
