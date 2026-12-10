#include "th05/spark_pool.h"

#include "th05/background.h"
#include "th05/display/draw.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

#define M_SEEDED_ANGLES 96

typedef enum {
    SPARK_FREE,
    SPARK_ALIVE,
    SPARK_REMOVE,
} SPARK_FLAG;

typedef struct {
    uint8_t flag;
    uint8_t age;
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint16_t angle;
} SPARK;

static struct {
    SPARK slots[64];
    uint16_t ring_offset;
    bool active;
} m_Sparks;

static bool M_Inside(const MATH16_VECTOR center)
{
    return (uint16_t)center.x <= 6144 && (uint16_t)center.y <= 5888;
}

static SPARK *M_Slot(void)
{
    ASSERT(m_Sparks.ring_offset < ARRAY_SIZE(m_Sparks.slots) * 16);
    ASSERT(m_Sparks.ring_offset % 16 == 0);
    return &m_Sparks.slots[m_Sparks.ring_offset / 16];
}

static void M_Advance(void)
{
    m_Sparks.ring_offset = (uint16_t)(m_Sparks.ring_offset + 16);
    if (m_Sparks.ring_offset >= ARRAY_SIZE(m_Sparks.slots) * 16) {
        m_Sparks.ring_offset = 0;
    }
}

static void M_Start(SPARK *const spark, const MATH16_VECTOR center)
{
    spark->flag = SPARK_ALIVE;
    spark->age = 0;
    spark->current = center;
}

void SparkPool_Begin(void)
{
    ASSERT(!m_Sparks.active);
    memset(&m_Sparks, 0, sizeof(m_Sparks));
    m_Sparks.active = true;
}

void SparkPool_End(void)
{
    memset(&m_Sparks, 0, sizeof(m_Sparks));
}

void SparkPool_ResetStage(void)
{
    ASSERT(m_Sparks.active);
    memset(m_Sparks.slots, 0, sizeof(m_Sparks.slots));
}

void SparkPool_SeedAngles(void)
{
    ASSERT(m_Sparks.active);
    for (size_t i = 0; i < M_SEEDED_ANGLES; i++) {
        const uint8_t angle = (uint8_t)Random_U15();
        if (i < ARRAY_SIZE(m_Sparks.slots)) {
            SPARK *const spark = &m_Sparks.slots[i];
            spark->angle = (spark->angle & 0xff00u) | angle;
        }
    }
    m_Sparks.ring_offset &= 0xff00u;
}

void SparkPool_AddRandom(
    const MATH16_VECTOR center, const int16_t radius, uint16_t count)
{
    ASSERT(m_Sparks.active);
    if (!M_Inside(center)) {
        return;
    }
    do {
        SPARK *const spark = M_Slot();
        if (spark->flag == SPARK_FREE) {
            M_Start(spark, center);
            const int16_t speed = Math16_Wrap(radius + (Random_RingU16() & 31));
            spark->velocity = Math16_ToVector(speed, (uint8_t)spark->angle);
        }
        M_Advance();
        count--;
    } while (count != 0);
}

void SparkPool_AddCircle(
    const MATH16_VECTOR center, const int16_t radius, const uint16_t count)
{
    ASSERT(m_Sparks.active);
    if (!M_Inside(center)) {
        return;
    }
    ASSERT(count != 0);
    uint16_t numerator = (uint16_t)(count << 8);
    do {
        SPARK *const spark = M_Slot();
        if (spark->flag == SPARK_FREE) {
            M_Start(spark, center);
            spark->velocity =
                Math16_ToVector(radius, (uint8_t)(numerator / count));
        }
        M_Advance();
        numerator = (uint16_t)(numerator - 256);
    } while (numerator != 0);
}

void SparkPool_Update(void)
{
    ASSERT(m_Sparks.active);
    for (size_t i = 0; i < ARRAY_SIZE(m_Sparks.slots); i++) {
        SPARK *const spark = &m_Sparks.slots[i];
        if (spark->flag == SPARK_FREE) {
            continue;
        }
        if (spark->flag != SPARK_ALIVE) {
            spark->flag = SPARK_FREE;
            continue;
        }
        spark->previous = spark->current;
        spark->current.x = Math16_Wrap(spark->current.x + spark->velocity.x);
        spark->current.y = Math16_Wrap(spark->current.y + spark->velocity.y);
        if ((uint16_t)(spark->current.x + 64) >= 6272
            || (uint16_t)(spark->current.y + 64) >= 6016) {
            spark->flag = SPARK_REMOVE;
            continue;
        }
        spark->velocity.y = Math16_Wrap(spark->velocity.y + 1);
        spark->age++;
        if (spark->age > 40) {
            spark->flag = SPARK_REMOVE;
        }
    }
}

void SparkPool_Invalidate(void)
{
    ASSERT(m_Sparks.active);
    for (size_t i = 0; i < ARRAY_SIZE(m_Sparks.slots); i++) {
        const SPARK *const spark = &m_Sparks.slots[i];
        if (spark->flag != SPARK_FREE) {
            Background_Invalidate(spark->previous, 8, 8);
        }
    }
}

void SparkPool_Draw(const bool scroll_active)
{
    ASSERT(m_Sparks.active);
    for (size_t i = 0; i < ARRAY_SIZE(m_Sparks.slots); i++) {
        const SPARK *const spark = &m_Sparks.slots[i];
        if (spark->flag != SPARK_ALIVE) {
            continue;
        }
        const int16_t left =
            Math16_ToPixel(Math16_Wrap(spark->current.x + 448));
        int16_t top = Math16_ToPixel(Math16_Wrap(spark->current.y + 192));
        if (scroll_active) {
            top = Math16_Wrap(top + g_Background->scroll_line);
        }
        if (top < 0) {
            top += 400;
        } else if (top >= 400) {
            top -= 400;
        }
        Draw_Spark(left, top, spark->age & 7, 12);
    }
}
