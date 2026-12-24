#include "LtMangaRenderer.h"
#include "D3D11Internal.h"
#include "PoseEngine.h"

#include <QElapsedTimer>
#include <QHash>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace Render3D
{
namespace
{

constexpr UINT kShadowMapSize = 2048;
constexpr size_t kMaxCachedGpuModels = 8;

struct GpuPrimitiveBuffers
{
    ComPtr<ID3D11Buffer> vertexBuffer;
    ComPtr<ID3D11Buffer> indexBuffer;
    UINT indexCount = 0;
    UINT vertexCount = 0;
    int materialIndex = 0;
};

struct GpuMeshData
{
    std::vector<GpuPrimitiveBuffers> primitives;
};

struct GpuModelCacheEntry
{
    QString sha256;
    std::vector<GpuMeshData> meshes;
    std::vector<ComPtr<ID3D11ShaderResourceView>> textureSrvs;
};

static constexpr size_t kMaxGpuBones = 1024;

struct alignas(16) GpuBoneMatrix
{
    float m[16];
};

struct alignas(16) CbFrameData
{
    float viewProj[16];
    float view[16];
    float shadowViewProj[16];
    float cameraPos[4];
    float lightDir[4];
    float outlineParams[4];    // x=hullThickness, y=nearPlane, z=farPlane, w=showClay
    float animeStyleParams[4]; // x=foreshorteningStrength, y=enableFaceSdf, z=enableHairAngelRing, w=unused
};

struct alignas(16) CbDrawData
{
    float nodeWorld[16];
    float baseColor[4];
    float shadeColor[4];
    float matFlags[4];    // x=alphaCutoff, y=matIdNorm, z=faceWeight, w=alphaMode (0/1/2)
    float drawFlags[4];   // x=useSkinning, y=hasTexture, z=shadowsEnabled, w=suppressOutline
    float headForward[4]; // xyz=posed head fwd, w=matRole (0=BodyCloth,1=FaceSkin,2=EyeFeature,3=Hair)
    float headRight[4];   // xyz=posed head right, w=charCenterViewZ
    float headPos[4];     // xyz=posed head world pos, w=boneCount
};

struct alignas(16) CbPostData
{
    float texSize[4];         // x=w, y=h, z=1/w, w=1/h
    float edgeParams[4];      // x=lineThickness, y=depthThresh, z=normalThresh, w=rimKnockout
    float toneParams[4];      // x=styleMode(0/1/2), y=toneBands, z=density, w=pitchPx
    float extraParams[4];     // x=angleDeg, y=depthFog, z=crosshatch, w=bluePencil
    float speedlineParams[4]; // x=mode(0/1/2/3), y=strength, z=vanishingX, w=vanishingY
    float backdropParams[4];  // x=backdropMode(0..4), y=unused, z=unused, w=unused
};

/* HLSL Shader Sources (compiled once at initialize() via D3DCompile) */
const char *kMeshShaderHlsl = R"hlsl(
cbuffer CbFrame : register(b0)
{
    float4x4 gViewProj;
    float4x4 gView;
    float4x4 gShadowViewProj;
    float4 gCameraPos;
    float4 gLightDir;
    float4 gOutlineParams;    // x=hullThickness, y=near, z=far, w=showClay
    float4 gAnimeStyleParams; // x=foreshorteningStrength, y=enableFaceSdf, z=enableHairAngelRing, w=reserved
};

cbuffer CbDraw : register(b1)
{
    float4x4 gNodeWorld;
    float4 gBaseColor;
    float4 gShadeColor;
    float4 gMatFlags;    // x=alphaCutoff, y=matIdNorm, z=faceWeight, w=alphaMode
    float4 gDrawFlags;   // x=useSkinning, y=hasTexture, z=shadowsEnabled, w=suppressOutline
    float4 gHeadForward; // xyz=headForward, w=matRole
    float4 gHeadRight;   // xyz=headRight, w=charCenterViewZ
    float4 gHeadPos;     // xyz=headPos, w=boneCount
};

struct BoneMatrix
{
    float4 col0;
    float4 col1;
    float4 col2;
    float4 col3;
};

Texture2D gBaseTex : register(t0);
Texture2D gShadowMap : register(t1);
StructuredBuffer<BoneMatrix> gBones : register(t2);
Texture2D gFaceSdfTex : register(t3);
SamplerState gSampLinear : register(s0);
SamplerComparisonState gSampShadow : register(s1);

struct VS_IN
{
    float3 pos : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    uint4 joints : BLENDINDICES;
    float4 weights : BLENDWEIGHT;
    uint matId : TEXCOORD1;
};

struct VS_OUT
{
    float4 clipPos : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 viewPos : TEXCOORD1;
    float3 viewNrm : TEXCOORD2;
    float3 worldNrm : TEXCOORD3;
    float2 uv : TEXCOORD4;
    float4 shadowPos : TEXCOORD5;
};

void SkinVertex(VS_IN input, out float4 outWorldPos, out float3 outWorldNrm)
{
    if (gDrawFlags.x > 0.5)
    {
        float wSum = input.weights.x + input.weights.y + input.weights.z + input.weights.w;
        if (wSum > 0.0001)
        {
            float invW = 1.0 / wSum;
            float w0 = input.weights.x * invW;
            float w1 = input.weights.y * invW;
            float w2 = input.weights.z * invW;
            float w3 = input.weights.w * invW;

            BoneMatrix b0 = gBones[min(input.joints.x, 1023u)];
            BoneMatrix b1 = gBones[min(input.joints.y, 1023u)];
            BoneMatrix b2 = gBones[min(input.joints.z, 1023u)];
            BoneMatrix b3 = gBones[min(input.joints.w, 1023u)];

            float4 c0 = b0.col0 * w0 + b1.col0 * w1 + b2.col0 * w2 + b3.col0 * w3;
            float4 c1 = b0.col1 * w0 + b1.col1 * w1 + b2.col1 * w2 + b3.col1 * w3;
            float4 c2 = b0.col2 * w0 + b1.col2 * w1 + b2.col2 * w2 + b3.col2 * w3;
            float4 c3 = b0.col3 * w0 + b1.col3 * w1 + b2.col3 * w2 + b3.col3 * w3;

            outWorldPos = c0 * input.pos.x + c1 * input.pos.y + c2 * input.pos.z + c3;
            outWorldNrm = normalize(c0.xyz * input.normal.x + c1.xyz * input.normal.y + c2.xyz * input.normal.z + float3(0.0, 0.0, 1e-6));
            return;
        }
    }
    outWorldPos = mul(gNodeWorld, float4(input.pos, 1.0));
    outWorldNrm = normalize(mul((float3x3)gNodeWorld, input.normal) + float3(0.0, 0.0, 1e-6));
}

float ApplyForeshortenScale(float viewDist)
{
    float k = gAnimeStyleParams.x;
    if (k <= 0.001)
    {
        return 1.0;
    }
    float refDist = max(gHeadRight.w, 0.5);
    float delta = refDist - viewDist;
    float boost = clamp(delta * 0.16 * k, -0.06, 0.22);
    return 1.0 + boost;
}

VS_OUT VS_Shadow(VS_IN input)
{
    VS_OUT o;
    float4 wp;
    float3 wn;
    SkinVertex(input, wp, wn);
    o.clipPos = mul(gShadowViewProj, wp);
    o.worldPos = wp.xyz;
    o.viewPos = float3(0, 0, 0);
    o.viewNrm = wn;
    o.worldNrm = wn;
    o.uv = input.uv;
    o.shadowPos = float4(0, 0, 0, 1);
    return o;
}

float4 PS_Shadow(VS_OUT input) : SV_TARGET
{
    if (gMatFlags.w > 0.5 && gMatFlags.w < 1.5 && gDrawFlags.y > 0.5)
    {
        float a = gBaseTex.Sample(gSampLinear, input.uv).a * gBaseColor.a;
        clip(a - gMatFlags.x);
    }
    return float4(0, 0, 0, 1);
}

VS_OUT VS_Main(VS_IN input)
{
    VS_OUT o;
    float4 wp;
    float3 wn;
    SkinVertex(input, wp, wn);
    o.worldPos = wp.xyz;
    o.worldNrm = wn;
    o.viewPos = mul(gView, wp).xyz;
    o.viewNrm = normalize(mul((float3x3)gView, wn) + float3(0.0, 0.0, 1e-6));
    o.clipPos = mul(gViewProj, wp);
    o.clipPos.xy *= ApplyForeshortenScale(-o.viewPos.z);
    o.uv = input.uv;
    o.shadowPos = mul(gShadowViewProj, wp);
    return o;
}

VS_OUT VS_Hull(VS_IN input)
{
    VS_OUT o;
    float4 wp;
    float3 wn;
    SkinVertex(input, wp, wn);
    float distScale = clamp(length(gCameraPos.xyz - wp.xyz) * 0.45, 0.35, 2.2);
    wp.xyz += wn * (gOutlineParams.x * distScale * max(gHeadPos.w, 0.25));
    o.worldPos = wp.xyz;
    o.worldNrm = -wn;
    o.viewPos = mul(gView, wp).xyz;
    o.viewNrm = normalize(mul((float3x3)gView, -wn) + float3(0.0, 0.0, 1e-6));
    o.clipPos = mul(gViewProj, wp);
    o.clipPos.xy *= ApplyForeshortenScale(-o.viewPos.z);
    o.uv = input.uv;
    o.shadowPos = mul(gShadowViewProj, wp);
    return o;
}

float SampleShadowPcf(float4 shadowPos, float ndotl)
{
    if (gDrawFlags.z < 0.5)
    {
        return 1.0;
    }
    float3 proj = shadowPos.xyz / max(shadowPos.w, 1e-5);
    float2 uv = float2(proj.x * 0.5 + 0.5, -proj.y * 0.5 + 0.5);
    if (uv.x < 0.01 || uv.x > 0.99 || uv.y < 0.01 || uv.y > 0.99 || proj.z < 0.0 || proj.z > 1.0)
    {
        return 1.0;
    }
    float bias = lerp(0.0022, 0.0007, saturate(ndotl));
    float texel = 1.0 / 2048.0;
    float sum = 0.0;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            sum += gShadowMap.SampleCmpLevelZero(gSampShadow, uv + float2(x, y) * texel, proj.z - bias);
        }
    }
    return sum / 9.0;
}

float ComputeFaceSdfLit(float3 worldPos, float3 L)
{
    float3 hFwd = normalize(gHeadForward.xyz + float3(0.0, 0.0, 1e-5));
    float3 hRgt = normalize(gHeadRight.xyz + float3(-1e-5, 0.0, 0.0));
    float3 hUp = normalize(cross(hRgt, hFwd) + float3(0.0, 1e-5, 0.0));

    float lFwd = dot(L, hFwd);
    float lRgt = dot(L, hRgt);
    float horizLen = max(length(float2(lFwd, lRgt)), 1e-4);
    float cosAz = lFwd / horizLen;
    float lightFactor = saturate(cosAz * 0.5 + 0.5);

    float sideSign = (lRgt >= 0.0) ? 1.0 : -1.0;
    float3 relPos = worldPos - gHeadPos.xyz;
    float xHead = dot(relPos, hRgt) * sideSign;
    float yHead = dot(relPos, hUp);

    float uSdf = saturate(0.5 - xHead / 0.11);
    float vSdf = saturate(0.56 - yHead / 0.16);
    float sdfThresh = gFaceSdfTex.Sample(gSampLinear, float2(uSdf, vSdf)).r;
    return smoothstep(sdfThresh - 0.06, sdfThresh + 0.06, lightFactor);
}

