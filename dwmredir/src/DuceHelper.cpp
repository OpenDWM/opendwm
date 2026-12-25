#include "DuceHelper.h"

#include <string.h>

#include "Instrumentation.h"

namespace
{
    const WCHAR c_szFile[] = L"d:\\w7rtm\\windows\\dwm\\dwm\\redir\\ducehelper.cpp";

    // What a remote channel gets for the commands that cannot cross a machine.
    const HRESULT c_hrUnexpected = (HRESULT)0x8000FFFF;     // E_UNEXPECTED

    // The reply of a capture was not a capture. Not in Instrumentation.h's list: this is the only use.
    const HRESULT c_hrUnexpectedCaptureReply = (HRESULT)0x88980403;

    // Failures that are not worth a stack capture. Once-initialised statics in the original (0x7FF7199C920, built on the
    // first call, and 0x7FF71999034).
    const LONG c_rgCaptureBitsExpected[] = {
        (LONG)0x8007000E,   // E_OUTOFMEMORY, twice in the original
        (LONG)0x8007000E,
        (LONG)0x80070008,
        (LONG)0x800705AA,
        (LONG)0x800705AF,
        (LONG)0xD000009A,
        (LONG)0xD000012D,
        (LONG)0xD0000017,
        (LONG)0xD0000044,
        (LONG)0x88980416,
        (LONG)0x88980413,
        (LONG)0x88980421,
    };
    static_assert(ARRAYSIZE(c_rgCaptureBitsExpected) == 12, "the count the check passes");

    const LONG c_rgRecreateDisplaySetExpected[] = {(LONG)0x88980416};

    // The one line of nearly every sender.
    template <typename TCommand>
    HRESULT Send(TCommand &cmd, MIL_CHANNEL__ *pChannel, UINT line)
    {
        HRESULT hr = MilResource_SendCommand(&cmd, sizeof(cmd), pChannel);
        if (FAILED(hr))
            MilInstrumentationCheckHR(5, nullptr, 0, hr, line);
        return hr;
    }
}

// The assert of a handle. The original's only names what failed, as the message, and goes on to send the command.
#define DUCE_ASSERT(handle, expression, function, line)                                                     \
    do                                                                                                      \
    {                                                                                                       \
        if (!(handle))                                                                                      \
            AssertW(nullptr, L##expression, L"DuceHelper::" L## #function, c_szFile, line);                 \
    } while (0)

// 0x7FF7198173C DuceHelper::IsCrossMachineChannel
// A failed query counts as a local channel, whatever it left in the type.
bool DuceHelper::IsCrossMachineChannel(MIL_CHANNEL__ *pChannel)
{
    MilMarshalType::Enum type;
    HRESULT hr = MilChannel_GetMarshalType(pChannel, &type);
    return (FAILED(hr) ? 0 : (int)type) == MilMarshalType::Remote;
}

// 0x7FF71984C00 DuceHelper::CreateResource
HRESULT DuceHelper::CreateResource(MIL_CHANNEL__ *pChannel, MIL_RESOURCE_TYPE type, HMIL_RESOURCE *phResource)
{
    return MilResource_CreateOrAddRefOnChannel(pChannel, type, phResource);
}

// 0x7FF7198AB74 DuceHelper::AddRefResource
HRESULT DuceHelper::AddRefResource(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hResource)
{
    return MilResource_CreateOrAddRefOnChannel(pChannel, TYPE_NULL, &hResource);
}

// 0x7FF71982C8C DuceHelper::ReleaseResource
HRESULT DuceHelper::ReleaseResource(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hResource)
{
    return MilResource_ReleaseOnChannel(pChannel, hResource, nullptr);
}

// 0x7FF71988664 DuceHelper::CreateTranslateTransform
HRESULT DuceHelper::CreateTranslateTransform(MIL_CHANNEL__ *pChannel, double x, double y, HMIL_RESOURCE *phTransform)
{
    MILCMD_TRANSLATETRANSFORM cmd = {MilCmdTranslateTransform};
    HMIL_RESOURCE hTransform = 0;
    HRESULT hr = CreateResource(pChannel, TYPE_TRANSLATETRANSFORM, &hTransform);
    if (FAILED(hr))
        return TraceHR(hr, 0x6B8);

    cmd.handle = hTransform;
    DUCE_ASSERT(hTransform, "cmd.Handle", CreateTranslateTransform, 0x6BB);
    cmd.x = x;
    cmd.y = y;
    hr = Send(cmd, pChannel, 0x6C4);
    if (SUCCEEDED(hr))
        *phTransform = hTransform;
    return hr;
}

// PORT10: not in the original (19041's channel makes a resource of type 32 for it): a matrix transform.
HRESULT DuceHelper::CreateScaleTransform(MIL_CHANNEL__ *pChannel, double scale, HMIL_RESOURCE *phTransform)
{
    HMIL_RESOURCE hTransform = 0;
    HRESULT hr = CreateResource(pChannel, TYPE_MATRIXTRANSFORM, &hTransform);
    if (FAILED(hr))
        return TraceHR(hr, 40092);
    MILCMD_MATRIXTRANSFORM cmd = {MilCmdMatrixTransform, hTransform, scale, 0.0, 0.0, scale, 0.0, 0.0, 0};
    hr = Send(cmd, pChannel, 40093);
    if (SUCCEEDED(hr))
        *phTransform = hTransform;
    else
        ReleaseResource(pChannel, hTransform);
    return hr;
}

// 0x7FF71985DCC UpdateGeometryFromRegionData
// One closed, fillable rectangle figure per rectangle: its top left is the start point, and a poly line of three points
// walks the other corners. The padding of the geometry and of each figure is stack garbage in the original.
HRESULT UpdateGeometryFromRegionData(MIL_CHANNEL__ *const pChannel, const RGNDATA *pData, HMIL_RESOURCE hGeometry)
{
    const UINT cRects = pData->rdh.nCount;
    const UINT c_cbFigure = sizeof(MilPathFigure) + sizeof(MilSegment) + 3 * sizeof(MilPoint2D);
    static_assert(c_cbFigure == 0x68, "a rectangle's figure");

    const unsigned __int64 cbFigures = (unsigned __int64)cRects * c_cbFigure;
    if (cbFigures > 0xFFFFFFFF)
        return TraceHR(c_hrArithmeticOverflow, 0x29);

    const UINT cbPath = (UINT)cbFigures + sizeof(MilPathGeometry);
    if (cbPath < (UINT)cbFigures)
        return TraceHR(c_hrArithmeticOverflow, 0x2A);

    MILCMD_PATHGEOMETRY cmd = {MilCmdPathGeometry, hGeometry, 0, cbPath};
    HRESULT hr = MilChannel_BeginCommand(pChannel, &cmd, sizeof(cmd), cbPath);
    if (FAILED(hr))
        return TraceHR(hr, 0x39);

    MilPathGeometry geometry = {};
    geometry.Size = cbPath;
    geometry.Flags = MilPathGeometryFlags::BoundsValid | MilPathGeometryFlags::IsRegionData;
    geometry.Bounds[0] = pData->rdh.rcBound.left;
    geometry.Bounds[1] = pData->rdh.rcBound.top;
    geometry.Bounds[2] = pData->rdh.rcBound.right;
    geometry.Bounds[3] = pData->rdh.rcBound.bottom;
    geometry.FigureCount = cRects;
    hr = MilChannel_AppendCommandData(pChannel, &geometry, sizeof(geometry));
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x45);
    }
    else
    {
        const RECT *prc = reinterpret_cast<const RECT *>(pData->Buffer);
        UINT cbBack = 0;
        // The count is read again on each turn, as the original does.
        for (UINT i = 0; i < pData->rdh.nCount; ++i, ++prc)
        {
            const double left = prc->left, top = prc->top, right = prc->right, bottom = prc->bottom;

            MilPathFigure figure = {};
            figure.BackSize = cbBack;
            figure.Flags = MilPathFigureFlags::IsClosed | MilPathFigureFlags::IsFillable | MilPathFigureFlags::IsRectangleData;
            figure.Count = 1;
            figure.Size = c_cbFigure;
            figure.StartPoint.X = left;
            figure.StartPoint.Y = top;
            figure.OffsetToLastSegment = sizeof(MilPathFigure);
            hr = MilChannel_AppendCommandData(pChannel, &figure, sizeof(figure));
            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x5F);
                break;
            }

            MilSegment segment = {};
            segment.Type = MilSegmentType::PolyLine;
            segment.Count = 3;
            hr = MilChannel_AppendCommandData(pChannel, &segment, sizeof(segment));
            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x67);
                break;
            }

            MilPoint2D points[3] = {{right, top}, {right, bottom}, {left, bottom}};
            hr = MilChannel_AppendCommandData(pChannel, points, sizeof(points));
            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x6B);
                break;
            }

            cbBack = c_cbFigure;
        }
    }

    // A started command is ended, whatever happened to it.
    HRESULT hrEnd = MilChannel_EndCommand(pChannel);
    if (FAILED(hrEnd))
        MilInstrumentationCheckHR(5, nullptr, 0, hrEnd, 0x73);
    return SUCCEEDED(hr) && FAILED(hrEnd) ? hrEnd : hr;
}

