// docs/CMilMatrixTransformDuce.md

#include "CMilMatrixTransformDuce.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E151C68 CMilMatrixTransformDuce::~CMilMatrixTransformDuce
CMilMatrixTransformDuce::~CMilMatrixTransformDuce()
{
    UnRegisterNotifiers();
}

// 0x7FF4E14AD80 CMilMatrixTransformDuce::IsOfType
bool CMilMatrixTransformDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_MATRIXTRANSFORM || type == TYPE_TRANSFORM;
}

// 0x7FF4E14ED34 CMilMatrixTransformDuce::UnRegisterNotifiers
void CMilMatrixTransformDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pMatrixAnimations);
}

// 0x7FF4E14EC44 CMilMatrixTransformDuce::ProcessUpdate
HRESULT CMilMatrixTransformDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_MATRIXTRANSFORM *pCmd)
{
    HRESULT hr = S_OK;
    MILCMD_MATRIXTRANSFORM cmd = *pCmd;

    UnRegisterNotifiers();

    m_matrix3x2 = cmd.matrix;
    if (cmd.hMatrixAnimations)
    {
        m_pMatrixAnimations =
            static_cast<CMilSlaveMatrix *>(pTable->GetResource(cmd.hMatrixAnimations, TYPE_MATRIXRESOURCE));
        if (!m_pMatrixAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 1864);
    }
    else
    {
        m_pMatrixAnimations = nullptr;
    }

    IFC(RegisterNotifiers(pTable), 1874);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// OpenDWM: 10240's CMatrixTransform::SetProperty (0x18011FC10).
HRESULT CMilMatrixTransformDuce::SetProperty(UINT property, float value)
{
    if (property > MilAnimatedProperty::MatrixDY)
        return TraceHR(E_INVALIDARG, 40956);
    double *pField = &m_matrix3x2.S_11 + (property - MilAnimatedProperty::MatrixM11);
    if (*pField != value)
    {
        *pField = value;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 0x7FF4E14ED00 CMilMatrixTransformDuce::RegisterNotifiers
HRESULT CMilMatrixTransformDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    return TraceHR(RegisterNotifier(m_pMatrixAnimations), 1898);
}

// 0x7FF4E151C94 CMilMatrixTransformDuce::GetMatrixCore
// The 3x2 matrix (the animation's when there is one) as a 4x4 float matrix.
HRESULT CMilMatrixTransformDuce::GetMatrixCore(CMILMatrix *pMatrix)
{
    _MilMatrix3x2D m3x2;
    const _MilMatrix3x2D *p = &m_matrix3x2;
    if (m_pMatrixAnimations)
    {
        m3x2 = m_pMatrixAnimations->m_value;
        p = &m3x2;
    }

    float *m = pMatrix->m;
    m[0] = static_cast<float>(p->S_11);
    m[1] = static_cast<float>(p->S_12);
    m[2] = 0.0f;
    m[3] = 0.0f;
    m[4] = static_cast<float>(p->S_21);
    m[5] = static_cast<float>(p->S_22);
    m[6] = 0.0f;
    m[7] = 0.0f;
    m[8] = 0.0f;
    m[9] = 0.0f;
    m[10] = 1.0f;
    m[11] = 0.0f;
    m[12] = static_cast<float>(p->DX);
    m[13] = static_cast<float>(p->DY);
    m[14] = 0.0f;
    m[15] = 1.0f;
    return S_OK;
}
