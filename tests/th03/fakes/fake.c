#include "tests/th03/fakes/fake.h"

#include <string.h>

typedef struct {
    const char *name;
    int64_t value;
} FAKE_RETURN;

FAKE_SCREENS fake_Screens;

static const char *m_Calls[FAKE_MAX_CALLS];
static int m_CallCount;
static FAKE_RETURN m_Returns[FAKE_MAX_CALLS];
static int m_ReturnCount;

void Fake_Reset(void)
{
    m_CallCount = 0;
    m_ReturnCount = 0;
    memset(&fake_Screens, 0, sizeof(fake_Screens));
}

void Fake_Called(const char *const name)
{
    if (m_CallCount < FAKE_MAX_CALLS) {
        m_Calls[m_CallCount] = name;
        m_CallCount++;
    }
}

int Fake_CallCount(const char *const name)
{
    int count = 0;
    for (int i = 0; i < m_CallCount; i++) {
        if (strcmp(m_Calls[i], name) == 0) {
            count++;
        }
    }
    return count;
}

const char *Fake_CallAt(const int i)
{
    if (i < 0 || i >= m_CallCount) {
        return nullptr;
    }
    return m_Calls[i];
}

int Fake_CallTotal(void)
{
    return m_CallCount;
}

void Fake_SetReturn(const char *const name, const int64_t value)
{
    for (int i = 0; i < m_ReturnCount; i++) {
        if (strcmp(m_Returns[i].name, name) == 0) {
            m_Returns[i].value = value;
            return;
        }
    }
    if (m_ReturnCount < FAKE_MAX_CALLS) {
        m_Returns[m_ReturnCount].name = name;
        m_Returns[m_ReturnCount].value = value;
        m_ReturnCount++;
    }
}

int64_t Fake_GetReturn(const char *const name, const int64_t default_value)
{
    for (int i = 0; i < m_ReturnCount; i++) {
        if (strcmp(m_Returns[i].name, name) == 0) {
            return m_Returns[i].value;
        }
    }
    return default_value;
}
