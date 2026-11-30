#include "tests/test.h"
#include "th03/audio.h"

static PMD m_Driver;
static uint8_t m_Requests[32];
static size_t m_Count;

void Pmd_Effect(PMD *const pmd, const uint8_t effect)
{
    CHECK(pmd == &m_Driver);
    CHECK(m_Count < ARRAY_SIZE(m_Requests));
    m_Requests[m_Count++] = effect;
}

static void M_Begin(void)
{
    m_Count = 0;
    Audio_InitEffects(&m_Driver);
}

TEST(effect_requests_keep_call_order_and_wait_for_the_update)
{
    M_Begin();
    Audio_PlayEffect(3);
    Audio_PlayEffect(4);
    CHECK_EQ_INT(m_Count, 0);
    Audio_UpdateEffects();
    CHECK_EQ_INT(m_Count, 1);
    CHECK_EQ_INT(m_Requests[0], 3);
    Audio_PlayEffect(9);
    Audio_UpdateEffects();
    CHECK_EQ_INT(m_Count, 2);
    CHECK_EQ_INT(m_Requests[1], 9);
    Audio_PlayEffect(8);
    Audio_PlayEffect(2);
    Audio_UpdateEffects();
    CHECK_EQ_INT(m_Requests[2], 8);
}

TEST(hold_expires_after_its_inclusive_last_frame)
{
    M_Begin();
    Audio_PlayEffect(4);
    Audio_UpdateEffects();
    for (size_t i = 0; i < 3; i++) {
        Audio_UpdateEffects();
    }
    Audio_PlayEffect(1);
    Audio_UpdateEffects();
    CHECK_EQ_INT(m_Count, 1);
    Audio_PlayEffect(1);
    Audio_UpdateEffects();
    CHECK_EQ_INT(m_Count, 2);
    CHECK_EQ_INT(m_Requests[1], 1);
}

TEST(equal_priority_restarts_the_hold_and_reset_leaves_the_voice_alone)
{
    M_Begin();
    Audio_PlayEffect(6);
    Audio_UpdateEffects();
    Audio_PlayEffect(7);
    Audio_UpdateEffects();
    CHECK_EQ_INT(m_Count, 2);
    CHECK_EQ_INT(m_Requests[1], 7);
    Audio_ResetEffects();
    Audio_UpdateEffects();
    CHECK_EQ_INT(m_Count, 2);
    Audio_PlayEffect(1);
    Audio_UpdateEffects();
    CHECK_EQ_INT(m_Requests[2], 1);
}

TEST(null_driver_and_silent_attack_results_issue_no_requests)
{
    M_Begin();
    Audio_InitEffects(nullptr);
    Audio_PlayEffect(8);
    Audio_UpdateEffects();
    CHECK_EQ_INT(m_Count, 0);
    Audio_InitEffects(&m_Driver);
    Audio_PlayEffect(-1);
    Audio_UpdateEffects();
    CHECK_EQ_INT(m_Count, 0);
}
