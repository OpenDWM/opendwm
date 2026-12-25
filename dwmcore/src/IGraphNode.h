#pragma once

// A node of the visual tree as the graph walkers see it (CGraphWalker, layer 9). CMilVisual implements it at +0x20; the
// vtable 0x7FF4E17A448 (named CWindowNode::`vftable'{for `IGraphNode'} by the PDB) serves visuals and window nodes.

#include "dwmcore.h"

struct IGraphNode
{
    virtual UINT GetChildrenCount() const = 0;          // +0x00
    virtual IGraphNode *GetChildAt(UINT index) = 0;     // +0x08
    // Enters the node: false when the walk is already inside it (a cycle).
    virtual bool EnterNode() = 0;                       // +0x10
    virtual void LeaveNode() = 0;                       // +0x18
    virtual bool CanEnterNode() const = 0;              // +0x20
};
