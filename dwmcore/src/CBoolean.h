#pragma once

// docs/CBoolean.md: COutline with a classifier that applies a combine mode (CShapeBase::Combine). The chains of the
// two operands carry the operand index in flag bit 0 (CChainPool::m_wFlags, switched by CChainPool::SetNext between
// populating A and B); each operand is classified by its own fill rule, and the combine mode then discards or flips
// the boundaries. Vtable 0x7FF4E17ABB0 (the destructor, then COutline's).

#include "COutline.h"
#include "milcore.h"

class CBoolean : public COutline
{
public:
    // Vtable 0x7FF4E17E3A0: the destructor, Classify.
    class CBooleanClassifier : public CScanner::CClassifier
    {
    public:
        CBooleanClassifier(MilCombineMode::Enum mode);

        void Classify(CChain *pLeftNeighbour, CChain *pFirst, CChain *pLeft) override;
        void ClassifyChain(CChain *pChain);

        MilCombineMode::Enum m_mode;    // +0x08
        CChain *m_rgpPending[2];        // +0x10 per operand: the junction's first ending chain, continued by the next
                                        //       starting chain of that operand
        CChain *m_rgpLast[2];           // +0x20 per operand: the last classified chain (left of the next one)
        bool m_rgfInside[2];            // +0x30 per operand: the region right of m_rgpLast is inside the operand
    };

    CBoolean(CShape *pShape, double rTolerance, MilCombineMode::Enum mode);

    CBooleanClassifier m_booleanClassifier;     // +0x248
};
static_assert(sizeof(CBoolean::CBooleanClassifier) == 0x38, "CBooleanClassifier layout");
static_assert(offsetof(CBoolean, m_booleanClassifier) == 0x248, "CBoolean layout");
static_assert(sizeof(CBoolean) == 0x280, "CBoolean layout");