// 0x7FF71985D34 DuceHelper::CreateOrUpdateGeometryFromRegionData
// A geometry made here is released on failure; a caller's is left alone, half updated.
HRESULT DuceHelper::CreateOrUpdateGeometryFromRegionData(MIL_CHANNEL__ *pChannel, const RGNDATA *pData, HMIL_RESOURCE *phGeometry)
{
    HMIL_RESOURCE hGeometry = 0;
    bool fCreated = false;
    HRESULT hr;

    if (*phGeometry)
    {
        hGeometry = *phGeometry;
    }
    else
    {
        hr = CreateResource(pChannel, TYPE_PATHGEOMETRY, &hGeometry);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x768);
            goto Cleanup;
        }
        fCreated = true;
    }

    hr = UpdateGeometryFromRegionData(pChannel, pData, hGeometry);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x770);
        goto Cleanup;
    }
    *phGeometry = hGeometry;
    hGeometry = 0;

Cleanup:
    if (hGeometry && fCreated)
        ReleaseResource(pChannel, hGeometry);
    return hr;
}

// 0x7FF719869B8 DuceHelper::Composition_RegisterForNotifications
HRESULT DuceHelper::Composition_RegisterForNotifications(MIL_CHANNEL__ *pChannel, BOOL fRegister)
{
    MILCMD_PARTITION_REGISTERFORNOTIFICATIONS cmd = {MilCmdPartitionRegisterForNotifications, fRegister};
    return Send(cmd, pChannel, 0x5C);
}

// 0x7FF71987050 DuceHelper::Composition_LockMemoryAllocations
// Not sent over a remote channel, and that is a success.
HRESULT DuceHelper::Composition_LockMemoryAllocations(MIL_CHANNEL__ *pChannel, BOOL fLock)
{
    if (IsCrossMachineChannel(pChannel))
        return S_OK;

    MILCMD_PARTITION_SETMEMORYPRIORITY cmd = {MilCmdPartitionSetMemoryPriority, fLock};
    return Send(cmd, pChannel, 0x9C);
}

// 0x7FF7198945C DuceHelper::Composition_SetTuningScheme
HRESULT DuceHelper::Composition_SetTuningScheme(MIL_CHANNEL__ *pChannel, TUNING_SCHEME scheme, bool fEnable)
{
    if (IsCrossMachineChannel(pChannel))
        return S_OK;

    MILCMD_PARTITION_SETTUNINGSCHEME cmd = {MilCmdPartitionSetTuningScheme, scheme, fEnable};
    return Send(cmd, pChannel, 0xB9);
}

// PORT10: not in the original. OpenDWM's PARTITION_FORCERENDER (10240 dwmredir CompositionEngine::Composition_ForceRender):
// the desktop's next frame in full. Not sent over a remote channel, and that is a success.
HRESULT DuceHelper::Composition_ForceRender(MIL_CHANNEL__ *pChannel)
{
    if (IsCrossMachineChannel(pChannel))
        return S_OK;

    MILCMD_PARTITION_FORCERENDER cmd = {MilCmdPartitionForceRender};
    return Send(cmd, pChannel, 40092);
}

