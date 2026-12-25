// docs/CBoolean.md: the boolean combination of two shapes.

#include "CBoolean.h"
#include "Instrumentation.h"

typedef CScanner::CChain CChain;

// Built inline by CShapeBase::Combine (0x7FF4E0D2A18).
CBoolean::CBoolean(CShape *pShape, double rTolerance, MilCombineMode::Enum mode)
    : COutline(pShape, rTolerance), m_booleanClassifier(mode)
{
    m_junction.m_pClassifier = &m_booleanClassifier;
}

// 0x7FF4E0D23DC CBoolean::CBooleanClassifier::CBooleanClassifier
CBoolean::CBooleanClassifier::CBooleanClassifier(MilCombineMode::Enum mode) : m_mode(mode)
{
    m_rgpLast[1] = nullptr;
    m_rgpLast[0] = nullptr;
    m_rgpPending[1] = nullptr;
    m_rgpPending[0] = nullptr;
    m_rgfInside[1] = false;
    m_rgfInside[0] = false;
}

// 0x7FF4E0D240C CBoolean::CBooleanClassifier::Classify
// Per operand: the first ending chain (from pLeftNeighbour rightwards) and the nearest chain left of the junction
// (from pLeft leftwards); then every starting chain in turn.
void CBoolean::CBooleanClassifier::Classify(CChain *pLeftNeighbour, CChain *pFirst, CChain *pLeft)
{
    m_rgpPending[0] = pLeftNeighbour;
    while (m_rgpPending[0] && (m_rgpPending[0]->m_wFlags & 1))
        m_rgpPending[0] = m_rgpPending[0]->m_pRight;
    m_rgpPending[1] = pLeftNeighbour;
    while (m_rgpPending[1] && !(m_rgpPending[1]->m_wFlags & 1))
        m_rgpPending[1] = m_rgpPending[1]->m_pRight;
    m_rgpLast[0] = pLeft;
    while (m_rgpLast[0] && (m_rgpLast[0]->m_wFlags & 1))
        m_rgpLast[0] = m_rgpLast[0]->m_pLeft;
    m_rgpLast[1] = pLeft;
    while (m_rgpLast[1] && !(m_rgpLast[1]->m_wFlags & 1))
        m_rgpLast[1] = m_rgpLast[1]->m_pLeft;
    m_rgfInside[0] = m_rgpLast[0] && !(m_rgpLast[0]->m_wFlags & CScanner::CHAIN_INSIDE_LEFT);
    m_rgfInside[1] = m_rgpLast[1] && !(m_rgpLast[1]->m_wFlags & CScanner::CHAIN_INSIDE_LEFT);
    for (CChain *pChain = pFirst; pChain; pChain = pChain->m_pRight)
        ClassifyChain(pChain);
}

// 0x7FF4E0D25F0 CBoolean::CBooleanClassifier::ClassifyChain
// Classifies the chain by its operand's fill rule, then by whether it lies inside the other operand: discarded
// (CHAIN_DISCARDED) when it is not on the result's boundary, flipped (CHAIN_FLIPPED) when the result's inside is on
// its other side.
void CBoolean::CBooleanClassifier::ClassifyChain(CChain *pChain)
{
    UINT op = pChain->m_wFlags & 1;
    UINT other = 1 - op;
    if (m_rgpPending[op])
    {
        (pChain->*pChain->m_pfnContinue)(m_rgpPending[op]);
        m_rgpPending[op] = nullptr;
    }
    else
    {
        (pChain->*pChain->m_pfnClassify)(m_rgpLast[op]);
    }
    m_rgfInside[op] = !(pChain->m_wFlags & CScanner::CHAIN_INSIDE_LEFT);
    m_rgpLast[op] = pChain;

    if (pChain->m_wFlags & CScanner::CHAIN_REDUNDANT)
        return;
    switch (m_mode)
    {
    case MilCombineMode::Union:
        if (m_rgfInside[other])
            pChain->m_wFlags |= CScanner::CHAIN_DISCARDED;
        break;
    case MilCombineMode::Intersect:
        if (!m_rgfInside[other])
            pChain->m_wFlags |= CScanner::CHAIN_DISCARDED;
        break;
    case MilCombineMode::Xor:
        if (m_rgfInside[other])
            pChain->m_wFlags ^= CScanner::CHAIN_FLIPPED;
        break;
    case MilCombineMode::Exclude:
        if (op == 0)
        {
            if (m_rgfInside[1])
                pChain->m_wFlags |= CScanner::CHAIN_DISCARDED;
        }
        else if (op == 1)
        {
            if (m_rgfInside[0])
                pChain->m_wFlags ^= CScanner::CHAIN_FLIPPED;
            else
                pChain->m_wFlags |= CScanner::CHAIN_DISCARDED;
        }
        break;
    }
}
