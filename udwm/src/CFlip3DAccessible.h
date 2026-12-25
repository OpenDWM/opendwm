#pragma once

#include "CBaseObject.h"
#include <oleacc.h>

// docs/CFlip3DAccessible.md: the MSAA object of the Flip3D view: a list whose items (1..n from the front) are the
// windows. Every method reads the view under the DWM lock.
class CFlip3DAccessible : public CBaseObject, public IAccessible
{
public:
    static HRESULT Create(CFlip3DAccessible **ppAccessible);

    // The IAccessible sub-object at +0x10.
    IAccessible *GetAccessible() { return this; }

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // IDispatch (not implemented)
    STDMETHODIMP GetTypeInfoCount(UINT *pctinfo) override;
    STDMETHODIMP GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo **ppTInfo) override;
    STDMETHODIMP GetIDsOfNames(REFIID riid, LPOLESTR *rgszNames, UINT cNames, LCID lcid, DISPID *rgDispId) override;
    STDMETHODIMP Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags, DISPPARAMS *pDispParams,
                        VARIANT *pVarResult, EXCEPINFO *pExcepInfo, UINT *puArgErr) override;

    // IAccessible
    STDMETHODIMP get_accParent(IDispatch **ppdispParent) override;
    STDMETHODIMP get_accChildCount(long *pcountChildren) override;
    STDMETHODIMP get_accChild(VARIANT varChild, IDispatch **ppdispChild) override;
    STDMETHODIMP get_accName(VARIANT varChild, BSTR *pszName) override;
    STDMETHODIMP get_accValue(VARIANT varChild, BSTR *pszValue) override;
    STDMETHODIMP get_accDescription(VARIANT varChild, BSTR *pszDescription) override;
    STDMETHODIMP get_accRole(VARIANT varChild, VARIANT *pvarRole) override;
    STDMETHODIMP get_accState(VARIANT varChild, VARIANT *pvarState) override;
    STDMETHODIMP get_accHelp(VARIANT varChild, BSTR *pszHelp) override;
    STDMETHODIMP get_accHelpTopic(BSTR *pszHelpFile, VARIANT varChild, long *pidTopic) override;
    STDMETHODIMP get_accKeyboardShortcut(VARIANT varChild, BSTR *pszKeyboardShortcut) override;
    STDMETHODIMP get_accFocus(VARIANT *pvarChild) override;
    STDMETHODIMP get_accSelection(VARIANT *pvarChildren) override;
    STDMETHODIMP get_accDefaultAction(VARIANT varChild, BSTR *pszDefaultAction) override;
    STDMETHODIMP accSelect(long flagsSelect, VARIANT varChild) override;
    STDMETHODIMP accLocation(long *pxLeft, long *pyTop, long *pcxWidth, long *pcyHeight, VARIANT varChild) override;
    STDMETHODIMP accNavigate(long navDir, VARIANT varStart, VARIANT *pvarEndUpAt) override;
    STDMETHODIMP accHitTest(long xLeft, long yTop, VARIANT *pvarChild) override;
    STDMETHODIMP accDoDefaultAction(VARIANT varChild) override;
    STDMETHODIMP put_accName(VARIANT varChild, BSTR szName) override;
    STDMETHODIMP put_accValue(VARIANT varChild, BSTR szValue) override;

protected:
    CFlip3DAccessible();
    ~CFlip3DAccessible() override;

    HRESULT GetString(UINT id, BSTR *pbstr);
    void SetWindowIndex(LONG index, VARIANT *pvar);
    HRESULT GetFlip3DWindowBoundingBox(int index, long *px, long *py, long *pcx, long *pcy);
    LONG GetChildrenCount();

    template <typename T, typename... Args> friend T *HeapNew(Args... args);
};
static_assert(sizeof(CFlip3DAccessible) == 0x18, "CFlip3DAccessible layout");