// 0x7FF719894D8 DuceHelper::Composition_SetCurrentMmTask
// A null task sends zeros, which means no task. The task's handle never goes out: it means nothing to the partition.
HRESULT DuceHelper::Composition_SetCurrentMmTask(MIL_CHANNEL__ *pChannel, const DWM_MMTASK *pTask)
{
    if (IsCrossMachineChannel(pChannel))
        return S_OK;

    const UINT c_oTaskHandle = 0x88;
    MILCMD_PARTITION_SETCURRENTMMTASK cmd = {MilCmdPartitionSetCurrentMmTask};
    if (pTask)
    {
        memcpy(cmd.task, pTask, sizeof(cmd.task));
        memset(cmd.task + c_oTaskHandle, 0, sizeof(cmd.task) - c_oTaskHandle);
    }
    return Send(cmd, pChannel, 0x81);
}

// 0x7FF7198CF9C DuceHelper::Transport_AsyncFlush
HRESULT DuceHelper::Transport_AsyncFlush(MIL_CHANNEL__ *pChannel, ULONG tokenId, UINT flushId)
{
    MILCMD_TRANSPORT_ASYNCFLUSH cmd = {MilCmdTransportAsyncFlush, flushId, tokenId};
    return Send(cmd, pChannel, 0x84A);
}

// 0x7FF71988164 DuceHelper::CompositionTarget_CaptureBits
// A round trip. The outputs are written only by a capture reply; *phr is the capture's own result, read by the caller.
HRESULT DuceHelper::CompositionTarget_CaptureBits(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hTarget, int x, int y, int width, int height,
                                                  unsigned __int64 hSection, DXGI_FORMAT *pFormat, void **phSection, LONG *phr)
{
    MILCMD_TARGET_CAPTUREBITS cmd = {MilCmdTargetCaptureBits};
    cmd.handle = hTarget;
    DUCE_ASSERT(hTarget, "cmd.Handle", CompositionTarget_CaptureBits, 0x4E6);
    cmd.rect.X = x;
    cmd.rect.Y = y;
    cmd.rect.Width = width;
    cmd.rect.Height = height;
    cmd.format = *pFormat;
    cmd.hSection = hSection;

    MIL_MESSAGE reply;
    HRESULT hr = MilChannel_SendSyncCommand(&cmd, sizeof(cmd), pChannel, &reply, sizeof(reply));
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, c_rgCaptureBitsExpected, ARRAYSIZE(c_rgCaptureBitsExpected), hr, 0x4F2);
    }
    else if (reply.type == MilMessageClass::CaptureBitsReply)
    {
        *pFormat = (DXGI_FORMAT)reply.captureBits.uParam;
        *phSection = reply.captureBits.hSection;
        *phr = reply.captureBits.hr;
    }
    else
    {
        hr = c_hrUnexpectedCaptureReply;
        MilInstrumentationCheckHR(5, c_rgCaptureBitsExpected, ARRAYSIZE(c_rgCaptureBitsExpected), hr, 0x4F7);
    }
    return hr;
}

// 0x7FF71992858 DuceHelper::CompositionTarget_RecreateDisplaySet
HRESULT DuceHelper::CompositionTarget_RecreateDisplaySet(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hTarget)
{
    MILCMD_HWNDTARGET_RECREATEDISPLAYSET cmd = {MilCmdHwndTargetRecreateDisplaySet, hTarget};
    HRESULT hr = MilResource_SendCommand(&cmd, sizeof(cmd), pChannel);
    if (FAILED(hr))
        MilInstrumentationCheckHR(5, c_rgRecreateDisplaySetExpected, ARRAYSIZE(c_rgRecreateDisplaySetExpected), hr, 0x521);
    return hr;
}

// 0x7FF71987AD8 DuceHelper::Visual_SetTransform
HRESULT DuceHelper::Visual_SetTransform(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hVisual, HMIL_RESOURCE hTransform)
{
    MILCMD_VISUAL_SETTRANSFORM cmd = {MilCmdVisualSetTransform, hVisual, hTransform};
    DUCE_ASSERT(hVisual, "cmd.Handle", Visual_SetTransform, 0x5A6);
    return Send(cmd, pChannel, 0x5AB);
}

// PORT10: not in the original (docs/dcomp-plan.md D2h; 10240 dwmredir sends it inline, RefreshChildOffset 0x18000A2EC).
HRESULT DuceHelper::Visual_SetOffset(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hVisual, double x, double y)
{
    MILCMD_VISUAL_SETOFFSET cmd = {MilCmdVisualSetOffset, hVisual, x, y, 0.0};
    return Send(cmd, pChannel, 40091);
}

// PORT10: not in the original: a layered child window's node.
HRESULT DuceHelper::Visual_SetAlpha(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hVisual, double alpha)
{
    MILCMD_VISUAL_SETALPHA cmd = {MilCmdVisualSetAlpha, hVisual, alpha};
    return Send(cmd, pChannel, 40094);
}

// 0x7FF719887F8 DuceHelper::Visual_InsertChildAt
HRESULT DuceHelper::Visual_InsertChildAt(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hVisual, HMIL_RESOURCE hChild, UINT index)
{
    MILCMD_VISUAL_INSERTCHILDAT cmd = {MilCmdVisualInsertChildAt, hVisual, hChild, index};
    DUCE_ASSERT(hVisual, "cmd.Handle", Visual_InsertChildAt, 0x554);
    return Send(cmd, pChannel, 0x55A);
}

// 0x7FF71988B20 DuceHelper::Visual_RemoveChild
HRESULT DuceHelper::Visual_RemoveChild(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hVisual, HMIL_RESOURCE hChild)
{
    MILCMD_VISUAL_REMOVECHILD cmd = {MilCmdVisualRemoveChild, hVisual, hChild};
    DUCE_ASSERT(hVisual, "cmd.Handle", Visual_RemoveChild, 0x570);
    return Send(cmd, pChannel, 0x575);
}

