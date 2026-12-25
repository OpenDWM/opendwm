// docs/CMilPathGeometryDuce.md

#include "CMilPathGeometryDuce.h"
#include "CMilSlaveHandleTable.h"
#include "CShape.h"

// 0x7FF4E0DCF60 CMilPathGeometryDuce::~CMilPathGeometryDuce
CMilPathGeometryDuce::~CMilPathGeometryDuce()
{
    UnRegisterNotifiers();
}

// 0x7FF4E0DBB0C CMilPathGeometryDuce::IsOfType
bool CMilPathGeometryDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_PATHGEOMETRY || type == TYPE_GEOMETRY;
}

// 0x7FF4E0D7360 CMilPathGeometryDuce::UnRegisterNotifiers
// Frees the path data (it refers to no other resource).
void CMilPathGeometryDuce::UnRegisterNotifiers()
{
    if (m_pPathData)
    {
        WPF::g_pProcessHeap->Free(m_pPathData);
        m_pPathData = nullptr;
    }
    m_cbPathData = 0;
}

// 0x7FF4E0D965C CMilPathGeometryDuce::ProcessUpdate
HRESULT CMilPathGeometryDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_PATHGEOMETRY *pCmd,
                                            const void *pvData, UINT cbData)
{
    HRESULT hr = S_OK;
    MILCMD_PATHGEOMETRY cmd = *pCmd;

    UnRegisterNotifiers();

    m_fillRule = static_cast<MilFillMode::Enum>(cmd.fillRule);
    m_cbPathData = cmd.cbPathData;
    if (m_cbPathData)
    {
        if (m_cbPathData > cbData)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2128);
        IFC(WPF::HrAlloc(0, m_cbPathData, &m_pPathData), 2136);
        memcpy(m_pPathData, pvData, m_cbPathData);
    }

    IFC(RegisterNotifiers(pTable), 2147);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0D9730 CMilPathGeometryDuce::RegisterNotifiers
// The resource list starts with its NULL entry; then the data is checked.
HRESULT CMilPathGeometryDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    HRESULT hr;
    m_resources.SetCount(0);
    IFC(m_resources.Add(nullptr), 2172);
    IFC(RegisterCollectionNotifiers(pTable), 2175);
Cleanup:
    return hr;
}

// 0x7FF4E0D97C0 CMilPathGeometryDuce::RegisterCollectionNotifiers
// Walks the MilPathGeometry: every figure and segment must fit in the data and its back-size must lead to the previous
// one; figures end at their OffsetToLastSegment. Segments are 12 bytes (type 0), lines (type 1, 32 bytes) or poly-lines
// (type 5, 16 + 16 per point). Region data (MilPathGeometryFlags::IsRegionData) has only 3-point poly-lines.
// UCEERR_MALFORMEDPACKET otherwise.
HRESULT CMilPathGeometryDuce::RegisterCollectionNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr = S_OK;
    UINT line;
    SIZE_T cbLeft = m_cbPathData;

    // BUG FIX (dwmcore.md §16.18): the original reads the flags before the size check, through a NULL m_pPathData when
    // the command has no data.
    if (cbLeft < sizeof(MilPathGeometry))
    {
        line = 117;
        goto Malformed;
    }

    {
        const BYTE *pbData = reinterpret_cast<const BYTE *>(m_pPathData);
        bool fRegion = (m_pPathData->Flags & MilPathGeometryFlags::IsRegionData) != 0;
        const BYTE *pb = pbData + sizeof(MilPathGeometry);
        cbLeft -= sizeof(MilPathGeometry);
        const BYTE *pbPreviousFigure = pb;

        for (;;)
        {
            if (cbLeft < sizeof(MilPathFigure))
            {
                if (cbLeft == 0)
                    return hr;
                line = 243;
                goto Malformed;
            }

            const MilPathFigure *pFigure = reinterpret_cast<const MilPathFigure *>(pb);
            const BYTE *pbLastSegment = nullptr;
            if (pb - pFigure->BackSize != pbPreviousFigure)
            {
                line = 142;
                goto Malformed;
            }

            UINT cSegments = pFigure->Count;
            pb += sizeof(MilPathFigure);
            cbLeft -= sizeof(MilPathFigure);
            const BYTE *pbPreviousSegment = pb;

            while (cbLeft >= 12 && cSegments)
            {
                const MilSegment *pSegment = reinterpret_cast<const MilSegment *>(pb);
                pbLastSegment = pb;
                if (fRegion && pSegment->Type != MilSegmentType::PolyLine)
                {
                    line = 162;
                    goto Malformed;
                }
                if (pb - pSegment->BackSize != pbPreviousSegment)
                {
                    line = 171;
                    goto Malformed;
                }

                if (pSegment->Type == 0)
                {
                    pb += 12;
                    cbLeft -= 12;
                }
                else if (pSegment->Type == MilSegmentType::Line)
                {
                    if (cbLeft < 32)
                    {
                        line = 184;
                        goto Malformed;
                    }
                    pb += 32;
                    cbLeft -= 32;
                }
                else if (pSegment->Type == MilSegmentType::PolyLine)
                {
                    UINT cPoints = pSegment->Count;
                    if (!cPoints || (fRegion && cPoints != 3))
                    {
                        line = 198;
                        goto Malformed;
                    }

                    // 16 bytes per point after the 16-byte header, with the original's checked arithmetic.
                    SIZE_T cbPoints = static_cast<SIZE_T>(cPoints) * sizeof(MilPoint2D);
                    SIZE_T cbSegment = cbPoints + sizeof(MilSegment);
                    if (cbLeft >= cbSegment)
                    {
                        pb += cbSegment;
                        cbLeft -= cbSegment;
                    }
                    else
                    {
                        hr = UCEERR_MALFORMEDPACKET;
                        DoStackCapture(hr, 75);
                        DoStackCapture(hr, 200);
                        return hr;
                    }
                }
                else
                {
                    line = 205;
                    goto Malformed;
                }

                pbPreviousSegment = pbLastSegment;
                cSegments--;
            }

            pbPreviousFigure = reinterpret_cast<const BYTE *>(pFigure);
            if (pbLastSegment &&
                reinterpret_cast<const BYTE *>(pFigure) + pFigure->OffsetToLastSegment != pbLastSegment)
            {
                line = 223;
                goto Malformed;
            }
            if (cSegments)
            {
                line = 232;
                goto Malformed;
            }
        }
    }

Malformed:
    hr = UCEERR_MALFORMEDPACKET;
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0D9984 CMilPathGeometryDuce::GetShapeDataCore
HRESULT CMilPathGeometryDuce::GetShapeDataCore(CShapeBase **ppShape)
{
    if (m_pPathData)
    {
        m_geometryData.SetPathData(m_pPathData, m_cbPathData, m_fillRule, nullptr, &m_resources);
        *ppShape = &m_geometryData;
    }
    else
    {
        *ppShape = const_cast<CShape *>(&CShape::s_emptyShape);
    }
    return S_OK;
}