struct PS_GBUF_OUT
{
    float4 colorRT0 : SV_TARGET0;
    float4 normDepthRT1 : SV_TARGET1;
    float4 metaRT2 : SV_TARGET2;
};

PS_GBUF_OUT PS_GBuffer(VS_OUT input, bool isFrontFace : SV_IsFrontFace)
{
    PS_GBUF_OUT o;
    float4 texCol = (gDrawFlags.y > 0.5)
        ? gBaseTex.Sample(gSampLinear, input.uv)
        : float4(1.0, 1.0, 1.0, 1.0);
    float4 albedo = texCol * gBaseColor;
    if (gMatFlags.w > 0.5 && gMatFlags.w < 1.5)
    {
        clip(albedo.a - gMatFlags.x);
    }

    float3 wn = normalize(input.worldNrm);
    float3 vn = normalize(input.viewNrm);
    if (!isFrontFace)
    {
        wn = -wn;
        vn = -vn;
    }

    float3 L = normalize(gLightDir.xyz);
    float ndotl = dot(wn, L);
    float shadow = SampleShadowPcf(input.shadowPos, max(ndotl, 0.0));
    float halfLambert = ndotl * 0.5 + 0.5;
    float litFactor = smoothstep(0.42, 0.56, halfLambert) * lerp(0.35, 1.0, shadow);

    int matRole = (int)(gHeadForward.w + 0.5);
    if (matRole == 1 && gAnimeStyleParams.y > 0.5)
    {
        /* FaceSkin: replace raw mesh shadow acne with clean procedural Anime Face SDF */
        float sdfLit = ComputeFaceSdfLit(input.worldPos, L);
        litFactor = sdfLit * lerp(0.62, 1.0, shadow);
    }
    else if (matRole == 2)
    {
        /* EyeFeature: iris/sclera/eyelashes remain crisp and un-darkened */
        litFactor = max(litFactor, 0.88);
    }

    float3 litBase = texCol.rgb * gBaseColor.rgb;
    float3 shadeBase = (gDrawFlags.y > 0.5) ? (texCol.rgb * gShadeColor.rgb) : gShadeColor.rgb;
    if (gOutlineParams.w > 0.5)
    {
        litBase = float3(0.91, 0.91, 0.93);
        shadeBase = float3(0.56, 0.58, 0.62);
    }

    float faceLift = (1.0 - gMatFlags.z) * 0.22;
    float3 finalCol = lerp(shadeBase, litBase, max(litFactor, faceLift));
    float3 V = normalize(-input.viewPos);

    float angelRing = 0.0;
    if (matRole == 3 && gAnimeStyleParams.z > 0.5)
    {
        /* Hair Angel-Ring Crown Specular */
        float3 H = normalize(L + normalize(gCameraPos.xyz - input.worldPos));
        float ndoth = saturate(dot(wn, H));
        float upBand = exp(-pow((vn.y - 0.36) / 0.24, 2.0));
        angelRing = smoothstep(0.58, 0.76, ndoth) * upBand * saturate(halfLambert + 0.18);
        if (gOutlineParams.w < 0.5)
        {
            finalCol = lerp(finalCol, float3(1.0, 1.0, 1.0), angelRing * 0.72);
        }
    }

    float fresnel = pow(1.0 - saturate(dot(vn, V)), 3.2);
    float rim = max(fresnel * saturate(ndotl * 0.65 + 0.45), angelRing * 0.75);

    float linDepth = clamp(-input.viewPos.z / max(gOutlineParams.z, 1.0), 0.0, 1.0);
    float lum = dot(finalCol, float3(0.299, 0.587, 0.114));

    o.colorRT0 = float4(finalCol, 1.0);
    o.normDepthRT1 = float4(vn, linDepth);
    o.metaRT2 = float4(gMatFlags.y, saturate(lum), gMatFlags.z, saturate(rim));
    return o;
}

float4 PS_Blend(VS_OUT input, bool isFrontFace : SV_IsFrontFace) : SV_TARGET0
{
    float4 texCol = (gDrawFlags.y > 0.5)
        ? gBaseTex.Sample(gSampLinear, input.uv)
        : float4(1.0, 1.0, 1.0, 1.0);
    float4 albedo = texCol * gBaseColor;
    if (albedo.a < 0.02)
    {
        discard;
    }

    float3 wn = normalize(input.worldNrm);
    if (!isFrontFace)
    {
        wn = -wn;
    }
    float ndotl = dot(wn, normalize(gLightDir.xyz)) * 0.5 + 0.5;
    float litFactor = smoothstep(0.40, 0.58, ndotl);
    int matRole = (int)(gHeadForward.w + 0.5);
    if (matRole == 2)
    {
        litFactor = max(litFactor, 0.88);
    }

    float3 litBase = texCol.rgb * gBaseColor.rgb;
    float3 shadeBase = (gDrawFlags.y > 0.5) ? (texCol.rgb * gShadeColor.rgb) : gShadeColor.rgb;
    if (gOutlineParams.w > 0.5)
    {
        litBase = float3(0.82, 0.82, 0.85);
        shadeBase = float3(0.50, 0.50, 0.55);
    }
    float3 col = lerp(shadeBase, litBase, litFactor);
    if (matRole == 3 && gAnimeStyleParams.z > 0.5 && gOutlineParams.w < 0.5)
    {
        float3 H = normalize(normalize(gLightDir.xyz) + normalize(gCameraPos.xyz - input.worldPos));
        float3 vn = normalize(input.viewNrm);
        float ring = smoothstep(0.58, 0.76, saturate(dot(wn, H))) * exp(-pow((vn.y - 0.36) / 0.24, 2.0));
        col = lerp(col, float3(1.0, 1.0, 1.0), ring * 0.65);
    }
    return float4(col, albedo.a);
}

PS_GBUF_OUT PS_Hull(VS_OUT input)
{
    PS_GBUF_OUT o;
    if (gDrawFlags.w > 0.5)
    {
        discard;
    }
    if (gMatFlags.w > 0.5 && gDrawFlags.y > 0.5)
    {
        float a = gBaseTex.Sample(gSampLinear, input.uv).a * gBaseColor.a;
        clip(a - gMatFlags.x);
    }
    float linDepth = clamp(-input.viewPos.z / max(gOutlineParams.z, 1.0), 0.0, 1.0);
    o.colorRT0 = float4(0.05, 0.05, 0.06, 1.0);
    /* Negative W flags an inverted-hull silhouette pixel cleanly for Pass 2 LT separation */
    o.normDepthRT1 = float4(normalize(input.viewNrm), -max(linDepth, 0.001));
    o.metaRT2 = float4(gMatFlags.y, 0.0, 1.0, 0.0);
    return o;
}
)hlsl";

const char *kPostLtHlsl = R"hlsl(
cbuffer CbPost : register(b0)
{
    float4 gTexSize;         // x=w, y=h, z=1/w, w=1/h
    float4 gEdgeParams;      // x=lineThickness, y=depthThresh, z=normalThresh, w=rimKnockout
    float4 gToneParams;      // x=styleMode, y=toneBands, z=density, w=pitchPx
    float4 gExtraParams;     // x=angleDeg, y=depthFog, z=crosshatch, w=bluePencil
    float4 gSpeedlineParams; // x=mode(0/1/2/3), y=strength(0..1), z=vanishingX, w=vanishingY
    float4 gBackdropParams;  // x=backdropMode(0..4), y=reserved, z=reserved, w=reserved
};

Texture2D gRT0 : register(t0);
Texture2D gRT1 : register(t1);
Texture2D gRT2 : register(t2);
SamplerState gSampPoint : register(s0);

struct VS_QUAD_OUT
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

VS_QUAD_OUT VS_Quad(uint vid : SV_VertexID)
{
    VS_QUAD_OUT o;
    float2 uv = float2((vid << 1) & 2, vid & 2);
    o.uv = uv;
    o.pos = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    return o;
}

struct PS_LT_OUT
{
    float4 outInk : SV_TARGET0;
    float4 outTone : SV_TARGET1;
    float4 outMask : SV_TARGET2;
    float4 outComp : SV_TARGET3;
};

float2 rot2(float2 p, float rad)
{
    float c = cos(rad);
    float s = sin(rad);
    return float2(c * p.x - s * p.y, s * p.x + c * p.y);
}

