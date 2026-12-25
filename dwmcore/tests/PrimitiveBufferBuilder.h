#pragma once

// PORT10: a D2D compositor buffer for the tests (CMilPrimitiveGroupDuce.h's PrimitiveBuffer; docs/dcomp-plan.md D2d), in
// a section the tests own. The D0 tapes do not carry the sections' contents, so the primitive groups' tests build theirs.

#include <windows.h>
#include <string.h>

#include "CMilPrimitiveGroupDuce.h"

struct PrimitiveBufferBuilder
{
    PrimitiveBuffer::Header header;
    PrimitiveBuffer::DrawingState rgStates[8];
    UINT cStates;
    BYTE rgbPrimitives[2048];
    BYTE rgbHitTest[256];
    UINT edgeFlags;     // the next primitives' D2D1_EDGE_FLAGS (a byte per edge: top, right, bottom, left)

    PrimitiveBufferBuilder() : cStates(0), edgeFlags(0x03030303)
    {
        memset(&header, 0, sizeof(header));
        memset(rgStates, 0, sizeof(rgStates));
        header.ibHitTestClip = 0xFFFFFFFF;
    }

    // A state whose primitives are the ones added next. Without a surface or mask in the header's counts.
    PrimitiveBuffer::DrawingState &State(UINT cLayers, UINT flags = 0)
    {
        PrimitiveBuffer::DrawingState &state = rgStates[cStates++];
        state.cLayers = cLayers;
        state.flags = flags;
        state.ibPrimitives = header.cbPrimitives;
        state.iSurface = 0xFFFFFFFF;
        state.iMask = 0xFFFFFFFF;
        return state;
    }

    // A primitive of the last state: rc under {m11, m12, m21, m22, dx, dy}, with an sRGB colour and a colour resource
    // index when the state has a layer.
    void Primitive(float left, float top, float right, float bottom, const float (&matrix)[6],
                   const float (&color)[4] = c_white, UINT iColor = 0)
    {
        PrimitiveBuffer::DrawingState &state = rgStates[cStates - 1];
        PrimitiveBuffer::Primitive primitive = {};
        primitive.left = left;
        primitive.top = top;
        primitive.right = right;
        primitive.bottom = bottom;
        memcpy(&primitive.m11, matrix, sizeof(matrix));
        primitive.edgeFlags = edgeFlags;
        memcpy(rgbPrimitives + header.cbPrimitives, &primitive, sizeof(primitive));
        header.cbPrimitives += sizeof(primitive);
        if (state.cLayers)
        {
            PrimitiveBuffer::Layer layer = {};
            memcpy(layer.color, color, sizeof(color));
            // The clamp rectangles: the whole surface and mask (0, 0, 1, 1), as D2D gives a surface of its own.
            layer.surface[8] = layer.surface[9] = 1.0f;
            layer.mask[8] = layer.mask[9] = 1.0f;
            layer.iColor = iColor;
            memcpy(rgbPrimitives + header.cbPrimitives, &layer, sizeof(layer));
            header.cbPrimitives += sizeof(layer);
        }
        ++state.cPrimitives;
    }

    // A hit-test record: rc, under {m11, m12, m21, m22, dx, dy} when pMatrix.
    void HitTestRecord(float left, float top, float right, float bottom, const float *pMatrix = nullptr)
    {
        const float rc[4] = {left, top, right, bottom};
        BYTE *pb = rgbHitTest + header.cbHitTest;
        memcpy(pb, rc, sizeof(rc));
        pb[16] = pMatrix ? 1 : 0;
        header.cbHitTest += 17;
        if (pMatrix)
        {
            memcpy(pb + 17, pMatrix, 6 * sizeof(float));
            header.cbHitTest += 6 * sizeof(float);
        }
    }

    // The header, states, primitives and hit-test records at pb; the allocation's size.
    UINT Write(BYTE *pb)
    {
        header.cbStates = cStates * sizeof(PrimitiveBuffer::DrawingState);
        memcpy(pb, &header, sizeof(header));
        memcpy(pb + sizeof(header), rgStates, header.cbStates);
        memcpy(pb + sizeof(header) + header.cbStates, rgbPrimitives, header.cbPrimitives);
        memcpy(pb + sizeof(header) + header.cbStates + header.cbPrimitives, rgbHitTest, header.cbHitTest);
        return sizeof(header) + header.cbStates + header.cbPrimitives + header.cbHitTest;
    }

    // A new section of cbSection bytes with the buffer at ib; the allocation's size in *pcb.
    HANDLE WriteSection(UINT cbSection, UINT ib, UINT *pcb)
    {
        HANDLE hSection = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, cbSection, nullptr);
        BYTE *pb = hSection ? static_cast<BYTE *>(MapViewOfFile(hSection, FILE_MAP_WRITE, 0, 0, cbSection)) : nullptr;
        *pcb = pb ? Write(pb + ib) : 0;
        if (pb)
            UnmapViewOfFile(pb);
        return hSection;
    }

    static constexpr float c_identity[6] = {1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f};
    static constexpr float c_white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
};
