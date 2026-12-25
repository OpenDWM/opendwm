#pragma once

#include "CMeshImage.h"

// docs/CMeshButton.md: a caption button's mesh image: the button frame (the base nine-grid), plus an optional glow
// (a nine-grid over the same rectangle) and a glyph centred in the content area, scaled down to fit.
class CMeshButton : public CMeshImage
{
public:
    static HRESULT Create(MIL_CHANNEL__ *const pChannel, CMeshButton **ppButton);

    void SetGlowImage(CBitmapSource *pGlow);
    void SetCenteredImage(CBitmapSource *pImage);
    void SetReverseRTLMirror(bool fReverse);

protected:
    CMeshButton();
    ~CMeshButton() override;

    HRESULT AppendMesh(Mesh2D &mesh) override;
    void AddApproximateMeshSize(UINT *pcVertices, UINT *pcIndices) override;

    template <typename T, typename... Args> friend T *HeapNew(Args... args);

public:
    CBitmapSource *m_pGlow;         // +0xA0
    CBitmapSource *m_pCentered;     // +0xA8
    bool m_fReverseRTLMirror;       // +0xB0 mirror flag for the centred glyph
};
static_assert(offsetof(CMeshButton, m_pGlow) == 0xA0, "CMeshButton layout");
static_assert(sizeof(CMeshButton) == 0xB8, "CMeshButton layout");
