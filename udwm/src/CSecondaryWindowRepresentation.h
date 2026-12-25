#pragma once

#include "CBaseObject.h"
#include "CWindowData.h"
#include "milcore.h"

class CResource;
class CSecondaryWindowRepresentation;
class CVisual;
struct D2DMatrix;

// THUMBNAIL_TYPE (DwmQueryThumbnailType): what a thumbnail currently shows (names guessed from the values
// GetThumbnailType returns).
enum THUMBNAIL_TYPE : UINT
{
    THUMBNAIL_TYPE_LIVE = 0,            // the window's own content
    THUMBNAIL_TYPE_SNAPSHOT = 1,        // a CWindowSnapshot
    THUMBNAIL_TYPE_ICON = 2,            // iconic: the window icon (also: no representation)
    THUMBNAIL_TYPE_ICONIC_PENDING = 3,  // iconic: waiting for the app's bitmap (spinner)
    THUMBNAIL_TYPE_ICONIC_BITMAP = 4,   // iconic: the app's bitmap
};

// The owner of an SWR (CThumbnailVisual, CTopLevelWindow3D, Flip3DWindow, or a parent SWR) hears about its
// changes here. Slots the owner does not override are the binary's shared empty function.
struct ISecondaryWindowRepresentationChangedListener
{
    virtual void OnSWRInvalidated(const CSecondaryWindowRepresentation *pSWR) { UNREFERENCED_PARAMETER(pSWR); }
    virtual void OnSizeChanged(const CSecondaryWindowRepresentation *pSWR) { UNREFERENCED_PARAMETER(pSWR); }
    virtual void OnRootVisualChanged(const CSecondaryWindowRepresentation *pSWR) { UNREFERENCED_PARAMETER(pSWR); }
};

// SWRUsage::FlagsEnum (CSecondaryWindowRepresentation::m_flags). Names are guesses from use.
namespace SWRUsage
{
    enum FlagsEnum : UINT
    {
        OwnedWindow = 0x01,         // a child SWR of an owned window: its root visual exists from the start
        NotifyRootVisual = 0x02,    // tell the listener (OnRootVisualChanged) when the representation changes
        ClientAreaOnly = 0x04,      // mirror the client area (DWM_TNP_SOURCECLIENTAREAONLY)
        Model3D = 0x08,             // drawn as a 3D model (GetModel3D): the parts are built and the opacity goes
                                    // into m_pOpacity
        AmbientLight = 0x10,        // the model group includes the desktop's shared ambient light
        ForceLive = 0x20,           // never pick the iconic representation
        Mesh3D = 0x40,              // parts are feathered 3D meshes (Flip3D) instead of quads
        WithoutShadow = 0x80,       // the outside margins exclude the frame's shadow
        NoDesktopResize = 0x100,    // do not map the desktop window onto the virtual screen
    };
}

// docs/CSecondaryWindowRepresentation.md: a second, independently placed copy of a window (Flip3D, thumbnails,
// the 3D window). It draws the window's visuals by reference, with cached-visual-image brushes on five parts.
class CSecondaryWindowRepresentation : public CBaseObject, public ISecondaryWindowRepresentationChangedListener
{
public:
    // CSecondaryWindowRepresentation::WindowFramePart
    enum WindowFramePart
    {
        PartTop = 0,
        PartLeft = 1,
        PartRight = 2,
        PartBottom = 3,
        PartClient = 4,
        PartCount = 5,
    };

    static HRESULT Create(UINT flags, ISecondaryWindowRepresentationChangedListener *pListener,
                          CWindowData *pWindowData, CSecondaryWindowRepresentation **ppSWR);

    HRESULT Validate();
    HRESULT OnEligibleOwnedWindowAddedOrRemoved(CWindowData *pWindowData, bool fAdded);
    void OnMarginsOrSizeUpdated();
    HRESULT OnRepresentationUpdated();
    HRESULT OnSourceConstantAlphaUpdated();
    void OnWindowOffsetUpdated();
    HRESULT SetOpacity(double opacity);
    HRESULT SetTransform3D(const D2DMatrix &matrix);
    HRESULT GetModel3D(CResource **ppModel);
    HRESULT GetBrush(MilStretch::Enum stretch, CResource **ppSourceRect, CResource **ppDestRect,
                     CResource **ppOpacity, CResource **ppRenderSize, CResource **ppBrush,
                     CResource **ppImage = nullptr);
    RECT GetRelativeWindowRect() const;
    POINT GetSourceOffset() const;
    THUMBNAIL_TYPE GetThumbnailType() const;

    CWindowData *GetSourceWindowData() const { return m_rep.m_pWindowData; }
    WindowRepresentationType GetRepresentationType() const { return m_rep.m_type; }

    // ISecondaryWindowRepresentationChangedListener (a child SWR reports to its parent)
    void OnSWRInvalidated(const CSecondaryWindowRepresentation *pSWR) override;

protected:
    CSecondaryWindowRepresentation();
    ~CSecondaryWindowRepresentation() override;
    template <typename T, typename... Args> friend T *HeapNew(Args... args);