PS_LT_OUT PS_LtComposite(VS_QUAD_OUT input)
{
    PS_LT_OUT o;
    float2 uv = input.uv;
    float2 px = gTexSize.zw * max(0.65, gEdgeParams.x * 0.72);

    float4 c0 = gRT0.Sample(gSampPoint, uv);
    float4 nd0 = gRT1.Sample(gSampPoint, uv);
    float4 m0 = gRT2.Sample(gSampPoint, uv);

    float maskCenter = step(0.5, c0.a);
    bool isHull = (nd0.w < 0.0);
    float centerDepth = abs(nd0.w);
    float maxMaskDiff = 0.0;
    float maxDepthEdge = 0.0;
    float maxNormalEdge = 0.0;
    float maxMatEdge = 0.0;
    float maxLumEdge = 0.0;

    float cLum = dot(c0.rgb, float3(0.299, 0.587, 0.114));

    static const float2 kOffsets[8] = {
        float2(-1, -1), float2(0, -1), float2(1, -1),
        float2(-1,  0),                float2(1,  0),
        float2(-1,  1), float2(0,  1), float2(1,  1)
    };

    [unroll]
    for (int i = 0; i < 8; ++i)
    {
        float2 nuv = uv + kOffsets[i] * px;
        float4 nc = gRT0.Sample(gSampPoint, nuv);
        float4 nnd = gRT1.Sample(gSampPoint, nuv);
        float4 nm = gRT2.Sample(gSampPoint, nuv);

        float nMask = step(0.5, nc.a);
        maxMaskDiff = max(maxMaskDiff, abs(maskCenter - nMask));

        if (maskCenter > 0.5 && nMask > 0.5)
        {
            float dDiff = abs(centerDepth - abs(nnd.w)) / max(centerDepth, 0.002);
            maxDepthEdge = max(maxDepthEdge, dDiff);

            float nDiff = length(nd0.xyz - nnd.xyz);
            maxNormalEdge = max(maxNormalEdge, nDiff);

            float idDiff = abs(m0.x - nm.x);
            maxMatEdge = max(maxMatEdge, idDiff);

            float nLum = dot(nc.rgb, float3(0.299, 0.587, 0.114));
            maxLumEdge = max(maxLumEdge, abs(cLum - nLum));
        }
    }

    float depthThresh = max(0.004, gEdgeParams.y);
    float normalThresh = max(0.10, gEdgeParams.z);
    float faceSuppress = m0.z; // 0=eye highlights, ~0.35=skin face, 1.0=hair/clothes

    float outerEdge = saturate(maxMaskDiff);
    float depthLine = smoothstep(depthThresh, depthThresh * 1.9, maxDepthEdge);
    float normLine = smoothstep(normalThresh / max(faceSuppress, 0.12), (normalThresh * 1.8) / max(faceSuppress, 0.12), maxNormalEdge) * step(0.05, faceSuppress);
    float matLine = smoothstep(0.004, 0.015, maxMatEdge);
    float detailLumThresh = lerp(0.18, 0.34, 1.0 - faceSuppress);
    float detailLine = smoothstep(detailLumThresh, detailLumThresh + 0.14, maxLumEdge);

    float rawInk = isHull
        ? 1.0
        : max(outerEdge, max(depthLine, max(normLine, max(matLine * 0.85, detailLine * 0.82))));
    if (gEdgeParams.w > 0.5 && m0.w > 0.62 && (outerEdge > 0.5 || isHull))
    {
        rawInk *= 0.18;
    }

    float3 inkRgb = (gExtraParams.w > 0.5) ? float3(0.16, 0.45, 0.86) : float3(0.06, 0.06, 0.07);
    o.outInk = float4(inkRgb, saturate(rawInk) * max(maskCenter, outerEdge));
    o.outMask = (maskCenter > 0.5) ? float4(1.0, 1.0, 1.0, 1.0) : float4(0.0, 0.0, 0.0, 0.0);

    /* Tonal Fill / Screentone / Webtoon Color */
    float3 toneRgb = float3(1.0, 1.0, 1.0);
    float toneAlpha = 0.0;

    if (maskCenter > 0.5 && !isHull)
    {
        float bands = max(2.0, floor(gToneParams.y + 0.5));
        float fog = saturate(centerDepth * 2.2 * gExtraParams.y);
        float baseLum = saturate(lerp(cLum, 1.0, fog * 0.55));
        float qLum = floor(baseLum * bands + 0.35) / bands;
        qLum = saturate(lerp(qLum, baseLum, 0.25));

        if (gToneParams.x > 1.5)
        {
            /* Mode 2: WebtoonColor */
            toneRgb = lerp(c0.rgb, float3(1.0, 1.0, 1.0), fog * 0.35);
            toneAlpha = 1.0;
        }
        else if (gToneParams.x > 0.5)
        {
            /* Mode 1: Greyscale Manga */
            float gVal = clamp(0.15 + qLum * 0.85, 0.10, 1.0);
            toneRgb = float3(gVal, gVal, gVal);
            toneAlpha = 1.0;
        }
        else
        {
            /* Mode 0: MangaScreentone (Ordered 45deg dot screen + dark crosshatch + white highlights) */
            float2 screenPx = uv * gTexSize.xy;
            float pitch = max(3.0, gToneParams.w);
            float rad = radians(gExtraParams.x);
            float2 rp = rot2(screenPx, rad);
            float2 cell = frac(rp / pitch) - 0.5;
            float distToDot = length(cell);

            float darkness = saturate((0.86 - qLum) * gToneParams.z * 1.45);
            float paperVal = 1.0;

            if (qLum < 0.14)
            {
                /* Solid Kuro black hair/clothing blacks */
                paperVal = 0.07;
            }
            else if (darkness > 0.06)
            {
                float dotRadius = sqrt(saturate(darkness)) * 0.48;
                float isDot = 1.0 - smoothstep(dotRadius - 0.08, dotRadius + 0.08, distToDot);
                paperVal = lerp(1.0, 0.14, isDot);

                /* Shadow Crosshatch */
                if (qLum < 0.40 && gExtraParams.z > 0.05)
                {
                    float2 hp1 = rot2(screenPx, radians(45.0));
                    float2 hp2 = rot2(screenPx, radians(-45.0));
                    float h1 = 1.0 - smoothstep(0.08, 0.22, abs(frac(hp1.x / (pitch * 0.9)) - 0.5));
                    float h2 = 1.0 - smoothstep(0.08, 0.22, abs(frac(hp2.x / (pitch * 0.9)) - 0.5));
                    float hatch = saturate((h1 + h2 * 0.7) * gExtraParams.z * 0.65);
                    paperVal = min(paperVal, lerp(1.0, 0.12, hatch));
                }
            }
            toneRgb = float3(paperVal, paperVal, paperVal);
            toneAlpha = 1.0;
        }

        if (gExtraParams.w > 0.5)
        {
            /* ClipStudio/Ghibli Non-Photo Cyan Draft Tint */
            toneRgb = lerp(float3(0.42, 0.72, 0.98), float3(1.0, 1.0, 1.0), dot(toneRgb, float3(0.33, 0.34, 0.33)));
        }
    }

    /* 3D Depth-Aware Manga Speedlines (drawn strictly behind character silhouette mask) */
    float speedAlpha = 0.0;
    int speedMode = (int)(gSpeedlineParams.x + 0.5);
    float speedStr = saturate(gSpeedlineParams.y);
    if (speedMode > 0 && speedStr > 0.01 && maskCenter < 0.5 && !isHull)
    {
        if (speedMode == 1)
        {
            /* Radial Focus Lines (Shuchu-sen) */
            float2 delta = uv - gSpeedlineParams.zw;
            delta.x *= gTexSize.x * gTexSize.w;
            float dist = length(delta);
            float ang = atan2(delta.y, delta.x);
            float raysA = sin(ang * 46.0 + 0.3);
            float raysB = sin(ang * 97.0 - 1.1);
            float wave = raysA * 0.62 + raysB * 0.38;
            float radClear = smoothstep(0.18, 0.52, dist);
            float thresh = lerp(0.88, 0.25, radClear * speedStr);
            speedAlpha = smoothstep(thresh, thresh + 0.14, wave) * radClear * (1.0 - saturate(o.outInk.a));
        }
        else if (speedMode == 2)
        {
            /* Horizontal Action Streak */
            float yBand = uv.y * 130.0;
            float streak = sin(yBand * 1.37) * 0.65 + sin(yBand * 3.91 + 0.7) * 0.35;
            float sideMask = smoothstep(0.05, 0.45, abs(uv.x - 0.5) * 2.0);
            float thresh = lerp(0.85, 0.30, sideMask * speedStr);
            speedAlpha = smoothstep(thresh, thresh + 0.14, streak) * sideMask * (1.0 - saturate(o.outInk.a));
        }
        else
        {
            /* Vertical Gloom / Drop */
            float xBand = uv.x * 115.0;
            float streak = sin(xBand * 1.15) * 0.65 + sin(xBand * 3.41 + 1.4) * 0.35;
            float topMask = smoothstep(0.75, 0.05, uv.y);
            float thresh = lerp(0.88, 0.32, topMask * speedStr);
            speedAlpha = smoothstep(thresh, thresh + 0.14, streak) * topMask * (1.0 - saturate(o.outInk.a));
        }
        speedAlpha = saturate(speedAlpha * speedStr * 0.92);
    }

    float combinedInkAlpha = saturate(max(o.outInk.a, speedAlpha));
    o.outInk = float4(inkRgb, combinedInkAlpha);
    o.outTone = float4(toneRgb, toneAlpha);

    int bdMode = (int)(gBackdropParams.x + 0.5);
    float3 backdropRgb = float3(1.0, 1.0, 1.0);
    if (bdMode > 0 && maskCenter < 0.5 && !isHull && gExtraParams.w <= 0.5)
    {
        float2 screenPx = uv * gTexSize.xy;
        float pitchBd = max(4.0, gToneParams.w * 1.15);
        float2 rpBd = rot2(screenPx, radians(45.0));
        float2 cellBd = frac(rpBd / pitchBd) - 0.5;
        float distDotBd = length(cellBd);

        if (bdMode == 1)
        {
            /* 1: Manga Sky / Sunset Gradient */
            float2 sunVec = (uv - float2(0.5, 0.52));
            sunVec.x *= gTexSize.x * gTexSize.w;
            float sunHalo = exp(-dot(sunVec, sunVec) * 9.5);
            if (gToneParams.x > 1.5)
            {
                float3 zenith = float3(0.18, 0.24, 0.44);
                float3 horizon = float3(0.96, 0.63, 0.44);
                float3 glowCol = float3(0.99, 0.90, 0.74);
                float3 sky = lerp(zenith, horizon, smoothstep(0.0, 0.72, uv.y));
                sky = lerp(sky, glowCol, smoothstep(0.68, 1.0, uv.y) * 0.85 + sunHalo * 0.42);
                backdropRgb = sky;
            }
            else if (gToneParams.x > 0.5)
            {
                float gSky = lerp(0.62, 0.98, smoothstep(0.0, 0.82, uv.y));
                gSky = saturate(gSky + sunHalo * 0.14);
                backdropRgb = float3(gSky, gSky, gSky);
            }
            else
            {
                float shadeStr = saturate((0.68 - uv.y) * 0.78) * (1.0 - sunHalo * 0.55);
                float dotR = sqrt(saturate(shadeStr)) * 0.44;
                float isDot = (shadeStr > 0.04) ? (1.0 - smoothstep(dotR - 0.08, dotR + 0.08, distDotBd)) : 0.0;
                float v = lerp(1.0, 0.24, isDot);
                backdropRgb = float3(v, v, v);
            }
        }
        else if (bdMode == 2)
        {
            /* 2: Shojo Sakura Bloom */
            float2 b1 = frac(screenPx / 84.0) - 0.5;
            float2 b2 = frac((screenPx + float2(37.0, 29.0)) / 58.0) - 0.5;
            float bokeh = smoothstep(0.28, 0.08, length(b1)) * 0.55 + smoothstep(0.22, 0.06, length(b2)) * 0.45;
            float petalTone = saturate((1.0 - uv.y) * 0.35 + 0.12);
            if (gToneParams.x > 1.5)
            {
                float3 topBlush = float3(1.0, 0.83, 0.90);
                float3 lowCream = float3(1.0, 0.96, 0.97);
                float3 base = lerp(topBlush, lowCream, saturate(uv.y * 1.15));
                backdropRgb = lerp(base, float3(1.0, 1.0, 1.0), saturate(bokeh * 0.82));
            }
            else if (gToneParams.x > 0.5)
            {
                float gVal = saturate(lerp(0.86, 0.99, uv.y) + bokeh * 0.10);
                backdropRgb = float3(gVal, gVal, gVal);
            }
            else
            {
                float dotR = sqrt(saturate(petalTone * (1.0 - bokeh * 0.85))) * 0.38;
                float isDot = (dotR > 0.08) ? (1.0 - smoothstep(dotR - 0.08, dotR + 0.08, distDotBd)) : 0.0;
                float v = lerp(1.0, 0.32, isDot);
                backdropRgb = float3(v, v, v);
            }
        }
        else if (bdMode == 3)
        {
            /* 3: Noir Dramatic Vignette */
            float2 d = (uv - float2(0.5, 0.48)) * float2(1.15, 1.0);
            float r2 = length(d);
            float vig = smoothstep(0.26, 0.78, r2);
            if (gToneParams.x > 1.5)
            {
                float3 centerCol = float3(0.82, 0.84, 0.89);
                float3 edgeCol = float3(0.11, 0.13, 0.19);
                backdropRgb = lerp(centerCol, edgeCol, vig);
            }
            else if (gToneParams.x > 0.5)
            {
                float gVal = lerp(0.95, 0.14, vig);
                backdropRgb = float3(gVal, gVal, gVal);
            }
            else
            {
                float2 hp1 = rot2(screenPx, radians(45.0));
                float2 hp2 = rot2(screenPx, radians(-45.0));
                float h1 = 1.0 - smoothstep(0.08, 0.24, abs(frac(hp1.x / (pitchBd * 0.85)) - 0.5));
                float h2 = 1.0 - smoothstep(0.08, 0.24, abs(frac(hp2.x / (pitchBd * 0.85)) - 0.5));
                float dotR = sqrt(saturate(vig * 0.92)) * 0.48;
                float isDot = (vig > 0.08) ? (1.0 - smoothstep(dotR - 0.08, dotR + 0.08, distDotBd)) : 0.0;
                float crossVal = saturate((h1 + h2 * 0.7) * smoothstep(0.45, 0.88, r2));
                float dark = saturate(max(isDot * step(0.15, vig), crossVal));
                float v = lerp(1.0, 0.12, dark);
                backdropRgb = float3(v, v, v);
            }
        }
        else
        {
            /* 4: Cyber Horizon Grid */
            float horizY = 0.56;
            float below = uv.y - horizY;
            float skyFade = saturate((horizY - uv.y) / horizY);
            float glow = exp(-abs(below) * 26.0);
            float gridLine = 0.0;
            if (below > 0.004)
            {
                float depthZ = 0.08 / max(below, 0.015);
                float gx = abs(frac((uv.x - 0.5) * depthZ * 2.2) - 0.5);
                float gz = abs(frac(depthZ * 1.4) - 0.5);
                float pxLine = min(gx, gz);
                gridLine = 1.0 - smoothstep(0.03, 0.09, pxLine);
            }
            if (gToneParams.x > 1.5)
            {
                float3 topNight = float3(0.08, 0.10, 0.17);
                float3 horizGlow = float3(0.18, 0.42, 0.58);
                float3 floorDark = float3(0.09, 0.11, 0.18);
                float3 gridCyan = float3(0.24, 0.84, 0.92);
                float3 cyberCrimson = float3(0.86, 0.24, 0.20);
                float3 skyCol = lerp(horizGlow, topNight, smoothstep(0.0, 0.75, skyFade));
                float3 floorCol = lerp(floorDark, gridCyan, gridLine * 0.82);
                float3 baseCol = (below > 0.0) ? floorCol : skyCol;
                backdropRgb = lerp(baseCol, cyberCrimson * 1.15, glow * 0.65);
            }
            else
            {
                float upperTone = saturate(skyFade * 0.45);
                float dotR = sqrt(upperTone) * 0.42;
                float skyDot = (below < 0.0 && upperTone > 0.06) ? (1.0 - smoothstep(dotR - 0.08, dotR + 0.08, distDotBd)) : 0.0;
                float ink = saturate(max(skyDot * 0.72, gridLine * 0.85));
                ink = max(ink, glow * 0.65);
                float v = lerp(1.0, 0.18, ink);
                backdropRgb = float3(v, v, v);
            }
        }
    }

    float3 paperBg = (maskCenter < 0.5 && !isHull) ? backdropRgb : float3(1.0, 1.0, 1.0);
    float3 comp = lerp(paperBg, toneRgb, toneAlpha);
    comp = lerp(comp, inkRgb, combinedInkAlpha);
    o.outComp = float4(comp, 1.0);
    return o;
}
)hlsl";

