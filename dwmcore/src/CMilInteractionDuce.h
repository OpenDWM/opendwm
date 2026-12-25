#pragma once

// docs/CMilInteractionDuce.md: OpenDWM's interaction (type 0x4F34), 19041's CInteraction as far as the drag regions use
// it: an input sink, the window its mouse queue routes to, the mouse configuration, and the visual it is set on
// (VISUAL_SETINTERACTION). DCompositionAttachMouseDragToHwnd makes one (19041 win32kbase
// CVisualMarshaler::RedirectMouseToHwnd 0x1C009B7A8): a button going down on the visual goes to the window, which
// answers its hit test (a title bar XAML draws: HTCAPTION from the frame). platform/DragRegions.h gives them to the
// Master Input Thread's hit test. One that an interaction tracker listens to takes the wheel and contacts too
// (platform/InteractionInput.h). Not in the original.

#include "CMilSlaveResource.h"
#include "platform/InteractionInput.h"

class CMilHoverPointerSourceDuce;
class CMilVisual;

class CMilInteractionDuce : public CMilSlaveResource
{
public:
    explicit CMilInteractionDuce(CComposition *pComposition);
    ~CMilInteractionDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessSetInputSink(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTION_SETINPUTSINK *pCmd);
    HRESULT ProcessSetMouseConfiguration(CMilSlaveHandleTable *pTable,
                                         const MILCMD_INTERACTION_SETMOUSECONFIGURATION *pCmd);
    HRESULT ProcessSetProcess(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTION_SETPROCESS *pCmd);
    HRESULT ProcessSetPointerConfiguration(CMilSlaveHandleTable *pTable,
                                           const MILCMD_INTERACTION_SETPOINTERCONFIGURATION *pCmd);
    HRESULT ProcessSetRails(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTION_SETRAILS *pCmd);
    HRESULT ProcessCapture(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTION_CAPTURE *pCmd);
    HRESULT ProcessSetHoverSource(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTION_SETHOVERSOURCE *pCmd);
    // VISUAL_SETINTERACTION: pVisual's interaction, or none. A visual has one at most, an interaction one visual.
    static HRESULT ProcessVisualSetInteraction(CMilVisual *pVisual, CMilSlaveHandleTable *pTable,
                                               const MILCMD_VISUAL_SETINTERACTION *pCmd);

    // Every interaction, oldest first. Only the composition thread uses them.
    static CMilInteractionDuce *GetFirst() { return s_pFirst; }
    CMilInteractionDuce *GetNext() const { return m_pNext; }
    // Changes whenever an interaction's sink, configuration, trackers or visual do, or one goes.
    static UINT GetGeneration() { return s_generation; }

    // Something can hear its input: a window through m_hSink.
    bool HasSink() const { return m_hSink && m_hwnd && m_pVisual; }
    // The mouse on its visual goes there, or some of it (GetMouseFlags).
    bool TakesMouse() const
    {
        return (GetMouseFlags() & (MilInteractionMouse::Wheel | MilInteractionMouse::ButtonDown |
                                   MilInteractionMouse::Move)) && HasSink();
    }
    // 19041's CInteractionProcessor::SupportsInteractionType (0x1800CC97C).
    UINT GetMouseFlags() const
    {
        return m_mouseFlags & MilInteractionMouse::WheelToo ? m_mouseFlags : m_mouseFlags & ~MilInteractionMouse::Wheel;
    }
    // A tracker listens to it (CMilInteractionTrackerDuce).
    bool IsTracked() const { return m_cTrackers && m_id && m_pVisual; }
    void AddTracker();
    void RemoveTracker();
    UINT GetId() const { return m_id; }
    // Where the pointer hovers over its visual goes there, or nullptr.
    CMilHoverPointerSourceDuce *GetHoverSource() const { return m_pVisual ? m_pHoverSource : nullptr; }
    // What it does with an input (MilInteractionInput).
    UINT GetInputFlags(UINT input) const { return m_rgrgInputFlags[0][input] | m_rgrgInputFlags[1][input]; }
    InteractionInput *GetInput() const { return m_pInput; }
    bool HasRails(UINT axis) const { return m_rgfRails[axis]; }
    // The nearest tracked one around it that does something with the input, or nullptr.
    CMilInteractionDuce *GetOuter(UINT input) const;
    // The ones its contact was given to: it, or ones around it.
    bool IsContactOf(const CMilInteractionDuce *p) const;
    void ClearContactOf() { m_cContactOf = 0; }

    CComposition *GetComposition() const { return m_pComposition; }
    CMilVisual *GetVisual() const { return m_pVisual; }
    HANDLE GetSink() const { return m_hSink; }
    HWND GetWindow() const { return m_hwnd; }
    HWND GetRootWindow() const { return m_hwndRoot; }
    // Which of touch and pen its sink has a queue for: 1 << MilInteractionInput::Touch, Pen.
    UINT GetPointerQueues() const { return m_pointerQueues; }

private:
    void SetVisual(CMilVisual *pVisual);
    void CloseSink();

    CComposition *m_pComposition;
    CMilVisual *m_pVisual;              // a reference
    HANDLE m_hSink;                     // ours, a duplicate of the command's
    HWND m_hwnd;                        // the window the sink's mouse queue routes to
    HWND m_hwndRoot;                    // m_hwnd's top-level window
    UINT m_pointerQueues;               // GetPointerQueues
    UINT m_mouseFlags;                  // MilInteractionMouse
    UINT m_id;                          // ours, what the hit test gives win32k (19041's s_InteractionHandleTable)
    UINT m_cTrackers;
    UINT m_rgrgInputFlags[2][MilInteractionInput::Count];   // of each group
    bool m_rgfRails[2];
    InteractionInput *m_pInput;         // a reference; nullptr: no memory
    CMilHoverPointerSourceDuce *m_pHoverSource; // a reference
    UINT m_rgContactOf[8];              // ids (IsContactOf)
    UINT m_cContactOf;
    CMilInteractionDuce *m_pPrev;
    CMilInteractionDuce *m_pNext;

    static CMilInteractionDuce *s_pFirst;
    static CMilInteractionDuce *s_pLast;
    static UINT s_generation;
    static UINT s_lastId;
};