// 0x7FF719928C0 DuceHelper::Visual_SetCompositingMode
// PORT10: fLinear: the node's images are smoothed, as udwm's scaled windows are (a child window scaled for its DPI; 19041's
// UpdateChildWindowDpiTransformAndOptions 0x18001402C sets it too). The command replaces all of the node's options.
HRESULT DuceHelper::Visual_SetCompositingMode(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hVisual, MilCompositingMode::Enum mode,
                                              bool fLinear)
{
    const UINT c_fInterpolationMode = 0x10;
    const UINT c_interpolationModeLinear = 1;
    const UINT c_fCompositingMode = 0x20;
    MILCMD_VISUAL_SETRENDEROPTIONS cmd = {MilCmdVisualSetRenderOptions, hVisual};
    DUCE_ASSERT(hVisual, "cmd.Handle", Visual_SetCompositingMode, 0x5C1);
    cmd.flags = c_fCompositingMode;
    cmd.compositingMode = mode;
    if (fLinear)
    {
        cmd.flags |= c_fInterpolationMode;
        cmd.interpolationMode = c_interpolationModeLinear;
    }
    return Send(cmd, pChannel, 0x5C7);
}

// 0x7FF71984F90 DuceHelper::WindowNode_Create
HRESULT DuceHelper::WindowNode_Create(MIL_CHANNEL__ *pChannel, HSPRITE hSprite, HWND hwnd, MilWindowTargetCachingMode::Enum mode,
                                      HMIL_RESOURCE *phNode)
{
    MILCMD_WINDOWNODE_CREATE cmd = {MilCmdWindowNodeCreate};
    HMIL_RESOURCE hNode = 0;
    HRESULT hr = CreateResource(pChannel, TYPE_WINDOWNODE, &hNode);
    if (FAILED(hr))
        return TraceHR(hr, 0x615);

    cmd.handle = hNode;
    DUCE_ASSERT(hNode, "nodeCmd.Handle", WindowNode_Create, 0x618);
    cmd.hSprite = (UINT64)hSprite;
    cmd.hHost = (UINT64)hwnd;
    cmd.flags = mode;
    hr = Send(cmd, pChannel, 0x61F);
    if (SUCCEEDED(hr))
        *phNode = hNode;
    return hr;
}

// 0x7FF71983BAC DuceHelper::WindowNode_Detach
HRESULT DuceHelper::WindowNode_Detach(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode)
{
    MILCMD_WINDOWNODE_DETACH cmd = {MilCmdWindowNodeDetach, hNode};
    DUCE_ASSERT(hNode, "cmd.Handle", WindowNode_Detach, 0x636);
    return Send(cmd, pChannel, 0x63A);
}

// PORT10: OpenDWM (docs/dcomp-plan.md D2f). The handle becomes dwmcore's to close once the command is sent. Their trace
// lines are OpenDWM's.
HRESULT DuceHelper::WindowNode_AttachDCompTarget(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, bool fTopmost, HANDLE hTarget)
{
    MILCMD_WINDOWNODE_ATTACHDCOMPTARGET cmd = {MilCmdWindowNodeAttachDCompTarget, hNode, fTopmost ? TRUE : FALSE,
                                              reinterpret_cast<UINT64>(hTarget)};
    return Send(cmd, pChannel, 40001);
}

HRESULT DuceHelper::WindowNode_DetachDCompTarget(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, bool fTopmost)
{
    MILCMD_WINDOWNODE_DETACHDCOMPTARGET cmd = {MilCmdWindowNodeDetachDCompTarget, hNode, fTopmost ? TRUE : FALSE};
    return Send(cmd, pChannel, 40002);
}

// PORT10: OpenDWM's FlipEx content (10240's CompositionEngine::WindowNode_SetCompositionSurface 0x18000C0A8). The handle
// becomes dwmcore's to close once the command is sent.
HRESULT DuceHelper::WindowNode_SetCompositionSurface(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HANDLE hSurface)
{
    MILCMD_WINDOWNODE_SETCOMPOSITIONSURFACE cmd = {MilCmdWindowNodeSetCompositionSurface, hNode,
                                                  reinterpret_cast<UINT64>(hSurface)};
    return Send(cmd, pChannel, 40201);
}

HRESULT DuceHelper::WindowNode_SetDCompTargetClip(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, bool fTopmost,
                                                  const RGNDATA *pData)
{
    MILCMD_WINDOWNODE_SETDCOMPTARGETCLIP cmd = {MilCmdWindowNodeSetDCompTargetClip, hNode, fTopmost ? TRUE : FALSE,
                                                pData ? TRUE : FALSE};
    const UINT64 cbData = pData ? sizeof(RGNDATAHEADER) + static_cast<UINT64>(pData->rdh.nCount) * sizeof(RECT) : 0;
    if (cbData > 0xFFFFFFFF)
        return TraceHR(c_hrArithmeticOverflow, 40003);
    HRESULT hr = MilChannel_BeginCommand(pChannel, &cmd, sizeof(cmd), static_cast<UINT>(cbData));
    if (FAILED(hr))
        return TraceHR(hr, 40004);
    if (cbData)
    {
        hr = MilChannel_AppendCommandData(pChannel, const_cast<RGNDATA *>(pData), static_cast<UINT>(cbData));
        if (FAILED(hr))
            TraceHR(hr, 40005);
    }
    HRESULT hrEnd = MilChannel_EndCommand(pChannel);
    if (FAILED(hrEnd))
        TraceHR(hrEnd, 40006);
    return SUCCEEDED(hr) && FAILED(hrEnd) ? hrEnd : hr;
}

// 0x7FF71987A34 DuceHelper::WindowNode_SetBounds
HRESULT DuceHelper::WindowNode_SetBounds(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, const RECT *prcWindow, const RECT *prcClient,
                                         const RECT *prcContent)
{
    MILCMD_WINDOWNODE_SETBOUNDS cmd = {MilCmdWindowNodeSetBounds, hNode};
    DUCE_ASSERT(hNode, "cmd.Handle", WindowNode_SetBounds, 0x652);
    cmd.rcWindow = *prcWindow;
    cmd.rcClient = *prcClient;
    cmd.rcContent = *prcContent;
    return Send(cmd, pChannel, 0x659);
}