void copyMatrixColMajor(const QMatrix4x4 &m, float dst[16])
{
    std::memcpy(dst, m.constData(), 16 * sizeof(float));
}

bool compileShader(const char *src, const char *entry, const char *target, ID3DBlob **outBlob, QString &outErr)
{
    ComPtr<ID3DBlob> errBlob;
    UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#ifdef _DEBUG
    flags |= D3DCOMPILE_DEBUG;
#else
    flags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif
    const HRESULT hr = D3DCompile(
        src,
        std::strlen(src),
        entry,
        nullptr,
        nullptr,
        entry,
        target,
        flags,
        0,
        outBlob,
        &errBlob);
    if (FAILED(hr)) {
        if (errBlob) {
            outErr = QString::fromUtf8(static_cast<const char *>(errBlob->GetBufferPointer()),
                                       static_cast<int>(errBlob->GetBufferSize()));
        } else {
            outErr = QStringLiteral("D3DCompile failed for %1 (0x%2)")
                         .arg(QString::fromLatin1(entry))
                         .arg(QString::number(static_cast<unsigned int>(hr), 16));
        }
        return false;
    }
    return true;
}

float encodeMatId(int materialIndex)
{
    const int wrapped = ((materialIndex % 250) + 1);
    return static_cast<float>(wrapped) / 255.0f;
}

} // namespace

struct LtMangaRenderer::Impl
{
    D3D11Context *ctx = nullptr;
    bool ready = false;

    /* Shaders & Input Layout */
    ComPtr<ID3D11InputLayout> inputLayout;
    ComPtr<ID3D11VertexShader> vsShadow;
    ComPtr<ID3D11PixelShader> psShadow;
    ComPtr<ID3D11VertexShader> vsMain;
    ComPtr<ID3D11VertexShader> vsHull;
    ComPtr<ID3D11PixelShader> psGBuffer;
    ComPtr<ID3D11PixelShader> psBlend;
    ComPtr<ID3D11PixelShader> psHull;
    ComPtr<ID3D11VertexShader> vsQuad;
    ComPtr<ID3D11PixelShader> psLtComposite;

    /* States, Constant Buffers & Structured Bone Palette */
    ComPtr<ID3D11Buffer> cbFrame;
    ComPtr<ID3D11Buffer> cbDraw;
    ComPtr<ID3D11Buffer> cbPost;
    ComPtr<ID3D11Buffer> bonesBuffer;
    ComPtr<ID3D11ShaderResourceView> bonesSrv;
    std::vector<GpuBoneMatrix> identityBones;
    std::vector<GpuBoneMatrix> stagingBones;
    ComPtr<ID3D11ShaderResourceView> faceSdfSrv;

    ComPtr<ID3D11SamplerState> sampLinear;
    ComPtr<ID3D11SamplerState> sampPoint;
    ComPtr<ID3D11SamplerState> sampShadow;

    ComPtr<ID3D11RasterizerState> rsCullBack;
    ComPtr<ID3D11RasterizerState> rsCullNone;
    ComPtr<ID3D11RasterizerState> rsCullFront;
    ComPtr<ID3D11RasterizerState> rsShadow;

    ComPtr<ID3D11DepthStencilState> dsDefault;
    ComPtr<ID3D11DepthStencilState> dsBlendReadOnly;
    ComPtr<ID3D11DepthStencilState> dsDisabled;

    ComPtr<ID3D11BlendState> bsOpaque;
    ComPtr<ID3D11BlendState> bsAlphaBlend;

    ComPtr<ID3D11ShaderResourceView> fallbackWhiteSrv;

    /* Shadow map */
    ComPtr<ID3D11Texture2D> shadowTex;
    ComPtr<ID3D11DepthStencilView> shadowDsv;
    ComPtr<ID3D11ShaderResourceView> shadowSrv;

    /* Per-resolution GBuffer + Output Targets */
    int targetWidth = 0;
    int targetHeight = 0;
    ComPtr<ID3D11Texture2D> rt0Tex, rt1Tex, rt2Tex, depthTex;
    ComPtr<ID3D11RenderTargetView> rt0Rtv, rt1Rtv, rt2Rtv;
    ComPtr<ID3D11ShaderResourceView> rt0Srv, rt1Srv, rt2Srv;
    ComPtr<ID3D11DepthStencilView> depthDsv;

    ComPtr<ID3D11Texture2D> outInkTex, outToneTex, outMaskTex, outCompTex;
    ComPtr<ID3D11RenderTargetView> outInkRtv, outToneRtv, outMaskRtv, outCompRtv;
    ComPtr<ID3D11Texture2D> stagingTex;

    /* GPU LRU Model Cache (up to 8 VRM models by contentSha256) */
    std::deque<QString> lruKeys;
    QHash<QString, GpuModelCacheEntry> gpuModels;

    bool createPipelineResources(QString &errOut);
    bool ensureRenderTargets(int width, int height, QString &errOut);
    const GpuModelCacheEntry *getOrUploadModel(const VrmModel &model);
    QImage readbackTexture(ID3D11Texture2D *tex, int width, int height, QImage::Format fmt);
};