    HRESULT Initialize(UINT flags, ISecondaryWindowRepresentationChangedListener *pListener,
                       CWindowData *pWindowData);

private:
    // One part's resources (56 bytes).
    struct Part
    {
        CResource *pBrush;          // +0x00 cached-visual-image brush; for PartClient also the GDI client brush
        CResource *pModel;          // +0x08 TYPE_GEOMETRYMODEL3D
        CResource *pMesh;           // +0x10 TYPE_MESHGEOMETRY3D
        CResource *pSnapshotImage;  // +0x18 PORT10: the part's cached image until its snapshot command (Windows 7:
                                    // released, never created)
        CResource *pSourceRect;     // +0x20 TYPE_RECTRESOURCE: the part of the window this part shows
        CResource *pRenderSize;     // +0x28 TYPE_SIZERESOURCE: the cached image's size
        bool fValid;                // +0x30 the part is not empty
    };

    static MIL_CHANNEL__ *GetChannel();

    void SetDirtyFlags(DWORD flags);
    bool IsTransitionSnapshot() const;  // PORT10
    void ReleaseAllResources();
    void ReleaseResources(int part);
    HRESULT UpdateAlpha();
    HRESULT EnsureBrush(int part);
    HRESULT UpdateModel3D();
    HRESULT UpdatePart(int part, const MilPointAndSizeL &rc);
    HRESULT UpdateViewBoxRect(int part, const MilPointAndSizeL &rc);
    HRESULT UpdateModel(int part, const MilPointAndSizeL &rc);
    HRESULT UpdateGeometryModel(int part);
    HRESULT UpdateModel3DGroup();
    void RemoveOwnedWindowRepresentation(UINT index);
    HRESULT EnsureOwnedWindowVisual();
    HRESULT UpdateOwnedWindowVisualTreeRootVisual();

public:
    DWORD m_dirty;                      // +0x18 SWR_DIRTY_*
    CWindowData *m_pWindowData;         // +0x20 the primary window
    UINT m_flags;                       // +0x28 SWRUsage::FlagsEnum
    CVisual *m_pRootVisual;             // +0x30 created for owned windows: holds the visual tree and the children
    CWindowRepresentation m_rep;        // +0x38 the window and representation drawn
    SIZE m_size;                        // +0x48 the window's size
    MARGINS m_margins;                  // +0x50 the outside margins (or the client insets)
    MARGINS m_marGlass;                 // +0x60 the window's glass margins (CTopLevelWindow +0x27C)
    DynArray<CSecondaryWindowRepresentation *> m_owned;  // +0x70 owned windows' SWRs (referenced)
    ISecondaryWindowRepresentationChangedListener *m_pListener;  // +0x90
    Part m_parts[PartCount];            // +0x98
    CResource *m_pModel3DGroup;         // +0x1B0 TYPE_MODEL3DGROUP
    CResource *m_pTransform3D;          // +0x1B8 TYPE_MATRIXTRANSFORM3D
    bool m_fGdiClientBrush;             // +0x1C0 the client part is the GDI surface brush
    CResource *m_pOpacity;              // +0x1C8 TYPE_DOUBLERESOURCE
    double m_opacity;                   // +0x1D0 SetOpacity
    double m_sourceAlpha;               // +0x1D8 the window's constant alpha
};
static_assert(offsetof(CSecondaryWindowRepresentation, m_dirty) == 0x18, "CSecondaryWindowRepresentation layout");
static_assert(offsetof(CSecondaryWindowRepresentation, m_rep) == 0x38, "CSecondaryWindowRepresentation layout");
static_assert(offsetof(CSecondaryWindowRepresentation, m_marGlass) == 0x60, "CSecondaryWindowRepresentation layout");
static_assert(offsetof(CSecondaryWindowRepresentation, m_pListener) == 0x90, "CSecondaryWindowRepresentation layout");
static_assert(offsetof(CSecondaryWindowRepresentation, m_parts) == 0x98, "CSecondaryWindowRepresentation layout");
static_assert(offsetof(CSecondaryWindowRepresentation, m_pModel3DGroup) == 0x1B0,
              "CSecondaryWindowRepresentation layout");
static_assert(offsetof(CSecondaryWindowRepresentation, m_fGdiClientBrush) == 0x1C0,
              "CSecondaryWindowRepresentation layout");
static_assert(offsetof(CSecondaryWindowRepresentation, m_sourceAlpha) == 0x1D8,
              "CSecondaryWindowRepresentation layout");
static_assert(sizeof(CSecondaryWindowRepresentation) == 0x1E0, "CSecondaryWindowRepresentation layout");

// CSecondaryWindowRepresentation::m_dirty bits.
enum : DWORD
{
    SWR_DIRTY_CHILDREN = 0x01,      // an owned window's SWR is dirty
    SWR_DIRTY_MODEL = 0x02,         // the parts (UpdateModel3D)
    SWR_DIRTY_ROOTVISUAL = 0x04,    // the root visual's visual-tree instruction
    SWR_DIRTY_RENDER = 0x08,        // the root visual needs RenderRecursive
    SWR_DIRTY_ALPHA = 0x10,
};