// 0x7FF71983910 DuceHelper::WindowNode_UpdateSpriteHandle
HRESULT DuceHelper::WindowNode_UpdateSpriteHandle(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HSPRITE hSprite)
{
    MILCMD_WINDOWNODE_UPDATESPRITEHANDLE cmd = {MilCmdWindowNodeUpdateSpriteHandle, hNode};
    DUCE_ASSERT(hNode, "cmd.Handle", WindowNode_UpdateSpriteHandle, 0x66F);
    cmd.hSprite = (UINT64)hSprite;
    return Send(cmd, pChannel, 0x674);
}

// 0x7FF719879C8 DuceHelper::WindowNode_SetSpriteImage
HRESULT DuceHelper::WindowNode_SetSpriteImage(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hBitmap)
{
    DUCE_ASSERT(hNode, "hWindowNode", WindowNode_SetSpriteImage, 0x12A);
    MILCMD_WINDOWNODE_SETSPRITEIMAGE cmd = {MilCmdWindowNodeSetSpriteImage, hNode, hBitmap};
    return Send(cmd, pChannel, 0x130);
}

// 0x7FF71984D94 DuceHelper::WindowNode_SetDxImage
// The assert comes first, and a remote channel gets nothing, with success.
HRESULT DuceHelper::WindowNode_SetDxImage(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hFlipChain)
{
    DUCE_ASSERT(hNode, "hWindowNode", WindowNode_SetDxImage, 0xCE);
    if (IsCrossMachineChannel(pChannel))
        return S_OK;

    MILCMD_WINDOWNODE_SETDXIMAGE cmd = {MilCmdWindowNodeSetDxImage, hNode, hFlipChain};
    return Send(cmd, pChannel, 0xD9);
}

// 0x7FF71992740 DuceHelper::WindowNode_SetLogicalSurfaceImage
HRESULT DuceHelper::WindowNode_SetLogicalSurfaceImage(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hImage)
{
    MILCMD_WINDOWNODE_SETLOGICALSURFACEIMAGE cmd = {MilCmdWindowNodeSetLogicalSurfaceImage, hNode, hImage};
    DUCE_ASSERT(hNode, "cmd.Handle", WindowNode_SetLogicalSurfaceImage, 0x48B);
    return Send(cmd, pChannel, 0x48D);
}

// 0x7FF719892D0 DuceHelper::WindowNode_SetDxFlipModelSurface
HRESULT DuceHelper::WindowNode_SetDxFlipModelSurface(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hSurface)
{
    MILCMD_WINDOWNODE_SETDXFLIPMODELSURFACE cmd = {MilCmdWindowNodeSetDxFlipModelSurface, hNode, hSurface};
    DUCE_ASSERT(hNode, "cmd.Handle", WindowNode_SetDxFlipModelSurface, 0x4A4);
    return Send(cmd, pChannel, 0x4A7);
}

// 0x7FF71984AB0 DuceHelper::WindowNode_SetSpriteClip
HRESULT DuceHelper::WindowNode_SetSpriteClip(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hClip, BOOL fUpdateFromWindow)
{
    DUCE_ASSERT(hNode, "hWindowNode", WindowNode_SetSpriteClip, 0x10F);
    MILCMD_WINDOWNODE_SETSPRITECLIP cmd = {MilCmdWindowNodeSetSpriteClip, hNode, fUpdateFromWindow, hClip};
    return Send(cmd, pChannel, 0x116);
}

// 0x7FF71984CE0 DuceHelper::WindowNode_SetDxClip
HRESULT DuceHelper::WindowNode_SetDxClip(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hClip)
{
    DUCE_ASSERT(hNode, "hWindowNode", WindowNode_SetDxClip, 0xEE);
    MILCMD_WINDOWNODE_SETDXCLIP cmd = {MilCmdWindowNodeSetDxClip, hNode, hClip};
    return Send(cmd, pChannel, 0xF9);
}

// 0x7FF7198B680 DuceHelper::WindowNode_SetDxAlpha
HRESULT DuceHelper::WindowNode_SetDxAlpha(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, BOOL fAlpha)
{
    if (IsCrossMachineChannel(pChannel))
        return TraceHR(c_hrUnexpected, 0x472);

    MILCMD_WINDOWNODE_SETDXALPHA cmd = {MilCmdWindowNodeSetDxAlpha, hNode, fAlpha};
    DUCE_ASSERT(hNode, "cmd.Handle", WindowNode_SetDxAlpha, 0x46A);
    return Send(cmd, pChannel, 0x46D);
}

// 0x7FF71984B30 DuceHelper::WindowNode_SetAlphaMargins
// Null margins send zeros.
HRESULT DuceHelper::WindowNode_SetAlphaMargins(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, const MARGINS *pMargins)
{
    DUCE_ASSERT(hNode, "hWindowNode", WindowNode_SetAlphaMargins, 0x145);
    MILCMD_WINDOWNODE_SETALPHAMARGINS cmd = {MilCmdWindowNodeSetAlphaMargins, hNode};
    if (pMargins)
        cmd.margins = *pMargins;
    return Send(cmd, pChannel, 0x158);
}

// 0x7FF71986D08 DuceHelper::WindowNode_SetComposeOnce
HRESULT DuceHelper::WindowNode_SetComposeOnce(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, BOOL fComposeOnce)
{
    MILCMD_WINDOWNODE_SETCOMPOSEONCE cmd = {MilCmdWindowNodeSetComposeOnce, hNode, fComposeOnce};
    DUCE_ASSERT(hNode, "cmd.Handle", WindowNode_SetComposeOnce, 0x418);
    return Send(cmd, pChannel, 0x41B);
}

// 0x7FF7198CC44 DuceHelper::WindowNode_CopyCompositorOwnedResources
HRESULT DuceHelper::WindowNode_CopyCompositorOwnedResources(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hSource)
{
    MILCMD_WINDOWNODE_COPYCOMPOSITOROWNEDRESOURCES cmd = {MilCmdWindowNodeCopyCompositorOwnedResources, hNode, hSource};
    DUCE_ASSERT(hNode, "cmd.Handle", WindowNode_CopyCompositorOwnedResources, 0x433);
    return Send(cmd, pChannel, 0x436);
}