bool LtMangaRenderer::Impl::createPipelineResources(QString &errOut)
{
    if (!ctx || !ctx->isInitialized() || !ctx->native()) {
        errOut = QStringLiteral("D3D11Context not initialized.");
        return false;
    }
    ID3D11Device *dev = ctx->native()->device.Get();
    if (!dev) {
        errOut = QStringLiteral("D3D11 device is null.");
        return false;
    }

    ComPtr<ID3DBlob> vsShadowBlob, psShadowBlob, vsMainBlob, vsHullBlob, psGBufBlob, psBlendBlob, psHullBlob;
    ComPtr<ID3DBlob> vsQuadBlob, psLtBlob;

    if (!compileShader(kMeshShaderHlsl, "VS_Shadow", "vs_5_0", &vsShadowBlob, errOut)) return false;
    if (!compileShader(kMeshShaderHlsl, "PS_Shadow", "ps_5_0", &psShadowBlob, errOut)) return false;
    if (!compileShader(kMeshShaderHlsl, "VS_Main", "vs_5_0", &vsMainBlob, errOut)) return false;
    if (!compileShader(kMeshShaderHlsl, "VS_Hull", "vs_5_0", &vsHullBlob, errOut)) return false;
    if (!compileShader(kMeshShaderHlsl, "PS_GBuffer", "ps_5_0", &psGBufBlob, errOut)) return false;
    if (!compileShader(kMeshShaderHlsl, "PS_Blend", "ps_5_0", &psBlendBlob, errOut)) return false;
    if (!compileShader(kMeshShaderHlsl, "PS_Hull", "ps_5_0", &psHullBlob, errOut)) return false;
    if (!compileShader(kPostLtHlsl, "VS_Quad", "vs_5_0", &vsQuadBlob, errOut)) return false;
    if (!compileShader(kPostLtHlsl, "PS_LtComposite", "ps_5_0", &psLtBlob, errOut)) return false;

    if (FAILED(dev->CreateVertexShader(vsShadowBlob->GetBufferPointer(), vsShadowBlob->GetBufferSize(), nullptr, &vsShadow))) return false;
    if (FAILED(dev->CreatePixelShader(psShadowBlob->GetBufferPointer(), psShadowBlob->GetBufferSize(), nullptr, &psShadow))) return false;
    if (FAILED(dev->CreateVertexShader(vsMainBlob->GetBufferPointer(), vsMainBlob->GetBufferSize(), nullptr, &vsMain))) return false;
    if (FAILED(dev->CreateVertexShader(vsHullBlob->GetBufferPointer(), vsHullBlob->GetBufferSize(), nullptr, &vsHull))) return false;
    if (FAILED(dev->CreatePixelShader(psGBufBlob->GetBufferPointer(), psGBufBlob->GetBufferSize(), nullptr, &psGBuffer))) return false;
    if (FAILED(dev->CreatePixelShader(psBlendBlob->GetBufferPointer(), psBlendBlob->GetBufferSize(), nullptr, &psBlend))) return false;
    if (FAILED(dev->CreatePixelShader(psHullBlob->GetBufferPointer(), psHullBlob->GetBufferSize(), nullptr, &psHull))) return false;
    if (FAILED(dev->CreateVertexShader(vsQuadBlob->GetBufferPointer(), vsQuadBlob->GetBufferSize(), nullptr, &vsQuad))) return false;
    if (FAILED(dev->CreatePixelShader(psLtBlob->GetBufferPointer(), psLtBlob->GetBufferSize(), nullptr, &psLtComposite))) return false;

    const D3D11_INPUT_ELEMENT_DESC layoutDesc[] = {
        {"POSITION",     0, DXGI_FORMAT_R32G32B32_FLOAT,    0, static_cast<UINT>(offsetof(VrmVertex, pos)),        D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL",       0, DXGI_FORMAT_R32G32B32_FLOAT,    0, static_cast<UINT>(offsetof(VrmVertex, normal)),     D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     0, DXGI_FORMAT_R32G32_FLOAT,       0, static_cast<UINT>(offsetof(VrmVertex, uv)),         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDINDICES", 0, DXGI_FORMAT_R16G16B16A16_UINT,  0, static_cast<UINT>(offsetof(VrmVertex, joints)),     D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDWEIGHT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(VrmVertex, weights)),    D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     1, DXGI_FORMAT_R32_UINT,           0, static_cast<UINT>(offsetof(VrmVertex, materialId)), D3D11_INPUT_PER_VERTEX_DATA, 0}
    };
    if (FAILED(dev->CreateInputLayout(
            layoutDesc,
            static_cast<UINT>(std::size(layoutDesc)),
            vsMainBlob->GetBufferPointer(),
            vsMainBlob->GetBufferSize(),
            &inputLayout))) {
        errOut = QStringLiteral("CreateInputLayout failed.");
        return false;
    }

    auto makeCb = [&](UINT bytes, ComPtr<ID3D11Buffer> &buf) -> bool {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = bytes;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        return SUCCEEDED(dev->CreateBuffer(&bd, nullptr, &buf));
    };
    if (!makeCb(sizeof(CbFrameData), cbFrame)
        || !makeCb(sizeof(CbDrawData), cbDraw)
        || !makeCb(sizeof(CbPostData), cbPost)) {
        errOut = QStringLiteral("CreateBuffer for constant buffers failed.");
        return false;
    }

    /* StructuredBuffer<BoneMatrix> supporting up to 1024 skin joints */
    identityBones.assign(kMaxGpuBones, GpuBoneMatrix{});
    stagingBones.resize(kMaxGpuBones);
    const QMatrix4x4 identMat;
    for (size_t i = 0; i < kMaxGpuBones; ++i) {
        copyMatrixColMajor(identMat, identityBones[i].m);
    }

    D3D11_BUFFER_DESC bbd = {};
    bbd.ByteWidth = static_cast<UINT>(kMaxGpuBones * sizeof(GpuBoneMatrix));
    bbd.Usage = D3D11_USAGE_DYNAMIC;
    bbd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    bbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    bbd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    bbd.StructureByteStride = sizeof(GpuBoneMatrix);
    D3D11_SUBRESOURCE_DATA boneInit = {identityBones.data(), 0, 0};
    if (FAILED(dev->CreateBuffer(&bbd, &boneInit, &bonesBuffer))) {
        errOut = QStringLiteral("CreateBuffer for 1024-bone StructuredBuffer failed.");
        return false;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC bsrvd = {};
    bsrvd.Format = DXGI_FORMAT_UNKNOWN;
    bsrvd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    bsrvd.Buffer.FirstElement = 0;
    bsrvd.Buffer.NumElements = static_cast<UINT>(kMaxGpuBones);
    if (FAILED(dev->CreateShaderResourceView(bonesBuffer.Get(), &bsrvd, &bonesSrv))) {
        errOut = QStringLiteral("CreateShaderResourceView for bonesBuffer failed.");
        return false;
    }

    D3D11_SAMPLER_DESC sd = {};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    dev->CreateSamplerState(&sd, &sampLinear);

    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    dev->CreateSamplerState(&sd, &sampPoint);

    D3D11_SAMPLER_DESC shd = {};
    shd.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    shd.AddressU = D3D11_TEXTURE_ADDRESS_BORDER;
    shd.AddressV = D3D11_TEXTURE_ADDRESS_BORDER;
    shd.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
    shd.BorderColor[0] = shd.BorderColor[1] = shd.BorderColor[2] = shd.BorderColor[3] = 1.0f;
    shd.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    dev->CreateSamplerState(&shd, &sampShadow);

    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.FrontCounterClockwise = TRUE; // glTF winding matches right-handed camera
    rd.DepthClipEnable = TRUE;

    rd.CullMode = D3D11_CULL_BACK;
    dev->CreateRasterizerState(&rd, &rsCullBack);

    rd.CullMode = D3D11_CULL_NONE;
    dev->CreateRasterizerState(&rd, &rsCullNone);

    rd.CullMode = D3D11_CULL_FRONT;
    dev->CreateRasterizerState(&rd, &rsCullFront);

    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthBias = 160;
    rd.SlopeScaledDepthBias = 1.6f;
    dev->CreateRasterizerState(&rd, &rsShadow);

    D3D11_DEPTH_STENCIL_DESC dsd = {};
    dsd.DepthEnable = TRUE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dsd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    dev->CreateDepthStencilState(&dsd, &dsDefault);

    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dev->CreateDepthStencilState(&dsd, &dsBlendReadOnly);

    dsd.DepthEnable = FALSE;
    dev->CreateDepthStencilState(&dsd, &dsDisabled);

    D3D11_BLEND_DESC bsd = {};
    bsd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    dev->CreateBlendState(&bsd, &bsOpaque);

    bsd.RenderTarget[0].BlendEnable = TRUE;
    bsd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bsd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bsd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bsd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bsd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bsd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    dev->CreateBlendState(&bsd, &bsAlphaBlend);

    /* 1x1 white fallback texture */
    const std::uint32_t whitePixel = 0xFFFFFFFFu;
    D3D11_TEXTURE2D_DESC wtd = {};
    wtd.Width = 1;
    wtd.Height = 1;
    wtd.MipLevels = 1;
    wtd.ArraySize = 1;
    wtd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    wtd.SampleDesc.Count = 1;
    wtd.Usage = D3D11_USAGE_IMMUTABLE;
    wtd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA initData = {&whitePixel, 4, 0};
    ComPtr<ID3D11Texture2D> whiteTex;
    if (SUCCEEDED(dev->CreateTexture2D(&wtd, &initData, &whiteTex))) {
        dev->CreateShaderResourceView(whiteTex.Get(), nullptr, &fallbackWhiteSrv);
    }

    /* 256x256 Procedural Anime Face SDF Shadow Map */
    {
        constexpr int kSdfDim = 256;
        std::vector<std::uint32_t> sdfPixels(static_cast<size_t>(kSdfDim * kSdfDim));
        for (int y = 0; y < kSdfDim; ++y) {
            const float v = static_cast<float>(y) / static_cast<float>(kSdfDim - 1);
            const float dyNose = (v - 0.50f);
            const float cheekCurve = std::sin(v * 3.14159265f);
            for (int x = 0; x < kSdfDim; ++x) {
                const float u = static_cast<float>(x) / static_cast<float>(kSdfDim - 1);
                const float duNose = (u - 0.52f);
                const float noseBump = 0.12f * std::exp(-(duNose * duNose) / 0.015f)
                    * std::exp(-(dyNose * dyNose) / 0.055f);
                const float raw = (1.0f - u) + 0.08f * cheekCurve + noseBump - 0.04f;
                const float cl = std::clamp(raw, 0.02f, 0.98f);
                const std::uint32_t byteVal = static_cast<std::uint32_t>(std::lround(cl * 255.0f)) & 0xFFu;
                sdfPixels[static_cast<size_t>(y * kSdfDim + x)] =
                    0xFF000000u | (byteVal << 16) | (byteVal << 8) | byteVal;
            }
        }
        D3D11_TEXTURE2D_DESC ftd = {};
        ftd.Width = kSdfDim;
        ftd.Height = kSdfDim;
        ftd.MipLevels = 1;
        ftd.ArraySize = 1;
        ftd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        ftd.SampleDesc.Count = 1;
        ftd.Usage = D3D11_USAGE_IMMUTABLE;
        ftd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA fInit = {sdfPixels.data(), static_cast<UINT>(kSdfDim * 4), 0};
        ComPtr<ID3D11Texture2D> faceSdfTex;
        if (SUCCEEDED(dev->CreateTexture2D(&ftd, &fInit, &faceSdfTex))) {
            dev->CreateShaderResourceView(faceSdfTex.Get(), nullptr, &faceSdfSrv);
        }
    }

    /* 2048x2048 directional shadow map */
    D3D11_TEXTURE2D_DESC std = {};
    std.Width = kShadowMapSize;
    std.Height = kShadowMapSize;
    std.MipLevels = 1;
    std.ArraySize = 1;
    std.Format = DXGI_FORMAT_R24G8_TYPELESS;
    std.SampleDesc.Count = 1;
    std.Usage = D3D11_USAGE_DEFAULT;
    std.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(dev->CreateTexture2D(&std, nullptr, &shadowTex))) {
        errOut = QStringLiteral("Failed to create 2048x2048 shadow map texture.");
        return false;
    }
    D3D11_DEPTH_STENCIL_VIEW_DESC dsvd = {};
    dsvd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsvd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    dev->CreateDepthStencilView(shadowTex.Get(), &dsvd, &shadowDsv);

    D3D11_SHADER_RESOURCE_VIEW_DESC srvd = {};
    srvd.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    srvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvd.Texture2D.MipLevels = 1;
    dev->CreateShaderResourceView(shadowTex.Get(), &srvd, &shadowSrv);

    return true;
}

bool LtMangaRenderer::Impl::ensureRenderTargets(int width, int height, QString &errOut)
{
    if (targetWidth == width && targetHeight == height && rt0Rtv && outInkRtv) {
        return true;
    }

    ID3D11Device *dev = ctx->native()->device.Get();
    auto makeRt = [&](DXGI_FORMAT fmt, ComPtr<ID3D11Texture2D> &tex, ComPtr<ID3D11RenderTargetView> &rtv, ComPtr<ID3D11ShaderResourceView> *srv) -> bool {
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = static_cast<UINT>(width);
        td.Height = static_cast<UINT>(height);
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = fmt;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(dev->CreateTexture2D(&td, nullptr, &tex))) return false;
        if (FAILED(dev->CreateRenderTargetView(tex.Get(), nullptr, &rtv))) return false;
        if (srv && FAILED(dev->CreateShaderResourceView(tex.Get(), nullptr, srv->ReleaseAndGetAddressOf()))) return false;
        return true;
    };

    if (!makeRt(DXGI_FORMAT_R8G8B8A8_UNORM, rt0Tex, rt0Rtv, &rt0Srv)
        || !makeRt(DXGI_FORMAT_R16G16B16A16_FLOAT, rt1Tex, rt1Rtv, &rt1Srv)
        || !makeRt(DXGI_FORMAT_R8G8B8A8_UNORM, rt2Tex, rt2Rtv, &rt2Srv)
        || !makeRt(DXGI_FORMAT_R8G8B8A8_UNORM, outInkTex, outInkRtv, nullptr)
        || !makeRt(DXGI_FORMAT_R8G8B8A8_UNORM, outToneTex, outToneRtv, nullptr)
        || !makeRt(DXGI_FORMAT_R8G8B8A8_UNORM, outMaskTex, outMaskRtv, nullptr)
        || !makeRt(DXGI_FORMAT_R8G8B8A8_UNORM, outCompTex, outCompRtv, nullptr)) {
        errOut = QStringLiteral("Failed to create offscreen D3D11 render targets.");
        return false;
    }

    D3D11_TEXTURE2D_DESC dtd = {};
    dtd.Width = static_cast<UINT>(width);
    dtd.Height = static_cast<UINT>(height);
    dtd.MipLevels = 1;
    dtd.ArraySize = 1;
    dtd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dtd.SampleDesc.Count = 1;
    dtd.Usage = D3D11_USAGE_DEFAULT;
    dtd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(dev->CreateTexture2D(&dtd, nullptr, &depthTex))
        || FAILED(dev->CreateDepthStencilView(depthTex.Get(), nullptr, &depthDsv))) {
        errOut = QStringLiteral("Failed to create D3D11 depth buffer.");
        return false;
    }

    D3D11_TEXTURE2D_DESC stgd = {};
    stgd.Width = static_cast<UINT>(width);
    stgd.Height = static_cast<UINT>(height);
    stgd.MipLevels = 1;
    stgd.ArraySize = 1;
    stgd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    stgd.SampleDesc.Count = 1;
    stgd.Usage = D3D11_USAGE_STAGING;
    stgd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(dev->CreateTexture2D(&stgd, nullptr, &stagingTex))) {
        errOut = QStringLiteral("Failed to create CPU staging readback texture.");
        return false;
    }

    targetWidth = width;
    targetHeight = height;
    return true;
}

