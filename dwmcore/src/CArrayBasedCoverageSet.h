#pragma once

// docs/CArrayBasedCoverageSet.md: the coverage set of the occlusion pass: the rectangles already drawn over the
// desktop, in drawing order, and the queries on them (covered, partly covered, the visible remainder).

#include "CMILCOMBase.h"
#include "DynArray.h"
#include "TMilRect.h"

class CShapeBase;
class CMILMatrix;
class CParallelogram;

// The interface (vtable 0x7FF4E176590 for CArrayBasedCoverageSet).
struct ICoverageSet : IUnknown
{
    virtual HRESULT Add(const CMilRectF *prc, int order) = 0;                                      // +0x18
    virtual void Clear() = 0;                                                                       // +0x20
    virtual bool IsFullyCovered(const CMilRectF *prc, int order) = 0;                               // +0x28
    virtual bool IsPartiallyCovered(const CMilRectF *prc, int order) = 0;                           // +0x30
    virtual bool IsIntersectionOccluded(const CMilRectF *prc, ICoverageSet *pOther, float rInset) = 0;  // +0x38
    virtual HRESULT ComputeVisibleRegion(const CMilRectF *prc, int order, float rInset, bool *pfReduced,
                                         CParallelogram **rgpPieces, UINT *pcPieces) = 0;          // +0x40
    virtual HRESULT ComputeVisibleGlassRegion(const CShapeBase *pShape, UINT cMaxPieces, const CMILMatrix *pMatrix,
                                              int order, float rInset, CParallelogram **rgpPieces, UINT *pcPieces,
                                              bool *pfReduced) = 0;                                 // +0x48
};

class CArrayBasedCoverageSet : public ICoverageSet, public CMILCOMBase
{
public:
    // A rectangle drawn, and its position in the drawing order.
    struct Entry
    {
        CMilRectF rc;   // +0x00
        int order;      // +0x10
    };

    static HRESULT Create(ICoverageSet **ppSet);

    // IUnknown through CMILCOMBase (the folded adjustor thunks 0x7FF4E140930, 0x7FF4E0B1274, 0x7FF4E0B1284).
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
    {
        return InternalQueryInterface(riid, ppv);
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InternalAddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return InternalRelease(); }

    HRESULT Add(const CMilRectF *prc, int order) override;
    void Clear() override;
    bool IsFullyCovered(const CMilRectF *prc, int order) override;
    bool IsPartiallyCovered(const CMilRectF *prc, int order) override;
    bool IsIntersectionOccluded(const CMilRectF *prc, ICoverageSet *pOther, float rInset) override;
    HRESULT ComputeVisibleRegion(const CMilRectF *prc, int order, float rInset, bool *pfReduced,
                                 CParallelogram **rgpPieces, UINT *pcPieces) override;
    HRESULT ComputeVisibleGlassRegion(const CShapeBase *pShape, UINT cMaxPieces, const CMILMatrix *pMatrix, int order,
                                      float rInset, CParallelogram **rgpPieces, UINT *pcPieces,
                                      bool *pfReduced) override;

    DECLARE_PROCESS_HEAP_DELETE

protected:
    CArrayBasedCoverageSet() : m_entries(m_rgInlineEntries, ARRAYSIZE(m_rgInlineEntries)) {}
    ~CArrayBasedCoverageSet() override {}

    HRESULT HrFindInterface(REFIID riid, void **ppv) override;     // the folded E_NOTIMPL

private:
    bool IsCovered(const CMilRectF *prc, int order, bool fFully);
    static void InsetEntry(const CMilRectF &rcEntry, float rInset, CMilRectF &rc);

public:
    DynArray<Entry, 0> m_entries;       // +0x18
    Entry m_rgInlineEntries[10];        // +0x38
};
static_assert(sizeof(CArrayBasedCoverageSet::Entry) == 0x14, "CArrayBasedCoverageSet::Entry layout");
static_assert(offsetof(CArrayBasedCoverageSet, m_entries) == 0x18, "CArrayBasedCoverageSet layout");
static_assert(sizeof(CArrayBasedCoverageSet) == 0x100, "CArrayBasedCoverageSet layout");
