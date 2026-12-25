// docs/ClipTransform.md (OpenDWM)

#include "ClipTransform.h"
#include "CMilComponentTransform2DDuce.h"
#include "CMilSlaveHandleTable.h"
#include "CMilSlaveResource.h"
#include "CMilTransform3DDuce.h"
#include "CShape.h"
#include "Instrumentation.h"
#include "WPF.h"
#include "milcore.h"

void ClipTransform::Set(CMilSlaveResource *pOwner, const MILCMD_GEOMETRY_SETTRANSFORM &cmd)
{
    UnRegister(pOwner);
    m_matrix.SetToIdentity();
    m_matrix.m[0] = static_cast<float>(cmd.m11);
    m_matrix.m[1] = static_cast<float>(cmd.m12);
    m_matrix.m[4] = static_cast<float>(cmd.m21);
    m_matrix.m[5] = static_cast<float>(cmd.m22);
    m_matrix.m[12] = static_cast<float>(cmd.dx);
    m_matrix.m[13] = static_cast<float>(cmd.dy);
    m_fSet = true;
}

HRESULT ClipTransform::SetResource(CMilSlaveHandleTable *pTable, CMilSlaveResource *pOwner,
                                   const MILCMD_GEOMETRY_SETTRANSFORMRESOURCE &cmd)
{
    CMilSlaveResource *pTransform = nullptr;
    if (cmd.hTransform)
    {
        pTransform = CMilTransform3DDuce::Find(pTable, cmd.hTransform);
        if (!pTransform)
            return TraceHR(UCEERR_MALFORMEDPACKET, 41813);
    }
    if (pTransform != m_pTransform)
    {
        if (pTransform)
        {
            HRESULT hr = pOwner->RegisterNotifier(pTransform);
            if (FAILED(hr))
                return TraceHR(hr, 41814);
        }
        if (m_pTransform)
            pOwner->UnRegisterNotifierInternal(m_pTransform);
        m_pTransform = pTransform;
    }
    m_fSet = false;
    return S_OK;
}

void ClipTransform::UnRegister(CMilSlaveResource *pOwner)
{
    if (m_pTransform)
    {
        pOwner->UnRegisterNotifierInternal(m_pTransform);
        m_pTransform = nullptr;
    }
}

// 10240 combines the shape under the matrix with nothing (CShape::Combine, union): the same area as the shape's figures
// under it.
HRESULT ClipTransform::Apply(const CShapeBase &shape, CShape **ppTransformed, float width, float height) const
{
    HRESULT hr = S_OK;
    CShape *pTransformed = nullptr;
    *ppTransformed = nullptr;
    CMILMatrix matrix;
    if (m_pTransform)
    {
        if (m_pTransform->IsOfType(TYPE_COMPONENTTRANSFORM2D))
            static_cast<CMilComponentTransform2DDuce *>(m_pTransform)->GetMatrixForSize(width, height, &matrix);
        else
            IFC(CMilTransform3DDuce::GetMatrixOf(m_pTransform, &matrix), 41815);
        if (matrix.IsIdentity())
            return S_OK;
    }
    else
    {
        if (!m_fSet || m_matrix.IsIdentity())
            return S_OK;
        matrix = m_matrix;
    }
    pTransformed = HeapNew<CShape>();
    if (!pTransformed)
        IFCFAIL(E_OUTOFMEMORY, 41811);
    IFC(pTransformed->AddShapeData(shape, &matrix), 41812);
    pTransformed->m_fillMode = shape.GetFillMode();
    *ppTransformed = pTransformed;
    pTransformed = nullptr;
Cleanup:
    if (pTransformed)
        delete pTransformed;
    return hr;
}