const GpuModelCacheEntry *LtMangaRenderer::Impl::getOrUploadModel(const VrmModel &model)
{
    const QString key = model.contentSha256.isEmpty() ? model.sourcePath : model.contentSha256;
    if (gpuModels.contains(key)) {
        /* Refresh LRU */
        auto it = std::find(lruKeys.begin(), lruKeys.end(), key);
        if (it != lruKeys.end()) {
            lruKeys.erase(it);
        }
        lruKeys.push_back(key);
        return &gpuModels[key];
    }

    while (lruKeys.size() >= kMaxCachedGpuModels) {
        const QString evictKey = lruKeys.front();
        lruKeys.pop_front();
        gpuModels.remove(evictKey);
    }

    ID3D11Device *dev = ctx->native()->device.Get();
    GpuModelCacheEntry entry;
    entry.sha256 = key;

    /* Upload model textures */
    entry.textureSrvs.resize(model.textures.size());
    for (size_t t = 0; t < model.textures.size(); ++t) {
        const QImage img = model.textures[t].imageRgba8.convertToFormat(QImage::Format_RGBA8888);
        if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
            continue;
        }
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = static_cast<UINT>(img.width());
        td.Height = static_cast<UINT>(img.height());
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA initData = {img.constBits(), static_cast<UINT>(img.bytesPerLine()), 0};
        ComPtr<ID3D11Texture2D> tex;
        if (SUCCEEDED(dev->CreateTexture2D(&td, &initData, &tex))) {
            dev->CreateShaderResourceView(tex.Get(), nullptr, &entry.textureSrvs[t]);
        }
    }

    /* Upload mesh primitives */
    entry.meshes.resize(model.meshes.size());
    for (size_t m = 0; m < model.meshes.size(); ++m) {
        const VrmMesh &mesh = model.meshes[m];
        entry.meshes[m].primitives.resize(mesh.primitives.size());
        for (size_t p = 0; p < mesh.primitives.size(); ++p) {
            const VrmPrimitive &prim = mesh.primitives[p];
            GpuPrimitiveBuffers gpuPrim;
            gpuPrim.materialIndex = prim.materialIndex;
            gpuPrim.vertexCount = static_cast<UINT>(prim.vertices.size());
            gpuPrim.indexCount = static_cast<UINT>(prim.indices.size());

            if (!prim.vertices.empty() && !prim.indices.empty()) {
                D3D11_BUFFER_DESC vbd = {};
                vbd.ByteWidth = static_cast<UINT>(prim.vertices.size() * sizeof(VrmVertex));
                vbd.Usage = D3D11_USAGE_IMMUTABLE;
                vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
                D3D11_SUBRESOURCE_DATA vInit = {prim.vertices.data(), 0, 0};
                dev->CreateBuffer(&vbd, &vInit, &gpuPrim.vertexBuffer);

                D3D11_BUFFER_DESC ibd = {};
                ibd.ByteWidth = static_cast<UINT>(prim.indices.size() * sizeof(std::uint32_t));
                ibd.Usage = D3D11_USAGE_IMMUTABLE;
                ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
                D3D11_SUBRESOURCE_DATA iInit = {prim.indices.data(), 0, 0};
                dev->CreateBuffer(&ibd, &iInit, &gpuPrim.indexBuffer);
            }
            entry.meshes[m].primitives[p] = std::move(gpuPrim);
        }
    }

    gpuModels.insert(key, std::move(entry));
    lruKeys.push_back(key);
    return &gpuModels[key];
}

