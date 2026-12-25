#pragma once

// What the tests send dwmredir, as events: a window or sprite handle, its neighbours, and what else the event says
// (docs/dwmredir.md section 5). WindowTests.cpp turns each into the port message win32k or dwmapi would send.

#include <windows.h>

namespace Events
{
    // Each kind is the id of the message win32k or dwmapi sends.
    enum Kind : UINT
    {
        KindCreateSprite = 0x40000002,
        KindZorderSprite = 0x40000005,
        KindUpdateSprite = 0x40000006,  // rgu: flags, has window info, window rectangle, attribute flags, packed bytes. hSecond style, hThird surface
        KindShowSprite = 0x40000007,
        KindChildCreate = 0x40000010,
        KindChildLink = 0x40000011,
        KindChildUnlink = 0x40000012,
        KindBlurBehind = 0x40000020,
    };

    // Handles are small numbers: window i is c_hwndBase + i * 2, sprite i is c_hspriteBase + i * 2. 0 is the null handle.
    const UINT c_hwndBase = 0x10010;
    const UINT c_hspriteBase = 0x20010;

    struct Event
    {
        Kind kind;
        UINT hFirst;    // the window or sprite the event is about
        UINT hSecond;   // a parent, owner, neighbour or ghost's source
        UINT hThird;    // an insert-after
        UINT rgu[8];    // what else the event says
    };

}
