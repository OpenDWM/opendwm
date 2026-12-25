// docs/Globals.md §9: the HLSL fragment tables and their lookups.

#include "ShaderFunctions.h"

#include "PipelineTables.inc"

// 0x7FF4E0BBF70 GetVertexShaderFunction
const VertexShaderFunction *GetVertexShaderFunction(UINT uStage, UINT uFunction)
{
    return g_pVertexShaderFunctionTables[uStage][uFunction];
}

// 0x7FF4E0BBF8C GetPixelShaderFunction
const PixelShaderFunction *GetPixelShaderFunction(UINT uStage, UINT uFunction)
{
    return g_pPixelShaderFunctionTables[uStage][uFunction];
}

// 0x7FF4E0BBF40 GetTransparencyEffect
// The multiply fragment decides unless it has no effect of its own (0); then the colour transform fragment does.
TransparencyEffect::Enum GetTransparencyEffect(const ShaderFunctionDefinition &definition)
{
    TransparencyEffect::Enum effect = g_pMultiplyResultFunctions[(int)definition.MultiplyResult]->transparencyEffect;
    if (effect == TransparencyEffect::NoTransparency)
        effect = g_pTransformColorFunctions[(int)definition.TransformColor]->transparencyEffect;
    return effect;
}

// 0x7FF4E0FAD7C CalcShaderDefinitionHash
// A mixed-radix number of the eight fragment indices (the radices are the tables' sizes, rounded up).
DWORD CalcShaderDefinitionHash(const ShaderPipelineItem &item)
{
    const ShaderFunctionDefinition &d = item.definition;
    return d.rgFunctions[0] + 4 * d.rgFunctions[1] + 12 * d.rgFunctions[2] + 24 * d.rgFunctions[3] +
           96 * d.rgFunctions[4] + 576 * d.rgFunctions[5] + 1728 * d.rgFunctions[6] + 5184 * d.rgFunctions[7];
}