QImage LtMangaRenderer::Impl::readbackTexture(ID3D11Texture2D *tex, int width, int height, QImage::Format fmt)
{
    ID3D11DeviceContext *dc = ctx->native()->context.Get();
    dc->CopyResource(stagingTex.Get(), tex);
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    if (FAILED(dc->Map(stagingTex.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
        return {};
    }
    QImage img(width, height, fmt);
    const int rowBytes = width * 4;
    for (int y = 0; y < height; ++y) {
        const auto *srcRow = static_cast<const uchar *>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch;
        std::memcpy(img.scanLine(y), srcRow, static_cast<size_t>(rowBytes));
    }
    dc->Unmap(stagingTex.Get(), 0);
    return img;
}

LtMangaRenderer::LtMangaRenderer() : m_impl(std::make_unique<Impl>()) {}
LtMangaRenderer::~LtMangaRenderer() { shutdown(); }

bool LtMangaRenderer::initialize(D3D11Context *context)
{
    shutdown();
    m_impl->ctx = context;
    QString err;
    m_impl->ready = m_impl->createPipelineResources(err);
    return m_impl->ready;
}

void LtMangaRenderer::shutdown()
{
    m_impl->gpuModels.clear();
    m_impl->lruKeys.clear();
    m_impl->targetWidth = 0;
    m_impl->targetHeight = 0;
    m_impl->ready = false;
    m_impl->ctx = nullptr;
}

bool LtMangaRenderer::isReady() const
{
    return m_impl->ready && m_impl->ctx && m_impl->ctx->isInitialized();
}

void LtMangaRenderer::evictModelFromGpuCache(const QString &contentSha256)
{
    m_impl->gpuModels.remove(contentSha256);
    auto it = std::find(m_impl->lruKeys.begin(), m_impl->lruKeys.end(), contentSha256);
    if (it != m_impl->lruKeys.end()) {
        m_impl->lruKeys.erase(it);
    }
}

void LtMangaRenderer::clearGpuCache()
{
    m_impl->gpuModels.clear();
    m_impl->lruKeys.clear();
}

bool LtMangaRenderer::renderGpuPasses(
    const std::vector<PosedCharacterInstance> &characters,
    const Camera3DParams &camera,
    const LtRenderParams &params,
    int width,
    int height,
    QString &errOut)
{
    if (!isReady()) {
        errOut = QStringLiteral("LtMangaRenderer is not initialized.");
        return false;
    }

    if (!m_impl->ensureRenderTargets(width, height, errOut)) {
        return false;
    }

    ID3D11Device *dev = m_impl->ctx->native()->device.Get();
    ID3D11DeviceContext *dc = m_impl->ctx->native()->context.Get();

    const float aspect = static_cast<float>(width) / static_cast<float>(std::max(1, height));
    const CameraMatrices cam = PoseEngine::computeCameraMatrices(characters, camera, aspect);
    const QMatrix4x4 shadowVp = PoseEngine::computeShadowViewProj(characters, params.lightYawDeg, params.lightPitchDeg);

    const float lyRad = qDegreesToRadians(params.lightYawDeg);
    const float lpRad = qDegreesToRadians(std::clamp(params.lightPitchDeg, 5.0f, 82.0f));
    const QVector3D lightDir = QVector3D(
        std::cos(lpRad) * std::sin(lyRad),
        std::sin(lpRad),
        std::cos(lpRad) * std::cos(lyRad)).normalized();

    CbFrameData frameData = {};
    copyMatrixColMajor(cam.viewProj, frameData.viewProj);
    copyMatrixColMajor(cam.view, frameData.view);
    copyMatrixColMajor(shadowVp, frameData.shadowViewProj);
    frameData.cameraPos[0] = cam.eye.x();
    frameData.cameraPos[1] = cam.eye.y();
    frameData.cameraPos[2] = cam.eye.z();
    frameData.cameraPos[3] = 1.0f;
    frameData.lightDir[0] = lightDir.x();
    frameData.lightDir[1] = lightDir.y();
    frameData.lightDir[2] = lightDir.z();
    frameData.lightDir[3] = 1.0f;
    frameData.outlineParams[0] = params.invertOutline ? std::clamp(params.lineThickness * 0.0014f, 0.0004f, 0.0065f) : 0.0f;
    frameData.outlineParams[1] = cam.nearPlane;
    frameData.outlineParams[2] = cam.farPlane;
    frameData.outlineParams[3] = params.showClayPreview ? 1.0f : 0.0f;
    frameData.animeStyleParams[0] = std::clamp(params.foreshorteningStrength, 0.0f, 1.0f);
    frameData.animeStyleParams[1] = params.enableFaceSdf ? 1.0f : 0.0f;
    frameData.animeStyleParams[2] = params.enableHairAngelRing ? 1.0f : 0.0f;
    frameData.animeStyleParams[3] = 0.0f;
    dc->UpdateSubresource(m_impl->cbFrame.Get(), 0, nullptr, &frameData, 0, 0);

    /* Evaluate characters & ensure GPU cache buffers */
    struct PreparedChar
    {
        EvaluatedCharacter eval;
        const GpuModelCacheEntry *gpu = nullptr;
        CharacterLookOverrides look;
        float charCenterViewZ = 1.45f;
    };
    std::vector<PreparedChar> prepared;
    prepared.reserve(characters.size());
    for (const PosedCharacterInstance &ch : characters) {
        if (!ch.model || !ch.model->valid) {
            continue;
        }
        PreparedChar pc;
        pc.eval = PoseEngine::evaluateCharacter(ch);
        pc.gpu = m_impl->getOrUploadModel(*ch.model);
        pc.look = ch.lookOverrides;
        if (pc.gpu) {
            const QVector3D viewHead = cam.view.map(pc.eval.headWorldPos);
            pc.charCenterViewZ = std::max(0.5f, -viewHead.z());
            prepared.push_back(std::move(pc));
        }
    }

    auto bindBonesForDraw = [&](const PreparedChar &pc, int skinIndex) {
        std::memcpy(
            m_impl->stagingBones.data(),
            m_impl->identityBones.data(),
            kMaxGpuBones * sizeof(GpuBoneMatrix));
        if (skinIndex >= 0 && static_cast<size_t>(skinIndex) < pc.eval.skinJointMatrices.size()) {
            const auto &mats = pc.eval.skinJointMatrices[static_cast<size_t>(skinIndex)];
            const size_t cnt = std::min<size_t>(mats.size(), kMaxGpuBones);
            for (size_t j = 0; j < cnt; ++j) {
                copyMatrixColMajor(mats[j], m_impl->stagingBones[j].m);
            }
        }
        D3D11_MAPPED_SUBRESOURCE mapped = {};
        if (SUCCEEDED(dc->Map(m_impl->bonesBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            std::memcpy(mapped.pData, m_impl->stagingBones.data(), kMaxGpuBones * sizeof(GpuBoneMatrix));
            dc->Unmap(m_impl->bonesBuffer.Get(), 0);
        }
    };

    auto drawPrimitive = [&](const PreparedChar &pc, const EvaluatedMeshDraw &drawItem, int primIndex, bool allowBlendOnly) {
        const VrmMesh &cpuMesh = pc.eval.model->meshes[static_cast<size_t>(drawItem.meshIndex)];
        const GpuMeshData &gpuMesh = pc.gpu->meshes[static_cast<size_t>(drawItem.meshIndex)];
        const VrmPrimitive &cpuPrim = cpuMesh.primitives[static_cast<size_t>(primIndex)];
        const GpuPrimitiveBuffers &gpuPrim = gpuMesh.primitives[static_cast<size_t>(primIndex)];
        if (gpuPrim.indexCount == 0 || !gpuPrim.vertexBuffer || !gpuPrim.indexBuffer) {
            return;
        }

        VrmMaterial mat;
        if (cpuPrim.materialIndex >= 0 && static_cast<size_t>(cpuPrim.materialIndex) < pc.eval.model->materials.size()) {
            mat = pc.eval.model->materials[static_cast<size_t>(cpuPrim.materialIndex)];
        }
        const bool isBlend = (mat.alphaMode == VrmAlphaMode::Blend);
        if (allowBlendOnly != isBlend) {
            return;
        }

        /* Apply morph deltas dynamically if active */
        ComPtr<ID3D11Buffer> morphedVb;
        bool hasActiveMorph = false;
        if (!pc.eval.activeMorphWeights.isEmpty() && !cpuPrim.morphTargets.empty()) {
            for (size_t t = 0; t < cpuPrim.morphTargets.size(); ++t) {
                const quint64 k = (static_cast<quint64>(static_cast<quint32>(drawItem.meshIndex)) << 32)
                    | static_cast<quint64>(static_cast<quint32>(t));
                if (pc.eval.activeMorphWeights.value(k, 0.0f) > 0.001f) {
                    hasActiveMorph = true;
                    break;
                }
            }
        }
        if (hasActiveMorph) {
            std::vector<VrmVertex> morphed = cpuPrim.vertices;
            for (size_t t = 0; t < cpuPrim.morphTargets.size(); ++t) {
                const quint64 k = (static_cast<quint64>(static_cast<quint32>(drawItem.meshIndex)) << 32)
                    | static_cast<quint64>(static_cast<quint32>(t));
                const float w = pc.eval.activeMorphWeights.value(k, 0.0f);
                if (w > 0.001f) {
                    const auto &deltas = cpuPrim.morphTargets[t].positionDeltas;
                    const size_t vc = std::min(morphed.size(), deltas.size());
                    for (size_t v = 0; v < vc; ++v) {
                        morphed[v].pos[0] += deltas[v].x() * w;
                        morphed[v].pos[1] += deltas[v].y() * w;
                        morphed[v].pos[2] += deltas[v].z() * w;
                    }
                }
            }
            D3D11_BUFFER_DESC vbd = {};
            vbd.ByteWidth = static_cast<UINT>(morphed.size() * sizeof(VrmVertex));
            vbd.Usage = D3D11_USAGE_IMMUTABLE;
            vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA initData = {morphed.data(), 0, 0};
            dev->CreateBuffer(&vbd, &initData, &morphedVb);
        }

        CbDrawData drawData = {};
        copyMatrixColMajor(drawItem.nodeWorld, drawData.nodeWorld);
        std::memcpy(drawData.baseColor, mat.baseColor, sizeof(drawData.baseColor));
        std::memcpy(drawData.shadeColor, mat.shadeColor, sizeof(drawData.shadeColor));
        if (pc.look.enabled) {
            const float *tint = nullptr;
            if (mat.role == VrmMaterialRole::Hair) tint = pc.look.hairTint;
            else if (mat.role == VrmMaterialRole::BodyCloth) tint = pc.look.clothTint;
            else if (mat.role == VrmMaterialRole::FaceSkin) tint = pc.look.skinTint;
            if (tint && tint[3] > 0.001f) {
                for (int c = 0; c < 3; ++c) {
                    const float mult = 1.0f + (tint[c] - 1.0f) * tint[3];
                    drawData.baseColor[c] *= mult;
                    drawData.shadeColor[c] *= mult;
                }
            }
        }
        drawData.matFlags[0] = mat.alphaCutoff;
        drawData.matFlags[1] = encodeMatId(cpuPrim.materialIndex);
        drawData.matFlags[2] = mat.suppressOutline ? 0.0f : (mat.isFaceMaterial ? 0.34f : 1.0f);
        drawData.matFlags[3] = static_cast<float>(static_cast<int>(mat.alphaMode));
        drawData.drawFlags[0] = (drawItem.skinIndex >= 0) ? 1.0f : 0.0f;

        ID3D11ShaderResourceView *texSrv = m_impl->fallbackWhiteSrv.Get();
        bool hasTex = false;
        if (mat.baseColorTextureIndex >= 0 && static_cast<size_t>(mat.baseColorTextureIndex) < pc.gpu->textureSrvs.size()) {
            if (pc.gpu->textureSrvs[static_cast<size_t>(mat.baseColorTextureIndex)]) {
                texSrv = pc.gpu->textureSrvs[static_cast<size_t>(mat.baseColorTextureIndex)].Get();
                hasTex = true;
            }
        }
        drawData.drawFlags[1] = hasTex ? 1.0f : 0.0f;
        drawData.drawFlags[2] = params.shadowsEnabled ? 1.0f : 0.0f;
        drawData.drawFlags[3] = (mat.suppressOutline || mat.outlineWidthFactor <= 0.01f) ? 1.0f : 0.0f;

        drawData.headForward[0] = pc.eval.headForward.x();
        drawData.headForward[1] = pc.eval.headForward.y();
        drawData.headForward[2] = pc.eval.headForward.z();
        drawData.headForward[3] = static_cast<float>(static_cast<int>(mat.role));

        drawData.headRight[0] = pc.eval.headRight.x();
        drawData.headRight[1] = pc.eval.headRight.y();
        drawData.headRight[2] = pc.eval.headRight.z();
        drawData.headRight[3] = pc.charCenterViewZ;

        drawData.headPos[0] = pc.eval.headWorldPos.x();
        drawData.headPos[1] = pc.eval.headWorldPos.y();
        drawData.headPos[2] = pc.eval.headWorldPos.z();
        drawData.headPos[3] = pc.look.enabled
            ? std::clamp(pc.look.outlineWidthScale, 0.25f, 2.5f)
            : 1.0f;

        dc->UpdateSubresource(m_impl->cbDraw.Get(), 0, nullptr, &drawData, 0, 0);

        ID3D11Buffer *vb = morphedVb ? morphedVb.Get() : gpuPrim.vertexBuffer.Get();
        UINT stride = sizeof(VrmVertex);
        UINT offset = 0;
        dc->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
        dc->IASetIndexBuffer(gpuPrim.indexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
        dc->PSSetShaderResources(0, 1, &texSrv);
        dc->DrawIndexed(gpuPrim.indexCount, 0, 0);
    };

    dc->IASetInputLayout(m_impl->inputLayout.Get());
    dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    ID3D11Buffer *vsCbs[] = {m_impl->cbFrame.Get(), m_impl->cbDraw.Get()};
    dc->VSSetConstantBuffers(0, 2, vsCbs);
    ID3D11Buffer *psCbs[] = {m_impl->cbFrame.Get(), m_impl->cbDraw.Get()};
    dc->PSSetConstantBuffers(0, 2, psCbs);
    ID3D11ShaderResourceView *bonesSrv = m_impl->bonesSrv.Get();
    dc->VSSetShaderResources(2, 1, &bonesSrv);
    ID3D11SamplerState *meshSamps[] = {m_impl->sampLinear.Get(), m_impl->sampShadow.Get()};
    dc->PSSetSamplers(0, 2, meshSamps);

    /* ==================== PASS 0: 2048x2048 Directional Shadow Map ==================== */
    ID3D11ShaderResourceView *nullSrvs[4] = {nullptr, nullptr, nullptr, nullptr};
    dc->PSSetShaderResources(0, 4, nullSrvs);
    if (params.shadowsEnabled) {
        dc->ClearDepthStencilView(m_impl->shadowDsv.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
        dc->OMSetRenderTargets(0, nullptr, m_impl->shadowDsv.Get());
        D3D11_VIEWPORT shVp = {0.0f, 0.0f, static_cast<float>(kShadowMapSize), static_cast<float>(kShadowMapSize), 0.0f, 1.0f};
        dc->RSSetViewports(1, &shVp);
        dc->RSSetState(m_impl->rsShadow.Get());
        dc->OMSetDepthStencilState(m_impl->dsDefault.Get(), 0);
        dc->OMSetBlendState(m_impl->bsOpaque.Get(), nullptr, 0xFFFFFFFF);
        dc->VSSetShader(m_impl->vsShadow.Get(), nullptr, 0);
        dc->PSSetShader(m_impl->psShadow.Get(), nullptr, 0);

        for (const PreparedChar &pc : prepared) {
            int lastSkin = -999;
            for (const EvaluatedMeshDraw &d : pc.eval.draws) {
                if (d.skinIndex != lastSkin) {
                    bindBonesForDraw(pc, d.skinIndex);
                    lastSkin = d.skinIndex;
                }
                const size_t primCnt = pc.eval.model->meshes[static_cast<size_t>(d.meshIndex)].primitives.size();
                for (size_t p = 0; p < primCnt; ++p) {
                    drawPrimitive(pc, d, static_cast<int>(p), false);
                }
            }
        }
    }

    /* ==================== PASS 1: Opaque + MASK G-Buffer MRT ==================== */
    const float clearRt0[4] = {1.0f, 1.0f, 1.0f, 0.0f}; // a=0 background
    const float clearRt1[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    const float clearRt2[4] = {0.0f, 1.0f, 1.0f, 0.0f};
    dc->ClearRenderTargetView(m_impl->rt0Rtv.Get(), clearRt0);
    dc->ClearRenderTargetView(m_impl->rt1Rtv.Get(), clearRt1);
    dc->ClearRenderTargetView(m_impl->rt2Rtv.Get(), clearRt2);
    dc->ClearDepthStencilView(m_impl->depthDsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

    ID3D11RenderTargetView *gbufRtvs[] = {m_impl->rt0Rtv.Get(), m_impl->rt1Rtv.Get(), m_impl->rt2Rtv.Get()};
    dc->OMSetRenderTargets(3, gbufRtvs, m_impl->depthDsv.Get());
    D3D11_VIEWPORT vp = {0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f};
    dc->RSSetViewports(1, &vp);
    dc->OMSetDepthStencilState(m_impl->dsDefault.Get(), 0);
    dc->OMSetBlendState(m_impl->bsOpaque.Get(), nullptr, 0xFFFFFFFF);
    ID3D11ShaderResourceView *shSrv = m_impl->shadowSrv.Get();
    dc->PSSetShaderResources(1, 1, &shSrv);
    ID3D11ShaderResourceView *faceSdfSrv = m_impl->faceSdfSrv.Get();
    dc->PSSetShaderResources(3, 1, &faceSdfSrv);
    dc->VSSetShader(m_impl->vsMain.Get(), nullptr, 0);
    dc->PSSetShader(m_impl->psGBuffer.Get(), nullptr, 0);

    for (const PreparedChar &pc : prepared) {
        int lastSkin = -999;
        for (const EvaluatedMeshDraw &d : pc.eval.draws) {
            if (d.skinIndex != lastSkin) {
                bindBonesForDraw(pc, d.skinIndex);
                lastSkin = d.skinIndex;
            }
            const auto &mesh = pc.eval.model->meshes[static_cast<size_t>(d.meshIndex)];
            for (size_t p = 0; p < mesh.primitives.size(); ++p) {
                const int matIdx = mesh.primitives[p].materialIndex;
                const bool dbl = (matIdx >= 0 && static_cast<size_t>(matIdx) < pc.eval.model->materials.size())
                    ? pc.eval.model->materials[static_cast<size_t>(matIdx)].doubleSided
                    : false;
                dc->RSSetState(dbl ? m_impl->rsCullNone.Get() : m_impl->rsCullBack.Get());
                drawPrimitive(pc, d, static_cast<int>(p), false);
            }
        }
    }

    /* Optional Inverted-Hull Silhouette pass (opaque/MASK back-face extrude, excluding eye/lash overlays) */
    if (params.invertOutline) {
        dc->RSSetState(m_impl->rsCullFront.Get());
        dc->VSSetShader(m_impl->vsHull.Get(), nullptr, 0);
        dc->PSSetShader(m_impl->psHull.Get(), nullptr, 0);
        for (const PreparedChar &pc : prepared) {
            int lastSkin = -999;
            for (const EvaluatedMeshDraw &d : pc.eval.draws) {
                if (d.skinIndex != lastSkin) {
                    bindBonesForDraw(pc, d.skinIndex);
                    lastSkin = d.skinIndex;
                }
                const size_t primCnt = pc.eval.model->meshes[static_cast<size_t>(d.meshIndex)].primitives.size();
                for (size_t p = 0; p < primCnt; ++p) {
                    drawPrimitive(pc, d, static_cast<int>(p), false);
                }
            }
        }
    }

    /* ==================== PASS 1.5: Transparent BLEND Materials onto RT0 ==================== */
    ID3D11RenderTargetView *blendRtv = m_impl->rt0Rtv.Get();
    dc->OMSetRenderTargets(1, &blendRtv, m_impl->depthDsv.Get());
    dc->OMSetDepthStencilState(m_impl->dsBlendReadOnly.Get(), 0);
    dc->OMSetBlendState(m_impl->bsAlphaBlend.Get(), nullptr, 0xFFFFFFFF);
    dc->VSSetShader(m_impl->vsMain.Get(), nullptr, 0);
    dc->PSSetShader(m_impl->psBlend.Get(), nullptr, 0);

    for (const PreparedChar &pc : prepared) {
        int lastSkin = -999;
        for (const EvaluatedMeshDraw &d : pc.eval.draws) {
            if (d.skinIndex != lastSkin) {
                bindBonesForDraw(pc, d.skinIndex);
                lastSkin = d.skinIndex;
            }
            const auto &mesh = pc.eval.model->meshes[static_cast<size_t>(d.meshIndex)];
            for (size_t p = 0; p < mesh.primitives.size(); ++p) {
                const int matIdx = mesh.primitives[p].materialIndex;
                const bool dbl = (matIdx >= 0 && static_cast<size_t>(matIdx) < pc.eval.model->materials.size())
                    ? pc.eval.model->materials[static_cast<size_t>(matIdx)].doubleSided
                    : true;
                dc->RSSetState(dbl ? m_impl->rsCullNone.Get() : m_impl->rsCullBack.Get());
                drawPrimitive(pc, d, static_cast<int>(p), true);
            }
        }
    }

    /* ==================== PASS 2: Fullscreen Export-DPI LT Compositor ==================== */
    dc->OMSetRenderTargets(0, nullptr, nullptr);
    const float clearBlackTrans[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const float clearWhiteTrans[4] = {1.0f, 1.0f, 1.0f, 0.0f};
    dc->ClearRenderTargetView(m_impl->outInkRtv.Get(), clearBlackTrans);
    dc->ClearRenderTargetView(m_impl->outToneRtv.Get(), clearWhiteTrans);
    dc->ClearRenderTargetView(m_impl->outMaskRtv.Get(), clearBlackTrans);
    dc->ClearRenderTargetView(m_impl->outCompRtv.Get(), clearWhiteTrans);

    ID3D11RenderTargetView *postRtvs[] = {
        m_impl->outInkRtv.Get(),
        m_impl->outToneRtv.Get(),
        m_impl->outMaskRtv.Get(),
        m_impl->outCompRtv.Get()
    };
    dc->OMSetRenderTargets(4, postRtvs, nullptr);
    dc->RSSetState(m_impl->rsCullNone.Get());
    dc->OMSetDepthStencilState(m_impl->dsDisabled.Get(), 0);
    dc->OMSetBlendState(m_impl->bsOpaque.Get(), nullptr, 0xFFFFFFFF);

    CbPostData postData = {};
    postData.texSize[0] = static_cast<float>(width);
    postData.texSize[1] = static_cast<float>(height);
    postData.texSize[2] = 1.0f / static_cast<float>(width);
    postData.texSize[3] = 1.0f / static_cast<float>(height);
    postData.edgeParams[0] = params.lineThickness;
    postData.edgeParams[1] = params.depthEdgeThreshold;
    postData.edgeParams[2] = params.normalEdgeThreshold;
    postData.edgeParams[3] = params.rimWhiteKnockout ? 1.0f : 0.0f;
    postData.toneParams[0] = static_cast<float>(static_cast<int>(params.styleMode));
    postData.toneParams[1] = static_cast<float>(std::clamp(params.toneBands, 2, 6));
    postData.toneParams[2] = std::clamp(params.screentoneDensity, 0.1f, 1.5f);
    postData.toneParams[3] = std::clamp(params.screentonePitchPx, 2.5f, 18.0f);
    postData.extraParams[0] = params.screentoneAngleDeg;
    postData.extraParams[1] = std::clamp(params.depthFogStrength, 0.0f, 1.0f);
    postData.extraParams[2] = std::clamp(params.crosshatchStrength, 0.0f, 1.0f);
    postData.extraParams[3] = params.bluePencilDraft ? 1.0f : 0.0f;

    float vanishU = 0.5f;
    float vanishV = 0.42f;
    if (!prepared.empty()) {
        const QVector4D clipHead = cam.viewProj.map(QVector4D(prepared[0].eval.headWorldPos, 1.0f));
        if (std::abs(clipHead.w()) > 1e-4f) {
            vanishU = std::clamp((clipHead.x() / clipHead.w()) * 0.5f + 0.5f, 0.15f, 0.85f);
            vanishV = std::clamp(0.5f - (clipHead.y() / clipHead.w()) * 0.5f, 0.15f, 0.85f);
        }
    }
    postData.speedlineParams[0] = static_cast<float>(std::clamp(params.speedlinesMode, 0, 3));
    postData.speedlineParams[1] = std::clamp(params.speedlinesStrength, 0.0f, 1.0f);
    postData.speedlineParams[2] = vanishU;
    postData.speedlineParams[3] = vanishV;
    postData.backdropParams[0] = static_cast<float>(std::clamp(params.backdropMode, 0, 4));
    postData.backdropParams[1] = 0.0f;
    postData.backdropParams[2] = 0.0f;
    postData.backdropParams[3] = 0.0f;

    dc->UpdateSubresource(m_impl->cbPost.Get(), 0, nullptr, &postData, 0, 0);

    ID3D11ShaderResourceView *nullVsSrv = nullptr;
    dc->VSSetShaderResources(2, 1, &nullVsSrv);
    dc->PSSetShaderResources(0, 4, nullSrvs);

    ID3D11Buffer *postCb = m_impl->cbPost.Get();
    dc->PSSetConstantBuffers(0, 1, &postCb);
    ID3D11SamplerState *postSamp = m_impl->sampPoint.Get();
    dc->PSSetSamplers(0, 1, &postSamp);
    ID3D11ShaderResourceView *postSrvs[] = {m_impl->rt0Srv.Get(), m_impl->rt1Srv.Get(), m_impl->rt2Srv.Get()};
    dc->PSSetShaderResources(0, 3, postSrvs);

    dc->IASetInputLayout(nullptr);
    dc->VSSetShader(m_impl->vsQuad.Get(), nullptr, 0);
    dc->PSSetShader(m_impl->psLtComposite.Get(), nullptr, 0);
    dc->Draw(3, 0);

    dc->PSSetShaderResources(0, 4, nullSrvs);
    dc->OMSetRenderTargets(0, nullptr, nullptr);
    return true;
}

LtRenderOutput LtMangaRenderer::renderScene(
    const std::vector<PosedCharacterInstance> &characters,
    const Camera3DParams &camera,
    const LtRenderParams &params)
{
    QElapsedTimer timer;
    timer.start();

    LtRenderOutput out;
    const int width = std::clamp(params.width, 64, 4096);
    const int height = std::clamp(params.height, 64, 4096);
    QString err;
    if (!renderGpuPasses(characters, camera, params, width, height, err)) {
        out.errorMessage = err;
        return out;
    }

    out.usedSoftwareWarp = m_impl->ctx->isSoftwareWarp();
    out.inkLayer = m_impl->readbackTexture(m_impl->outInkTex.Get(), width, height, QImage::Format_RGBA8888);
    out.toneLayer = m_impl->readbackTexture(m_impl->outToneTex.Get(), width, height, QImage::Format_RGBA8888);
    if (params.styleMode == LtStyleMode::WebtoonColor) {
        out.colorLayer = out.toneLayer;
    }
    out.maskLayer = m_impl->readbackTexture(m_impl->outMaskTex.Get(), width, height, QImage::Format_RGBA8888);
    out.compositePreview = m_impl->readbackTexture(m_impl->outCompTex.Get(), width, height, QImage::Format_RGBA8888);
    out.renderTimeMs = timer.elapsed();
    out.success = !out.compositePreview.isNull() && !out.inkLayer.isNull();
    return out;
}

bool LtMangaRenderer::renderSceneToTexture(
    const std::vector<PosedCharacterInstance> &characters,
    const Camera3DParams &camera,
    const LtRenderParams &params,
    void *dstId3d11Texture2D,
    qint64 *outRenderMs)
{
    QElapsedTimer timer;
    timer.start();

    if (!isReady() || !dstId3d11Texture2D) {
        return false;
    }
    auto *dstTex = static_cast<ID3D11Texture2D *>(dstId3d11Texture2D);
    D3D11_TEXTURE2D_DESC dstDesc = {};
    dstTex->GetDesc(&dstDesc);
    const int width = std::clamp(static_cast<int>(dstDesc.Width), 64, 4096);
    const int height = std::clamp(static_cast<int>(dstDesc.Height), 64, 4096);

    QString err;
    if (!renderGpuPasses(characters, camera, params, width, height, err) || !m_impl->outCompTex) {
        return false;
    }

    ID3D11DeviceContext *dc = m_impl->ctx->native()->context.Get();
    const D3D11_BOX srcBox = {
        0u,
        0u,
        0u,
        std::min<UINT>(dstDesc.Width, static_cast<UINT>(width)),
        std::min<UINT>(dstDesc.Height, static_cast<UINT>(height)),
        1u
    };
    dc->CopySubresourceRegion(dstTex, 0, 0, 0, 0, m_impl->outCompTex.Get(), 0, &srcBox);
    if (outRenderMs) {
        *outRenderMs = timer.elapsed();
    }
    return true;
}

} // namespace Render3D
