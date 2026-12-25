// docs/CMilRectangleGeometryDuce.md

#include "CMilRectangleGeometryDuce.h"
#include "CMilExpressionValue.h"
#include "CMilSlaveHandleTable.h"
#include "CFigureData.h"
#include "CRectangle.h"
#include "CShape.h"
#include "MilMath.h"
#include "VectorShape.h"

#include <string.h>

// 0x7FF4E105AB8 CMilRectangleGeometryDuce::~CMilRectangleGeometryDuce
CMilRectangleGeometryDuce::~CMilRectangleGeometryDuce()
{
    UnRegisterNotifiers();
    if (m_pOwnedShape)
        delete m_pOwnedShape;
}

// 0x7FF4E105A38 CMilRectangleGeometryDuce::IsOfType
bool CMilRectangleGeometryDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_RECTANGLEGEOMETRY || type == TYPE_GEOMETRY;
}

// 0x7FF4E105A50 CMilRectangleGeometryDuce::UnRegisterNotifiers
void CMilRectangleGeometryDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pRectAnimations);
    m_transform.UnRegister(this);
}

// 0x7FF4E105BE0 CMilRectangleGeometryDuce::ProcessUpdate
HRESULT CMilRectangleGeometryDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_RECTANGLEGEOMETRY *pCmd)
{
    HRESULT hr = S_OK;
    MILCMD_RECTANGLEGEOMETRY cmd = *pCmd;

    UnRegisterNotifiers();

    m_rect = cmd.rect;
    if (cmd.hRectAnimations)
    {
        m_pRectAnimations = static_cast<CMilSlaveRect *>(pTable->GetResource(cmd.hRectAnimations, TYPE_RECTRESOURCE));
        if (!m_pRectAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 1940);
    }
    else
    {
        m_pRectAnimations = nullptr;
    }

    IFC(RegisterNotifiers(pTable), 1950);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// OpenDWM: 10240's RECTANGLEGEOMETRY_SETRECTANGLE's radii (CRectangleGeometry::ProcessSetRectangle 0x180014E00).
HRESULT CMilRectangleGeometryDuce::ProcessSetRadii(CMilSlaveHandleTable *pTable,
                                                   const MILCMD_RECTANGLEGEOMETRY_SETRADII *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (memcmp(m_rgRadii, pCmd->radii, sizeof(m_rgRadii)) != 0)
    {
        memcpy(m_rgRadii, pCmd->radii, sizeof(m_rgRadii));
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// OpenDWM: 10240's CRectangleGeometry::SetProperty (0x180107D70). 10240 keeps the edges; ours keeps a position and a
// size, so moving the left or top edge keeps the right or bottom one where it was. The corner radii (4..11) are
// MILCMD_RECTANGLEGEOMETRY_SETRADII's, in its order.
HRESULT CMilRectangleGeometryDuce::SetProperty(UINT property, float value)
{
    double left = m_rect.X, top = m_rect.Y;
    double right = m_rect.X + m_rect.Width, bottom = m_rect.Y + m_rect.Height;
    switch (property)
    {
    case MilAnimatedProperty::RectangleLeft:
        left = value;
        break;
    case MilAnimatedProperty::RectangleTop:
        top = value;
        break;
    case MilAnimatedProperty::RectangleRight:
        right = value;
        break;
    case MilAnimatedProperty::RectangleBottom:
        bottom = value;
        break;
    case MilAnimatedProperty::RectangleTrimStart:
    case MilAnimatedProperty::RectangleTrimEnd:
    case MilAnimatedProperty::RectangleTrimOffset:
    {
        float &trim = m_rgTrim[property - MilAnimatedProperty::RectangleTrimStart];
        const float rNew = property == MilAnimatedProperty::RectangleTrimEnd ? value - 1.0f : value;
        if (trim != rNew)
        {
            trim = rNew;
            NotifyOnChanged(NotificationEventArgs::None);
        }
        return S_OK;
    }
    default:
        if (property >= MilAnimatedProperty::RectangleRadiusFirst && property <= MilAnimatedProperty::RectangleRadiusLast)
        {
            float &radius = m_rgRadii[property - MilAnimatedProperty::RectangleRadiusFirst];
            if (radius != value)
            {
                radius = value;
                NotifyOnChanged(NotificationEventArgs::None);
            }
            return S_OK;
        }
        return TraceHR(E_INVALIDARG, 40981);
    }
    SetRect({left, top, right - left, bottom - top});
    return S_OK;
}

// OpenDWM: 19041's CRectangleGeometry::SetProperty (0x1801E8410), whose rectangle may also be a position and a size.
HRESULT CMilRectangleGeometryDuce::SetProperty(UINT property, UINT valueType, const float *pValue)
{
    if (valueType == MilExpressionType::Scalar)
        return SetProperty(property, *pValue);
    if (valueType != MilExpressionType::Vector2)
        return TraceHR(E_INVALIDARG, 40983);
    switch (property)
    {
    case MilAnimatedProperty::RectangleOffset:
        SetRect({pValue[0], pValue[1], m_rect.Width, m_rect.Height});
        return S_OK;
    case MilAnimatedProperty::RectangleSize:
        SetRect({m_rect.X, m_rect.Y, pValue[0], pValue[1]});
        return S_OK;
    case MilAnimatedProperty::RectangleCornerRadius:
    {
        float rgRadii[8];
        for (UINT i = 0; i < 8; ++i)
            rgRadii[i] = pValue[i & 1];
        if (memcmp(m_rgRadii, rgRadii, sizeof(m_rgRadii)) != 0)
        {
            memcpy(m_rgRadii, rgRadii, sizeof(m_rgRadii));
            NotifyOnChanged(NotificationEventArgs::None);
        }
        return S_OK;
    }
    default:
        return TraceHR(E_INVALIDARG, 40984);
    }
}

void CMilRectangleGeometryDuce::SetRect(const MilPointAndSizeD &rect)
{
    if (memcmp(&rect, &m_rect, sizeof(rect)) != 0)
    {
        m_rect = rect;
        NotifyOnChanged(NotificationEventArgs::None);
    }
}

// OpenDWM: 10240's CRectangleGeometry::GetSourcePropertyValue (0x180107CC0) through GetProperty (0x180107C00): an edge
// or a corner radius, a float; 19041's position or size, a vector2.
HRESULT CMilRectangleGeometryDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const
{
    double value;
    switch (property)
    {
    case MilAnimatedProperty::RectangleLeft:
        value = m_rect.X;
        break;
    case MilAnimatedProperty::RectangleTop:
        value = m_rect.Y;
        break;
    case MilAnimatedProperty::RectangleRight:
        value = m_rect.X + m_rect.Width;
        break;
    case MilAnimatedProperty::RectangleBottom:
        value = m_rect.Y + m_rect.Height;
        break;
    case MilAnimatedProperty::RectangleOffset:
    {
        const float rgf[2] = {static_cast<float>(m_rect.X), static_cast<float>(m_rect.Y)};
        return pValue->Set(MilExpressionType::Vector2, rgf);
    }
    case MilAnimatedProperty::RectangleSize:
    {
        const float rgf[2] = {static_cast<float>(m_rect.Width), static_cast<float>(m_rect.Height)};
        return pValue->Set(MilExpressionType::Vector2, rgf);
    }
    case MilAnimatedProperty::RectangleCornerRadius:
        return pValue->Set(MilExpressionType::Vector2, m_rgRadii);
    case MilAnimatedProperty::RectangleTrimStart:
    case MilAnimatedProperty::RectangleTrimEnd:
    case MilAnimatedProperty::RectangleTrimOffset:
        value = m_rgTrim[property - MilAnimatedProperty::RectangleTrimStart] +
                (property == MilAnimatedProperty::RectangleTrimEnd ? 1.0f : 0.0f);
        break;
    default:
        if (property < MilAnimatedProperty::RectangleRadiusFirst || property > MilAnimatedProperty::RectangleRadiusLast)
            return TraceHR(E_INVALIDARG, 40982);
        value = m_rgRadii[property - MilAnimatedProperty::RectangleRadiusFirst];
        break;
    }
    pValue->SetScalar(static_cast<float>(value));
    return S_OK;
}

// 0x7FF4E105C64 CMilRectangleGeometryDuce::RegisterNotifiers
HRESULT CMilRectangleGeometryDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    return TraceHR(RegisterNotifier(m_pRectAnimations), 1974);
}

namespace
{
// PORT10: OpenDWM (docs/dcomp-plan.md D4). A rectangle whose corners are quarter ellipses of their own radii, as 10240
// cuts them (CRoundedRectangleShape::BuildRoundedRectangleShape 0x18014B61C): one figure clockwise from the left side
// below the top left corner, each radius clamped to half the side, as Windows 7's rounded rectangles
// (CFigureData::InitBufferWithRoundedRectanglePoints). A corner with a radius of 0 or less is square, as in 10240. Radii
// over half the side differ: 10240 cuts each corner within the rectangle.
// Windows 7's rasterizer takes lines only (CFigureBase::Populate draws a Bezier as a line to its first control point), so
// each quarter ellipse is a polyline within 1/32 of a unit of it (a soft clip's coverage shows more): n segments of
// angle a deviate by r (1 - cos(a / 2)), about r a^2 / 8, which is 1/32 for n = pi sqrt(r).
HRESULT AddRoundedRectangle(CShape *pShape, const CMilRectF &rc, const float (&rgRadii)[8])
{
    const float c_rHalfPi = 1.5707963f;
    const UINT c_cMaxSegments = 128;
    // Clockwise, each with the direction into the rectangle and its radii in MILCMD_RECTANGLEGEOMETRY_SETRADII.
    struct Corner
    {
        float x, y, dx, dy;
        UINT iRadii;
    };
    const Corner rgCorners[4] = {{rc.left, rc.top, 1.0f, 1.0f, 0},
                                 {rc.right, rc.top, -1.0f, 1.0f, 2},
                                 {rc.right, rc.bottom, -1.0f, -1.0f, 6},
                                 {rc.left, rc.bottom, 1.0f, -1.0f, 4}};
    HRESULT hr;
    CFigureData *pFigure = nullptr;
    IFC(pShape->AddFigure(pFigure), 41301);
    for (UINT i = 0; i < 4; ++i)
    {
        const Corner &corner = rgCorners[i];
        float rx = rgRadii[corner.iRadii];
        float ry = rgRadii[corner.iRadii + 1];
        if (!(rx > 0.0f) || !(ry > 0.0f))
            rx = ry = 0.0f;
        ClampRoundedRectangleRadius(rc.right - rc.left, rx);
        ClampRoundedRectangleRadius(rc.bottom - rc.top, ry);

        // From the ellipse's centre, angle t gives the point (-rx cos t, -ry sin t) towards the corner: from the vertical
        // side (t = 0) to the horizontal one. The first corner and the third go that way, the others the other way.
        float centerX = corner.x + corner.dx * rx;
        float centerY = corner.y + corner.dy * ry;
        bool fFromVertical = i % 2 == 0;
        UINT cSegments = 0;
        if (rx > 0.0f)
        {
            float rSegments = 2.0f * c_rHalfPi * sqrtf(rx > ry ? rx : ry);
            cSegments = rSegments < static_cast<float>(c_cMaxSegments) ? static_cast<UINT>(rSegments) + 1 : c_cMaxSegments;
        }
        for (UINT k = 0; k <= cSegments; ++k)
        {
            float t = cSegments ? c_rHalfPi * k / cSegments : 0.0f;
            float u = fFromVertical ? cosf(t) : sinf(t);
            float v = fFromVertical ? sinf(t) : cosf(t);
            float x = centerX - corner.dx * rx * u;
            float y = centerY - corner.dy * ry * v;
            if (i == 0 && k == 0)
                IFC(pFigure->StartAt(x, y), 41302);
            else
                IFC(pFigure->LineTo(x, y, false), 41303);
        }
    }
    IFC(pFigure->Close(), 41305);
Cleanup:
    return hr;
}

bool HasRoundedCorners(const float (&rgRadii)[8])
{
    // 10240's CRectangleGeometry::IsRoundedRectangleGeometry (0x180014E8C).
    for (float radius : rgRadii)
    {
        if (radius > 0.0f)
            return true;
    }
    return false;
}
}

// OpenDWM: 10240's CGeometry::ProcessSetTransform (0x180107A8C).
HRESULT CMilRectangleGeometryDuce::ProcessSetTransform(CMilSlaveHandleTable *pTable,
                                                       const MILCMD_GEOMETRY_SETTRANSFORM *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_transform.Set(this, *pCmd);
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// OpenDWM: 19041's CGeometry::ProcessSetTransform (0x1800D52F0).
HRESULT CMilRectangleGeometryDuce::ProcessSetTransformResource(CMilSlaveHandleTable *pTable,
                                                               const MILCMD_GEOMETRY_SETTRANSFORMRESOURCE *pCmd)
{
    HRESULT hr = m_transform.SetResource(pTable, this, *pCmd);
    if (SUCCEEDED(hr))
        NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// OpenDWM: 19041's CRectangleGeometry::ProcessSetRectangle (0x1800C8758) mode flags.
HRESULT CMilRectangleGeometryDuce::ProcessSetMode(CMilSlaveHandleTable *pTable,
                                                  const MILCMD_RECTANGLEGEOMETRY_SETMODE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    bool fInset = pCmd->fUseInset != 0;
    bool fRadius = pCmd->fUseCornerRadius != 0;
    if (m_fUseInset != fInset || m_fUseCornerRadius != fRadius)
    {
        m_fUseInset = fInset;
        m_fUseCornerRadius = fRadius;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

void CMilRectangleGeometryDuce::SetInsetLayoutSize(float width, float height)
{
    if (m_fUseInset && (m_insetWidth != width || m_insetHeight != height))
    {
        m_insetWidth = width;
        m_insetHeight = height;
        SetDirty();
    }
}

// 0x7FF4E11BF58 CMilRectangleGeometryDuce::GetShapeDataCore
// A CRectangle of the rect; an empty shape when the size is negative or NaN or the position NaN.
// PORT10: a rectangle with rounded corners (OpenDWM's radii, D4) is a CShape of one rounded figure; a clip's transform
// (D7a) gives the shape under it (10240's CGeometry::GetShapeDataNoRef 0x180058BBC).
HRESULT CMilRectangleGeometryDuce::GetShapeDataCore(CShapeBase **ppShape)
{
    HRESULT hr;
    MilPointAndSizeF rect;
    CShapeBase *pShape = nullptr;
    CShape *pTransformed = nullptr;
    *ppShape = nullptr;

    IFC(GetRectangleCurrentValue(&m_rect, m_pRectAnimations, &rect), 77);

    // 19041 InsetClip (CRectangleGeometry::GetShapeDataCore 0x1800821C0): right and bottom are insets from the visual's
    // layout size (stored as X + Width = rightInset, Y + Height = bottomInset).
    if (m_fUseInset)
    {
        const float left = rect.X;
        const float top = rect.Y;
        const float rightInset = rect.X + rect.Width;
        const float bottomInset = rect.Y + rect.Height;
        rect.Width = (m_insetWidth - rightInset) - left;
        rect.Height = (m_insetHeight - bottomInset) - top;
    }

    // comiss/jb on the sizes and ucomiss x, x on the position: NaN takes the empty path.
    if (!(rect.Width >= 0.0f) || !(rect.Height >= 0.0f) || rect.X != rect.X || rect.Y != rect.Y)
    {
        pShape = HeapNew<CShape>();
        if (!pShape)
            IFCFAIL(E_OUTOFMEMORY, 82);
    }
    else if (HasRoundedCorners(m_rgRadii))
    {
        CShape *pRounded = HeapNew<CShape>();
        pShape = pRounded;
        if (!pRounded)
            IFCFAIL(E_OUTOFMEMORY, 41306);
        CMilRectF rc(rect.X, rect.Y, rect.Width + rect.X, rect.Height + rect.Y);
        IFC(AddRoundedRectangle(pRounded, rc, m_rgRadii), 41307);
    }
    else
    {
        CRectangle *pRectangle = HeapNew<CRectangle>();
        pShape = pRectangle;
        if (!pRectangle)
            IFCFAIL(E_OUTOFMEMORY, 88);

        MilRectF rc = { rect.X, rect.Y, rect.Width + rect.X, rect.Height + rect.Y };
        hr = pRectangle->m_figure.Set(rc, 0.0f);
        if (FAILED(hr))
            DoStackCapture(hr, 339);
        IFC(hr, 92);
    }

    if (m_rgTrim[0] != 0.0f || m_rgTrim[1] != 0.0f)
    {
        IFC(BuildOutline(&pTransformed), 44691);
        delete pShape;
        pShape = nullptr;
        CShape *pFlat = nullptr;
        hr = VectorShape::Flatten(*pTransformed, &pFlat);
        delete pTransformed;
        pTransformed = pFlat;
        IFC(hr, 44692);
    }
    else
    {
        IFC(m_transform.Apply(*pShape, &pTransformed, m_insetWidth, m_insetHeight), 41841);
    }
    if (pTransformed)
    {
        delete pShape;
        pShape = pTransformed;
    }

    if (m_pOwnedShape)
        delete m_pOwnedShape;
    m_pOwnedShape = pShape;
    *ppShape = pShape;
    pShape = nullptr;

Cleanup:
    if (pShape)
        delete pShape;
    return hr;
}

// OpenDWM (docs/CMilNode.md): 19041's shape visual draws the rectangle as Direct2D outlines it: a square one from its
// left top corner clockwise, a rounded one from the end of its left top corner, its corners quarter ellipses, a radius at
// most half the side.
HRESULT CMilRectangleGeometryDuce::BuildOutline(CShape **ppShape)
{
    HRESULT hr = S_OK;
    CFigureData *pFigure = nullptr;
    const float left = static_cast<float>(m_rect.X), top = static_cast<float>(m_rect.Y);
    const float width = static_cast<float>(m_rect.Width), height = static_cast<float>(m_rect.Height);
    const float right = left + width, bottom = top + height;
    *ppShape = nullptr;
    CShape *pShape = HeapNew<CShape>();
    if (!pShape)
        IFCFAIL(E_OUTOFMEMORY, 44693);
    if (width >= 0.0f && height >= 0.0f && !HasRoundedCorners(m_rgRadii))
    {
        const MilPoint2F rgLines[3] = {{right, top}, {right, bottom}, {left, bottom}};
        IFC(pShape->AddFigure(pFigure), 44694);
        IFC(pFigure->StartAt(left, top), 44695);
        for (const MilPoint2F &pt : rgLines)
            IFC(pFigure->LineTo(pt.X, pt.Y, false), 44696);
        IFC(pFigure->Close(), 44697);
    }
    else if (width >= 0.0f && height >= 0.0f)
    {
        // The corners clockwise from the right top one: the corner, the directions of the sides that meet there, and its
        // radii.
        struct Corner
        {
            float x, y, inX, inY, outX, outY;
            UINT iRadii;
        };
        const Corner rgCorners[4] = {{right, top, 1.0f, 0.0f, 0.0f, 1.0f, 2},
                                     {right, bottom, 0.0f, 1.0f, -1.0f, 0.0f, 6},
                                     {left, bottom, -1.0f, 0.0f, 0.0f, -1.0f, 4},
                                     {left, top, 0.0f, -1.0f, 1.0f, 0.0f, 0}};
        const float c_rKappa = 1.0f - 0.5522847498f;
        float rgRadii[8];
        for (UINT i = 0; i < 8; i += 2)
        {
            rgRadii[i] = m_rgRadii[i];
            rgRadii[i + 1] = m_rgRadii[i + 1];
            if (!(rgRadii[i] > 0.0f) || !(rgRadii[i + 1] > 0.0f))
                rgRadii[i] = rgRadii[i + 1] = 0.0f;
            ClampRoundedRectangleRadius(width, rgRadii[i]);
            ClampRoundedRectangleRadius(height, rgRadii[i + 1]);
        }
        IFC(pShape->AddFigure(pFigure), 44698);
        IFC(pFigure->StartAt(left + rgRadii[0], top), 44699);
        for (const Corner &corner : rgCorners)
        {
            const float rx = rgRadii[corner.iRadii], ry = rgRadii[corner.iRadii + 1];
            const float inX = corner.inX * rx, inY = corner.inY * ry, outX = corner.outX * rx, outY = corner.outY * ry;
            IFC(pFigure->LineTo(corner.x - inX, corner.y - inY, false), 44700);
            if (rx > 0.0f)
            {
                const MilPoint2F rgPoints[3] = {{corner.x - inX * c_rKappa, corner.y - inY * c_rKappa},
                                                {corner.x + outX * c_rKappa, corner.y + outY * c_rKappa},
                                                {corner.x + outX, corner.y + outY}};
                IFC(pFigure->AddSegments(3, 1, rgPoints, MilCoreSeg::TypeBezier, false), 44701);
            }
        }
        IFC(pFigure->Close(), 44702);
    }
    IFC(VectorShape::Finish(&pShape, m_transform, m_rgTrim[0], m_rgTrim[1] + 1.0f, m_rgTrim[2]), 44703);
    *ppShape = pShape;
    pShape = nullptr;
Cleanup:
    if (pShape)
        delete pShape;
    return hr;
}
