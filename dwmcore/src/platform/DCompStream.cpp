// PORT10: each build's DirectComposition stream (DCompStream.h; docs/dcomp-plan.md §5.1).

#include "platform/DCompStream.h"

#include "CMilNode.h"
#include "milcore.h"

#include "platform/DComp10240.inl"
#include "platform/DComp19041.inl"

namespace
{
// Each build's stream, with the builds it was read from. A build is added here with its DComp<build>.inl.
const struct
{
    DWORD minBuild;
    DWORD maxBuild;
    const DCompStream::Format *pFormat;
} c_rgStreams[] = {
    {10240, 10240, &c_stream10240},
    {19041, 19045, &c_stream19041},
};

// Each build's composition surfaces: its stream's, or a build's whose stream is not read yet.
const struct
{
    DWORD minBuild;
    DWORD maxBuild;
    const DCompStream::SurfaceFormat *pSurfaces;
} c_rgSurfaces[] = {
    {10240, 10240, &c_stream10240.surfaces},
    {19041, 19045, &c_stream19041.surfaces},
};
}

const DCompStream::OpRow *DCompStream::Format::FindOp(UINT opcode) const
{
    UINT lo = 0, hi = cOps;
    while (lo < hi)
    {
        UINT mid = (lo + hi) / 2;
        if ((pOps + mid)->opcode < opcode)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo < cOps && (pOps + lo)->opcode == opcode ? pOps + lo : nullptr;
}

const DCompStream::TypeRow *DCompStream::Format::FindType(UINT type) const
{
    for (UINT i = 0; i < cTypes; ++i)
    {
        if ((pTypes + i)->type == type)
            return pTypes + i;
    }
    return nullptr;
}

const DCompStream::Format *DCompStream::ForBuild(DWORD build)
{
    for (const auto &stream : c_rgStreams)
    {
        if (build >= stream.minBuild && build <= stream.maxBuild)
            return stream.pFormat;
    }
    return nullptr;
}

const DCompStream::SurfaceFormat *DCompStream::SurfacesForBuild(DWORD build)
{
    for (const auto &surfaces : c_rgSurfaces)
    {
        if (build >= surfaces.minBuild && build <= surfaces.maxBuild)
            return surfaces.pSurfaces;
    }
    return nullptr;
}
