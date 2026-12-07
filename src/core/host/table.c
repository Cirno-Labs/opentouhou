#include "core/host/table.h"

static const HOST *m_Host;

void Host_Use(const HOST *const host)
{
    m_Host = host;
}

#define HOST_DEFINE_VOID(ret, name, field, params, args)                       \
    ret Host_##name params                                                     \
    {                                                                          \
        m_Host->field args;                                                    \
    }
#define HOST_DEFINE(ret, name, field, params, args)                            \
    ret Host_##name params                                                     \
    {                                                                          \
        return m_Host->field args;                                             \
    }

HOST_VOID_CALLS(HOST_DEFINE_VOID)
HOST_CALLS(HOST_DEFINE)
