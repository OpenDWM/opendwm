#pragma once

// docs/CHwShaderPipelineBuilder.md (ShaderFunctionDefinition), docs/Globals.md §9: the HLSL fragment tables of the
// HW shader pipeline. A pipeline item names one fragment per stage (four vertex stages, four pixel stages); the
// selection rows map the items' hashes to one of the precompiled shader pairs. The tables are generated from the
// original binary (tools/gen_pipeline_tables.py, src/PipelineTables.inc).

#include "dwmcore.h"

// How a pixel fragment affects the opacity of the pipeline's result (CHwShaderPipelineBuilder::FinalizeOperations).
// Names (WPF, guess).
namespace TransparencyEffect
{
    enum Enum
    {
        NoTransparency = 0,         // the item's colour source decides (IsOpaque)
        HasTransparency = 1,        // the result may be transparent (alpha-only multiplies)
        BlendsColorSource = 2,      // the item cannot make an opaque result transparent (no multiply, MakeOpaque)
    };
}

// The fragments of each stage (the index into its table). The names are the fragments' function names.
namespace VertexLightingSetup { enum Enum { None = 0, TransformWorld2DByMatrix4x4 = 1, Get3DTransforms = 2, AmbientLighting = 3 }; }
namespace VertexMapInputData { enum Enum { None = 0, SetStageColorToInputDiffuse = 1, SetStageUVToInputUV = 2 }; }
namespace VertexTransformData { enum Enum { None = 0, TransformStageUV = 1 }; }
namespace VertexExpandData { enum Enum { None = 0, MoveColorToInterpolator = 1, MoveUVToInterpolator = 2, ExpandUVToSuperSampleUV = 3 }; }
namespace PixelCalculateColor { enum Enum { None = 0, MoveInterpolatorToColor = 1, SampleTexture = 2, SuperSampleTexture = 3, SetColorValue = 4, SetColorValueNoConstant = 5 }; }
namespace PixelTransformColor { enum Enum { None = 0, TransformColor = 1, MakeOpaque = 2 }; }
namespace PixelTranslateColorSpace { enum Enum { None = 0, sRGBToscRGB = 1, scRGBTosRGB = 2 }; }
namespace PixelMultiplyResult { enum Enum { None = 0, MultiplyPremultiplied = 1, MultiplyNonPremultiplied = 2, MultiplyAlphaOnlyPremultiplied = 3, MultiplyAlphaOnlyNonPremultiplied = 4, SetPipelineColor = 5 }; }

// The fragment choice of one pipeline item: a 32-byte union passed by value (hashed by CalcShaderDefinitionHash).
#pragma warning(push)
#pragma warning(disable : 4201)   // nameless struct
union ShaderFunctionDefinition
{
    struct
    {
        UINT LightingSetup;         // +0x00 VertexLightingSetup
        UINT MapInputData;          // +0x04 VertexMapInputData
        UINT TransformData;         // +0x08 VertexTransformData
        UINT ExpandData;            // +0x0C VertexExpandData
        UINT CalculateColor;        // +0x10 PixelCalculateColor
        UINT TransformColor;        // +0x14 PixelTransformColor
        UINT TranslateColorSpace;   // +0x18 PixelTranslateColorSpace
        UINT MultiplyResult;        // +0x1C PixelMultiplyResult
    };
    struct
    {
        UINT rgVertex[4];           // indexed by vertex stage (g_pVertexShaderFunctionTables)
        UINT rgPixel[4];            // indexed by pixel stage (g_pPixelShaderFunctionTables)
    };
    UINT rgFunctions[8];
};
#pragma warning(pop)
static_assert(sizeof(ShaderFunctionDefinition) == 0x20, "ShaderFunctionDefinition layout");

// The hashed part of a pipeline item (the definition and the item's source location).
struct ShaderPipelineItem
{
    ShaderFunctionDefinition definition;    // +0x00
    UINT mvfaSourceLocation;                // +0x20 (copied, not hashed)
};

// One argument of a fragment ({name, type, flags}; only the HLSL text uses them).
struct ShaderFunctionArgument
{
    const char *pszName;        // +0x00
    UINT uType;                 // +0x08
    UINT uFlags;                // +0x0C
};