// 0x7FF71988508 DuceHelper::WindowNode_NotifyVisRgnUpdate
HRESULT DuceHelper::WindowNode_NotifyVisRgnUpdate(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode)
{
    MILCMD_WINDOWNODE_NOTIFYVISRGNUPDATE cmd = {MilCmdWindowNodeNotifyVisRgnUpdate, hNode};
    DUCE_ASSERT(hNode, "cmd.Handle", WindowNode_NotifyVisRgnUpdate, 0x44D);
    return Send(cmd, pChannel, 0x44F);
}

// 0x7FF719927CC DuceHelper::WindowNode_ProtectContent
HRESULT DuceHelper::WindowNode_ProtectContent(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, BOOL fProtect)
{
    MILCMD_WINDOWNODE_PROTECTCONTENT cmd = {MilCmdWindowNodeProtectContent, hNode, fProtect};
    DUCE_ASSERT(hNode, "cmd.Handle", WindowNode_ProtectContent, 0x4BE);
    return Send(cmd, pChannel, 0x4C1);
}

// 0x7FF71992568 DuceHelper::WindowNode_FlushDxUpdates
HRESULT DuceHelper::WindowNode_FlushDxUpdates(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode)
{
    if (IsCrossMachineChannel(pChannel))
        return TraceHR(c_hrUnexpected, 0x389);

    MILCMD_WINDOWNODE_FLUSHDXUPDATES cmd = {MilCmdWindowNodeFlushDxUpdates, hNode};
    DUCE_ASSERT(hNode, "cmd.Handle", WindowNode_FlushDxUpdates, 0x382);
    return Send(cmd, pChannel, 0x384);
}

// 0x7FF7198A078 DuceHelper::WindowNode_NotifyDxUpdate
HRESULT DuceHelper::WindowNode_NotifyDxUpdate(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hFlipChain, unsigned __int64 token,
                                              LUID luidAdapter, void *hSurface, ULONG processToken, SharedDisplaySurfaceFlags flags,
                                              const RECT *prcDirty, int bufferState)
{
    if (IsCrossMachineChannel(pChannel))
        return TraceHR(c_hrUnexpected, 0x3C4);

    MILCMD_WINDOWNODE_NOTIFYDXUPDATE cmd = {MilCmdWindowNodeNotifyDxUpdate, hNode};
    DUCE_ASSERT(hNode, "cmd.Handle", WindowNode_NotifyDxUpdate, 0x3AE);
    cmd.hFlipChain = hFlipChain;
    cmd.hSurface = (UINT64)hSurface;
    cmd.luidAdapter = luidAdapter;
    cmd.token.QuadPart = token;
    cmd.flags = flags.flags;
    cmd.rcDirty = *prcDirty;
    cmd.bufferState = bufferState;
    cmd.processToken = processToken;
    return Send(cmd, pChannel, 0x3BF);
}

// 0x7FF71992610 DuceHelper::WindowNode_NotifyDxImmediateUpdate
HRESULT DuceHelper::WindowNode_NotifyDxImmediateUpdate(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hFlipChain,
                                                       unsigned __int64 token, LUID luidAdapter, void *hSurface, ULONG processToken,
                                                       SharedDisplaySurfaceFlags flags, const RECT *prcDirty)
{
    if (IsCrossMachineChannel(pChannel))
        return TraceHR(c_hrUnexpected, 0x3FD);

    MILCMD_WINDOWNODE_NOTIFYDXIMMEDIATEUPDATE cmd = {MilCmdWindowNodeNotifyDxImmediateUpdate, hNode};
    DUCE_ASSERT(hNode, "cmd.Handle", WindowNode_NotifyDxImmediateUpdate, 0x3E8);
    cmd.hFlipChain = hFlipChain;
    cmd.hSurface = (UINT64)hSurface;
    cmd.luidAdapter = luidAdapter;
    cmd.token.QuadPart = token;
    cmd.flags = flags.flags;
    cmd.rcDirty = *prcDirty;
    cmd.processToken = processToken;
    return Send(cmd, pChannel, 0x3F8);
}

// 0x7FF7198511C DuceHelper::WindowRedirection_GdiSpriteBitmap_UpdateMargins
HRESULT DuceHelper::WindowRedirection_GdiSpriteBitmap_UpdateMargins(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hBitmap, const MARGINS &margins)
{
    DUCE_ASSERT(hBitmap, "hGdiSpriteBitmap", WindowRedirection_GdiSpriteBitmap_UpdateMargins, 0x1D9);
    MILCMD_GDISPRITEBITMAP_UPDATEMARGINS cmd = {MilCmdGdiSpriteBitmapUpdateMargins, hBitmap, margins};
    return Send(cmd, pChannel, 0x1E0);
}

// 0x7FF71985B78 DuceHelper::WindowRedirection_GdiSpriteBitmap_Create
// Three commands, and no cleanup: a failure leaves the handle on the channel.
HRESULT DuceHelper::WindowRedirection_GdiSpriteBitmap_Create(MIL_CHANNEL__ *pChannel, HSPRITE hSprite, HLSURF hSurface, const MARGINS &margins,
                                                             DXGI_FORMAT format, HMIL_RESOURCE *phBitmap)
{
    HMIL_RESOURCE hBitmap = 0;
    HRESULT hr = CreateResource(pChannel, TYPE_GDISPRITEBITMAP, &hBitmap);
    if (FAILED(hr))
        return TraceHR(hr, 0x174);
    DUCE_ASSERT(hBitmap, "hGdiSpriteBitmap", WindowRedirection_GdiSpriteBitmap_Create, 0x176);

    MILCMD_GDISPRITEBITMAP cmd = {MilCmdGdiSpriteBitmap, hBitmap, (UINT64)hSprite, (UINT64)hSurface};
    hr = Send(cmd, pChannel, 0x17E);
    if (FAILED(hr))
        return hr;

    hr = WindowRedirection_GdiSpriteBitmap_UpdateMargins(pChannel, hBitmap, margins);
    if (FAILED(hr))
        return TraceHR(hr, 0x187);

    MILCMD_GDISPRITEBITMAP_UPDATESURFACE cmdSurface = {MilCmdGdiSpriteBitmapUpdateSurface, hBitmap, format};
    hr = Send(cmdSurface, pChannel, 0x18E);
    if (SUCCEEDED(hr))
        *phBitmap = hBitmap;
    return hr;
}

