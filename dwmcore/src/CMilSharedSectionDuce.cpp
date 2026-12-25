// docs/CMilSharedSectionDuce.md (OpenDWM; 10240's CSharedSection)

#include "CMilSharedSectionDuce.h"

CMilSharedSectionDuce::~CMilSharedSectionDuce()
{
    Unmap();
}

bool CMilSharedSectionDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_SHAREDSECTION;
}

void CMilSharedSectionDuce::Unmap()
{
    if (m_pbView)
        UnmapViewOfFile(m_pbView);
    m_pbView = nullptr;
    m_cbView = 0;
    m_fWritable = false;
}

// 10240's CSharedSection::ProcessUpdate (0x180084A64) keeps the handle, and its OnChanged (0x180084970) maps the view
// writable (an expression's cache is written there, D7e2) and closes the handle. Ours maps the view here, and leaves the
// handle to its sender: a view keeps its section alive without one. A section that cannot be mapped writable is mapped
// read-only (10240 has no view then): the primitives and the programs read it, a cache in it is refused. A section that
// cannot be mapped has no view; the command still succeeds, as 10240's.
HRESULT CMilSharedSectionDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_SHAREDSECTION *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    Unmap();
    HANDLE hSection = reinterpret_cast<HANDLE>(pCmd->hSection);
    if (hSection && pCmd->cbSection)
    {
        m_pbView = static_cast<BYTE *>(MapViewOfFile(hSection, FILE_MAP_WRITE, 0, 0, pCmd->cbSection));
        m_fWritable = m_pbView != nullptr;
        if (!m_pbView)
            m_pbView = static_cast<BYTE *>(MapViewOfFile(hSection, FILE_MAP_READ, 0, 0, pCmd->cbSection));
        if (m_pbView)
            m_cbView = pCmd->cbSection;
    }
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

const BYTE *CMilSharedSectionDuce::Resolve(UINT ib, UINT cb) const
{
    if (!m_pbView || ib >= m_cbView || cb > m_cbView - ib)
        return nullptr;
    return m_pbView + ib;
}

// OpenDWM: Resolve for a view dwmcore writes; nullptr for a read-only view too.
BYTE *CMilSharedSectionDuce::ResolveWritable(UINT ib, UINT cb) const
{
    return m_fWritable && Resolve(ib, cb) ? m_pbView + ib : nullptr;
}