// The constant types of a fragment's parameters. Register cost (CHwShaderPipelineBuilder::GetShaderParameterHandles):
// types 0..3 take one float4 register, type 4 two (a 3x2 matrix), the others four (a 4x4 matrix).
struct ShaderFunctionConstantData
{
    const char *pszName;        // +0x00
    UINT uType;                 // +0x08
    UINT uReserved;             // +0x0C
};

struct VertexShaderFunction
{
    const char *pszFunctionName;                    // +0x00
    UINT cchFunctionName;                           // +0x08 (0xFFFFFFFF for the empty fragment)
    const char *pszFunctionBody;                    // +0x10
    UINT cchFunctionBody;                           // +0x18
    UINT uPad1C;
    UINT cArguments;                                // +0x20
    const ShaderFunctionArgument *rgArguments;      // +0x28
    UINT cConstants;                                // +0x30
    const ShaderFunctionConstantData *rgConstants;  // +0x38
    UINT cReserved;                                 // +0x40 always 0
    const void *pReserved;                          // +0x48 always NULL
};
static_assert(sizeof(VertexShaderFunction) == 0x50, "VertexShaderFunction layout");

struct PixelShaderFunction
{
    TransparencyEffect::Enum transparencyEffect;    // +0x00
    const char *pszFunctionName;                    // +0x08
    UINT cchFunctionName;                           // +0x10
    const char *pszFunctionBody;                    // +0x18
    UINT cchFunctionBody;                           // +0x20
    UINT uPad24;
    UINT cArguments;                                // +0x28
    const ShaderFunctionArgument *rgArguments;      // +0x30
    UINT cConstants;                                // +0x38
    const ShaderFunctionConstantData *rgConstants;  // +0x40
    UINT cReserved;                                 // +0x48 always 0
};
static_assert(sizeof(PixelShaderFunction) == 0x50, "PixelShaderFunction layout");

// The selection rows: the precompiled vertex and pixel shader (g_rgVertexShaders / g_rgPixelShaders indices) of a
// pipeline whose items hash to rgHashes.
template <UINT N>
struct ShaderTableEntry
{
    UINT uVertexShader;
    UINT uPixelShader;
    DWORD rgHashes[N];
};
typedef ShaderTableEntry<2> ShaderTableEntry_2_Hashes;
typedef ShaderTableEntry<3> ShaderTableEntry_3_Hashes;
typedef ShaderTableEntry<4> ShaderTableEntry_4_Hashes;

extern const VertexShaderFunction *g_pLightingSetupFunctions[4];        // 0x7FF4E18A070
extern const VertexShaderFunction *g_pMapInputDataFunctions[3];         // 0x7FF4E18A020
extern const VertexShaderFunction *g_pTransformDataFunctions[2];        // 0x7FF4E189FE0
extern const VertexShaderFunction *g_pExpandDataFunctions[4];           // 0x7FF4E18A090
extern const PixelShaderFunction *g_pCalculateColorFunctions[6];        // 0x7FF4E18A100
extern const PixelShaderFunction *g_pTransformColorFunctions[3];        // 0x7FF4E18A038
extern const PixelShaderFunction *g_pTranslateColorSpaceFunctions[3];   // 0x7FF4E18A050
extern const PixelShaderFunction *g_pMultiplyResultFunctions[6];        // 0x7FF4E18A130
extern const VertexShaderFunction **g_pVertexShaderFunctionTables[4];   // 0x7FF4E18CF18
extern const PixelShaderFunction **g_pPixelShaderFunctionTables[4];     // 0x7FF4E18CF38
extern const ShaderTableEntry_2_Hashes g_oPipelineEntryTable_2_Elements[42];    // 0x7FF4E18D800
extern const ShaderTableEntry_3_Hashes g_oPipelineEntryTable_3_Elements[330];   // 0x7FF4E18DAA0
extern const ShaderTableEntry_4_Hashes g_oPipelineEntryTable_4_Elements[492];   // 0x7FF4E1923E0

const VertexShaderFunction *GetVertexShaderFunction(UINT uStage, UINT uFunction);
const PixelShaderFunction *GetPixelShaderFunction(UINT uStage, UINT uFunction);
TransparencyEffect::Enum GetTransparencyEffect(const ShaderFunctionDefinition &definition);
DWORD CalcShaderDefinitionHash(const ShaderPipelineItem &item);