// 0x7FF7198C74C DuceHelper::WindowRedirection_GdiSpriteBitmap_NotifyDirty
HRESULT DuceHelper::WindowRedirection_GdiSpriteBitmap_NotifyDirty(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hBitmap, ULONG flags, unsigned __int64 id)
{
    MILCMD_GDISPRITEBITMAP_NOTIFYDIRTY cmd = {MilCmdGdiSpriteBitmapNotifyDirty, hBitmap};
    DUCE_ASSERT(hBitmap, "CmdNotifyDirty.Handle", WindowRedirection_GdiSpriteBitmap_NotifyDirty, 0x202);
    cmd.flags = flags;
    cmd.id = id;
    return Send(cmd, pChannel, 0x209);
}

// 0x7FF71992400 DuceHelper::DxRedirectedSurface_Create
// A GDI sprite bitmap with no sprite. The same three commands as WindowRedirection_GdiSpriteBitmap_Create.
HRESULT DuceHelper::DxRedirectedSurface_Create(MIL_CHANNEL__ *pChannel, HLSURF hSurface, DXGI_FORMAT format, MARGINS margins, HMIL_RESOURCE *phSurface)
{
    HMIL_RESOURCE hBitmap = 0;
    HRESULT hr = CreateResource(pChannel, TYPE_GDISPRITEBITMAP, &hBitmap);
    if (FAILED(hr))
        return TraceHR(hr, 0x334);
    DUCE_ASSERT(hBitmap, "hDxRedirectedSurface", DxRedirectedSurface_Create, 0x335);

    MILCMD_GDISPRITEBITMAP cmd = {MilCmdGdiSpriteBitmap, hBitmap, 0, (UINT64)hSurface};
    hr = Send(cmd, pChannel, 0x33C);
    if (FAILED(hr))
        return hr;

    hr = WindowRedirection_GdiSpriteBitmap_UpdateMargins(pChannel, hBitmap, margins);
    if (FAILED(hr))
        return TraceHR(hr, 0x341);

    MILCMD_GDISPRITEBITMAP_UPDATESURFACE cmdSurface = {MilCmdGdiSpriteBitmapUpdateSurface, hBitmap, format};
    hr = Send(cmdSurface, pChannel, 0x348);
    if (SUCCEEDED(hr))
        *phSurface = hBitmap;
    return hr;
}

// 0x7FF7198996C DuceHelper::WindowRedirection_FlipChain_UpdateMargins
HRESULT DuceHelper::WindowRedirection_FlipChain_UpdateMargins(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain, const MARGINS &margins)
{
    DUCE_ASSERT(hFlipChain, "hFlipChain", WindowRedirection_FlipChain_UpdateMargins, 0x21D);
    if (IsCrossMachineChannel(pChannel))
        return TraceHR(c_hrUnexpected, 0x22B);

    MILCMD_FLIPCHAIN_UPDATEMARGINS cmd = {MilCmdFlipChainUpdateMargins, hFlipChain, margins};
    return Send(cmd, pChannel, 0x226);
}

// 0x7FF7198AE04 DuceHelper::WindowRedirection_FlipChain_Create
// The margins go out before the chain is created, and a failure leaves the handle on the channel.
HRESULT DuceHelper::WindowRedirection_FlipChain_Create(MIL_CHANNEL__ *pChannel, DXGI_FORMAT format, UINT width, UINT height, const MARGINS &margins,
                                                       HMIL_RESOURCE *phFlipChain)
{
    if (IsCrossMachineChannel(pChannel))
        return TraceHR(c_hrUnexpected, 0x1C4);

    HMIL_RESOURCE hFlipChain = 0;
    HRESULT hr = CreateResource(pChannel, TYPE_FLIPCHAIN, &hFlipChain);
    if (FAILED(hr))
        return TraceHR(hr, 0x1AE);
    DUCE_ASSERT(hFlipChain, "hFlipChain", WindowRedirection_FlipChain_Create, 0x1B0);

    hr = WindowRedirection_FlipChain_UpdateMargins(pChannel, hFlipChain, margins);
    if (FAILED(hr))
        return TraceHR(hr, 0x1B2);

    MILCMD_FLIPCHAIN_CREATE cmd = {MilCmdFlipChainCreate, hFlipChain, width, height, format};
    hr = Send(cmd, pChannel, 0x1BC);
    if (SUCCEEDED(hr))
        *phFlipChain = hFlipChain;
    return hr;
}

// 0x7FF7198B378 DuceHelper::WindowRedirection_FlipChain_InitializeSharedHandleDataObjects
// The command carries pointers into this frame, so the flush that follows is what makes it safe. The command's own result
// comes back through one of them, and it counts when the send and the flush worked.
HRESULT DuceHelper::WindowRedirection_FlipChain_InitializeSharedHandleDataObjects(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain,
                                                                                  SharedDisplaySurfaceFlags flags, RECT *prc,
                                                                                  CMrowReader<SharedBufferDataDwm> *pReader,
                                                                                  SharedBufferDataDwm *pCounters,
                                                                                  CMrowReader<SharedBufferDataFlipChain> **ppSharedReader)
{
    HRESULT hrCommand = S_OK;
    HRESULT hr;
    if (IsCrossMachineChannel(pChannel))
    {
        hr = TraceHR(c_hrUnexpected, 0x2FD);
    }
    else
    {
        MILCMD_FLIPCHAIN_INITIALIZESHAREDDATAOBJECTS cmd = {MilCmdFlipChainInitializeSharedDataObjects, hFlipChain};
        cmd.flags = flags.flags;
        cmd.rc = *prc;
        cmd.pReader = pReader;
        cmd.pCounters = pCounters;
        cmd.ppSharedReader = reinterpret_cast<void **>(ppSharedReader);
        cmd.phr = &hrCommand;
        hr = Send(cmd, pChannel, 0x2F6);
        if (SUCCEEDED(hr))
        {
            hr = MilComposition_SyncFlush(pChannel);
            if (FAILED(hr))
                MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x2F8);
        }
    }

    if (FAILED(hrCommand))
        MilInstrumentationCheckHR(5, nullptr, 0, hrCommand, 0x301);
    return SUCCEEDED(hr) && FAILED(hrCommand) ? hrCommand : hr;
}

