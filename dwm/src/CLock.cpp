#include "CLock.h"

// 0x100003F20 CLock::CLock
CLock::CLock()
{
    InitializeCriticalSection(&m_cs);
}

// 0x100012C3C CLock::~CLock
CLock::~CLock()
{
    DeleteCriticalSection(&m_cs);
}

// 0x10000A2A8 CLock::Acquire
void CLock::Acquire()
{
    EnterCriticalSection(&m_cs);
}

// 0x10000A44C CLock::Release
void CLock::Release()
{
    LeaveCriticalSection(&m_cs);
}