// 0x7FF7198B998 DuceHelper::WindowRedirection_FlipChain_RequestSharedHandle
HRESULT DuceHelper::WindowRedirection_FlipChain_RequestSharedHandle(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain, LUID luidAdapter,
                                                                    HMONITOR hMonitor, SharedDisplaySurfaceFlags flags)
{
    if (IsCrossMachineChannel(pChannel))
        return TraceHR(c_hrUnexpected, 0x251);

    MILCMD_FLIPCHAIN_REQUESTSHAREDHANDLE cmd = {MilCmdFlipChainRequestSharedHandle, hFlipChain};
    DUCE_ASSERT(hFlipChain, "cmd.Handle", WindowRedirection_FlipChain_RequestSharedHandle, 0x247);
    cmd.luidAdapter = luidAdapter;
    cmd.hMonitor = hMonitor;
    cmd.flags = flags.flags;
    return Send(cmd, pChannel, 0x24C);
}

// 0x7FF71992050 DuceHelper::WindowRedirection_FlipChain_SetPresentParameters
// Returns the command's result if the send and the flush worked. cBuffer is rewritten only after a good flush.
HRESULT DuceHelper::WindowRedirection_FlipChain_SetPresentParameters(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain, DWM_PRESENT_PARAMETERS *pParameters)
{
    HRESULT hrCommand = S_OK;
    if (IsCrossMachineChannel(pChannel))
        return TraceHR(c_hrUnexpected, 0x279);

    UINT cBuffer = pParameters->cBuffer;
    MILCMD_FLIPCHAIN_SETPRESENTPARAMETERS cmd = {MilCmdFlipChainSetPresentParameters, hFlipChain};
    DUCE_ASSERT(hFlipChain, "cmd.Handle", WindowRedirection_FlipChain_SetPresentParameters, 0x26C);
    memcpy(cmd.parameters, pParameters, sizeof(cmd.parameters));
    cmd.pcBuffers = &cBuffer;
    cmd.phr = &hrCommand;
    HRESULT hr = Send(cmd, pChannel, 0x271);
    if (SUCCEEDED(hr))
    {
        hr = MilComposition_SyncFlush(pChannel);
        if (FAILED(hr))
            MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x273);
        else
            pParameters->cBuffer = cBuffer;
    }
    return SUCCEEDED(hr) ? hrCommand : hr;
}

// 0x7FF7199218C DuceHelper::WindowRedirection_FlipChain_GetCompositionTimingInfo
// Returns the command's result if the send and the flush worked.
HRESULT DuceHelper::WindowRedirection_FlipChain_GetCompositionTimingInfo(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain,
                                                                         CMrowReader<_DWM_TIMING_INFO_EX> **ppReader)
{
    HRESULT hrCommand = S_OK;
    if (IsCrossMachineChannel(pChannel))
        return TraceHR(c_hrUnexpected, 0x2A9);

    MILCMD_FLIPCHAIN_GETCOMPOSITIONTIMINGINFO cmd = {MilCmdFlipChainGetCompositionTimingInfo, hFlipChain};
    DUCE_ASSERT(hFlipChain, "cmd.Handle", WindowRedirection_FlipChain_GetCompositionTimingInfo, 0x29E);
    cmd.ppReader = reinterpret_cast<void **>(ppReader);
    cmd.phr = &hrCommand;
    HRESULT hr = Send(cmd, pChannel, 0x2A2);
    if (FAILED(hr))
        return hr;

    hr = MilComposition_SyncFlush(pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 0x2A4);
    return hrCommand;
}

// 0x7FF71992280 DuceHelper::WindowRedirection_FlipChain_ModifyFrameDuration
HRESULT DuceHelper::WindowRedirection_FlipChain_ModifyFrameDuration(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain, BOOL fRelative, int duration)
{
    if (IsCrossMachineChannel(pChannel))
        return TraceHR(c_hrUnexpected, 0x2D0);

    MILCMD_FLIPCHAIN_MODIFYFRAMEDURATION cmd = {MilCmdFlipChainModifyFrameDuration, hFlipChain};
    DUCE_ASSERT(hFlipChain, "cmd.Handle", WindowRedirection_FlipChain_ModifyFrameDuration, 0x2C7);
    cmd.fRelative = fRelative;
    cmd.duration = duration;
    return Send(cmd, pChannel, 0x2CB);
}

// 0x7FF71992354 DuceHelper::FlipChain_ResetSourceFrameCounters
HRESULT DuceHelper::FlipChain_ResetSourceFrameCounters(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain)
{
    if (IsCrossMachineChannel(pChannel))
        return TraceHR(c_hrUnexpected, 0x320);

    MILCMD_FLIPCHAIN_RESETSOURCEFRAMECOUNTERS cmd = {MilCmdFlipChainResetSourceFrameCounters, hFlipChain};
    DUCE_ASSERT(hFlipChain, "cmd.Handle", FlipChain_ResetSourceFrameCounters, 0x319);
    return Send(cmd, pChannel, 0x31B);
}

// 0x7FF7198902C DuceHelper::DxFlipModelSurface_Create
HRESULT DuceHelper::DxFlipModelSurface_Create(MIL_CHANNEL__ *pChannel, unsigned __int64 hSwapChain, HMIL_RESOURCE *phSurface)
{
    MILCMD_DXFLIPMODELSURFACE cmd = {MilCmdDxFlipModelSurface};
    HMIL_RESOURCE hSurface = 0;
    HRESULT hr = CreateResource(pChannel, TYPE_DXFLIPMODELSURFACE, &hSurface);
    if (FAILED(hr))
        return TraceHR(hr, 0x361);
    DUCE_ASSERT(hSurface, "hDxFlipModelSurface", DxFlipModelSurface_Create, 0x362);

    cmd.handle = hSurface;
    cmd.hSwapChain = hSwapChain;
    hr = Send(cmd, pChannel, 0x367);
    if (SUCCEEDED(hr))
        *phSurface = hSurface;
    return hr;
}
