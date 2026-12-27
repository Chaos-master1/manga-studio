#include "LtMangaRenderer.h"
#include "D3D11Internal.h"
#include "NormalizedBoneRig.h"
#include "PoseEngine.h"

#include <QElapsedTimer>
#include <QHash>
#include <QPainter>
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
constexpr size_t kMaxCachedMorphVbs = 128;

struct GpuPrimitiveBuffers
{
    ComPtr<ID3D11Buffer> vertexBuffer;
    ComPtr<ID3D11Buffer> indexBuffer;
    UINT indexCount = 0;
    UINT vertexCount = 0;
    int materialIndex = 0;
    QVector3D localCentroid = QVector3D(0.0f, 0.0f, 0.0f);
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
    float headRight[4];    // xyz=posed head right, w=charCenterViewZ
    float headPos[4];      // xyz=posed head world pos, w=charOutlineScale
    float instanceInfo[4]; // x=instanceIdNorm, y=matOutlineFactor, z=unused, w=unused
};

struct alignas(16) CbPostData
{
    float texSize[4];         // x=w, y=h, z=1/w, w=1/h
    float edgeParams[4];      // x=lineThickness, y=depthThresh, z=normalThresh, w=rimKnockout
    float toneParams[4];      // x=styleMode(0/1/2), y=toneBands, z=density, w=pitchPx
    float extraParams[4];     // x=angleDeg, y=depthFog, z=crosshatch, w=bluePencil
    float speedlineParams[4]; // x=mode(0/1/2/3), y=strength, z=vanishingX, w=vanishingY
    float backdropParams[4];  // x=backdropMode(0..4), y=betaNuri, z=weatherMode, w=ssaaScale
    float v4StudioParams[4];  // x=enableStudioAo(0/1), y=inkWeightMod(0..1), z=reserved, w=reserved
    float v4LightDir[4];      // xyz=normalized world light dir, w=reserved
};

/* HLSL Shader Sources (compiled once at initialize() via D3DCompile) */
const char *kMeshShaderHlslPart1 = R"hlsl(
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
    float4 gHeadRight;    // xyz=headRight, w=charCenterViewZ
    float4 gHeadPos;      // xyz=headPos, w=charOutlineScale
    float4 gInstanceInfo; // x=instanceIdNorm, y=matOutlineFactor, z=reserved, w=reserved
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
    float3 smoothNormal : TEXCOORD2;
    float vertexAo : TEXCOORD3;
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
    float vertexAo : TEXCOORD6;
};

/* Wave 39: Dual Quaternion Skinning helpers (column-major BoneMatrix -> rigid unit dual quat) */
float4 Mat3ToQuat(float3 c0, float3 c1, float3 c2)
{
    float tr = c0.x + c1.y + c2.z;
    float4 q;
    if (tr > 0.0)
    {
        float s = sqrt(tr + 1.0) * 2.0;
        q = float4((c1.z - c2.y) / s, (c2.x - c0.z) / s, (c0.y - c1.x) / s, 0.25 * s);
    }
    else if (c0.x > c1.y && c0.x > c2.z)
    {
        float s = sqrt(max(1.0 + c0.x - c1.y - c2.z, 1e-6)) * 2.0;
        q = float4(0.25 * s, (c1.x + c0.y) / s, (c2.x + c0.z) / s, (c1.z - c2.y) / s);
    }
    else if (c1.y > c2.z)
    {
        float s = sqrt(max(1.0 + c1.y - c0.x - c2.z, 1e-6)) * 2.0;
        q = float4((c1.x + c0.y) / s, 0.25 * s, (c2.y + c1.z) / s, (c2.x - c0.z) / s);
    }
    else
    {
        float s = sqrt(max(1.0 + c2.z - c0.x - c1.y, 1e-6)) * 2.0;
        q = float4((c2.x + c0.z) / s, (c2.y + c1.z) / s, 0.25 * s, (c0.y - c1.x) / s);
    }
    return normalize(q + float4(0.0, 0.0, 0.0, 1e-7));
}

void BoneToDualQuat(BoneMatrix b, out float4 qR, out float4 qD, out float3 qScale)
{
    float sx = max(length(b.col0.xyz), 1e-5);
    float sy = max(length(b.col1.xyz), 1e-5);
    float sz = max(length(b.col2.xyz), 1e-5);
    qScale = float3(sx, sy, sz);
    qR = Mat3ToQuat(b.col0.xyz / sx, b.col1.xyz / sy, b.col2.xyz / sz);
    float3 t = b.col3.xyz;
    qD = 0.5 * float4(
        t.x * qR.w + t.y * qR.z - t.z * qR.y,
        t.y * qR.w + t.z * qR.x - t.x * qR.z,
        t.z * qR.w + t.x * qR.y - t.y * qR.x,
       -t.x * qR.x - t.y * qR.y - t.z * qR.z);
}

float3 SafeNormalize(float3 v, float3 fallback)
{
    float lenSq = dot(v, v);
    return (lenSq > 1e-10) ? (v * rsqrt(lenSq)) : fallback;
}

float3 QuatRotate(float4 q, float3 v)
{
    float3 t = 2.0 * cross(q.xyz, v);
    return v + q.w * t + cross(q.xyz, t);
}

void SkinVertexEx(VS_IN input, float3 srcNrm, out float4 outWorldPos, out float3 outWorldNrm)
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

            if (gInstanceInfo.z > 0.5)
            {
                /* Wave 39/v6.1: Shortest-path Dual Quaternion Skinning preserving scale & dominant-weight pivot */
                float4 r0, d0, r1, d1, r2, d2, r3, d3;
                float3 s0, s1, s2, s3;
                BoneToDualQuat(b0, r0, d0, s0);
                BoneToDualQuat(b1, r1, d1, s1);
                BoneToDualQuat(b2, r2, d2, s2);
                BoneToDualQuat(b3, r3, d3, s3);
                float4 pivotR = r0;
                float maxW = w0;
                if (w1 > maxW) { pivotR = r1; maxW = w1; }
                if (w2 > maxW) { pivotR = r2; maxW = w2; }
                if (w3 > maxW) { pivotR = r3; }
                if (dot(r0, pivotR) < 0.0) { r0 = -r0; d0 = -d0; }
                if (dot(r1, pivotR) < 0.0) { r1 = -r1; d1 = -d1; }
                if (dot(r2, pivotR) < 0.0) { r2 = -r2; d2 = -d2; }
                if (dot(r3, pivotR) < 0.0) { r3 = -r3; d3 = -d3; }
                float4 bR = r0 * w0 + r1 * w1 + r2 * w2 + r3 * w3;
                float4 bD = d0 * w0 + d1 * w1 + d2 * w2 + d3 * w3;
                float3 bScale = s0 * w0 + s1 * w1 + s2 * w2 + s3 * w3;
                float lenR = max(length(bR), 1e-6);
                bR /= lenR;
                bD /= lenR;
                float3 trans = 2.0 * (bR.w * bD.xyz - bD.w * bR.xyz + cross(bR.xyz, bD.xyz));
                outWorldPos = float4(QuatRotate(bR, input.pos * bScale) + trans, 1.0);
                float3 invScale = 1.0 / max(bScale, float3(1e-4, 1e-4, 1e-4));
                outWorldNrm = SafeNormalize(QuatRotate(bR, srcNrm * invScale), float3(0.0, 1.0, 0.0));
                return;
            }

            float4 c0 = b0.col0 * w0 + b1.col0 * w1 + b2.col0 * w2 + b3.col0 * w3;
            float4 c1 = b0.col1 * w0 + b1.col1 * w1 + b2.col1 * w2 + b3.col1 * w3;
            float4 c2 = b0.col2 * w0 + b1.col2 * w1 + b2.col2 * w2 + b3.col2 * w3;
            float4 c3 = b0.col3 * w0 + b1.col3 * w1 + b2.col3 * w2 + b3.col3 * w3;

            outWorldPos = c0 * input.pos.x + c1 * input.pos.y + c2 * input.pos.z + c3;
            outWorldNrm = normalize(c0.xyz * srcNrm.x + c1.xyz * srcNrm.y + c2.xyz * srcNrm.z + float3(0.0, 0.0, 1e-6));
            return;
        }
    }
    outWorldPos = mul(gNodeWorld, float4(input.pos, 1.0));
    outWorldNrm = normalize(mul((float3x3)gNodeWorld, srcNrm) + float3(0.0, 0.0, 1e-6));
}

void SkinVertex(VS_IN input, out float4 outWorldPos, out float3 outWorldNrm)
{
    SkinVertexEx(input, input.normal, outWorldPos, outWorldNrm);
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
    o.vertexAo = input.vertexAo;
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
)hlsl";

const char *kMeshShaderHlslPart2 = R"hlsl(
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
    o.vertexAo = input.vertexAo;
    return o;
}

VS_OUT VS_Hull(VS_IN input)
{
    VS_OUT o;
    float4 wp;
    float3 wn;
    bool useSmoothHull = (gAnimeStyleParams.w > 0.5) && (dot(input.smoothNormal, input.smoothNormal) > 0.01);
    SkinVertexEx(input, useSmoothHull ? input.smoothNormal : input.normal, wp, wn);
    float distScale = clamp(length(gCameraPos.xyz - wp.xyz) * 0.45, 0.35, 2.2);
    float matFactor = max(gInstanceInfo.y, 0.0);
    wp.xyz += wn * (gOutlineParams.x * distScale * max(gHeadPos.w, 0.25) * matFactor);
    if (useSmoothHull)
    {
        float3 toCam = normalize(gCameraPos.xyz - wp.xyz + float3(0.0, 0.0, 1e-5));
        wp.xyz -= toCam * 0.0008;
    }
    o.worldPos = wp.xyz;
    o.worldNrm = -wn;
    o.viewPos = mul(gView, wp).xyz;
    o.viewNrm = normalize(mul((float3x3)gView, -wn) + float3(0.0, 0.0, 1e-6));
    o.clipPos = mul(gViewProj, wp);
    o.clipPos.xy *= ApplyForeshortenScale(-o.viewPos.z);
    o.uv = input.uv;
    o.shadowPos = mul(gShadowViewProj, wp);
    o.vertexAo = input.vertexAo;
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
    float3 faceCenter = gHeadPos.xyz + hUp * 0.085;
    float3 relPos = worldPos - faceCenter;
    float xHead = dot(relPos, hRgt) * sideSign;
    float yHead = dot(relPos, hUp);

    float uSdf = saturate(0.5 - xHead / 0.22);
    float vSdf = saturate(0.50 - yHead / 0.22);
    float sdfThresh = gFaceSdfTex.Sample(gSampLinear, float2(uSdf, vSdf)).r;
    float sdfLit = smoothstep(sdfThresh - 0.08, sdfThresh + 0.08, lightFactor);
    return saturate(max(sdfLit, smoothstep(0.68, 0.94, lightFactor) * 0.85));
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

    float3 wn = SafeNormalize(input.worldNrm, float3(0.0, 1.0, 0.0));
    float3 vn = SafeNormalize(input.viewNrm, float3(0.0, 0.0, 1.0));
    if (!isFrontFace)
    {
        wn = -wn;
        vn = -vn;
    }

    float3 L = SafeNormalize(gLightDir.xyz, float3(0.0, 0.707, 0.707));
    float ndotl = dot(wn, L);
    float shadow = SampleShadowPcf(input.shadowPos, max(ndotl, 0.0));
    float halfLambert = ndotl * 0.5 + 0.5;
    float litFactor = smoothstep(0.42, 0.56, halfLambert) * lerp(0.35, 1.0, shadow);

    int matRole = (int)(gHeadForward.w + 0.5);
    if (matRole == 1 && gAnimeStyleParams.y > 0.5)
    {
        /* FaceSkin: replace raw mesh shadow acne with clean procedural Anime Face SDF */
        float sdfLit = ComputeFaceSdfLit(input.worldPos, L);
        litFactor = sdfLit * lerp(0.74, 1.0, shadow);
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
    if (gAnimeStyleParams.w > 0.5 && gOutlineParams.w < 0.5)
    {
        /* Wave 40: Raytraced tinybvh vertex cavity AO (strictly opt-in under NPR v5/v6) */
        finalCol *= lerp(0.76, 1.0, saturate(input.vertexAo));
    }
    float3 V = SafeNormalize(-input.viewPos, float3(0.0, 0.0, 1.0));

    float angelRing = 0.0;
    if (matRole == 3 && gAnimeStyleParams.z > 0.5)
    {
        /* Hair Angel-Ring Crown Specular (v5.0 dual-lobe Kajiya-Kay anisotropic sheen when enabled) */
        float3 H = normalize(L + normalize(gCameraPos.xyz - input.worldPos));
        float ndoth = saturate(dot(wn, H));
        float upBand = exp(-pow((vn.y - 0.36) / 0.24, 2.0));
        angelRing = smoothstep(0.58, 0.76, ndoth) * upBand * saturate(halfLambert + 0.18);
        if (gAnimeStyleParams.w > 0.5)
        {
            float3 hairT = normalize(cross(wn, float3(1.0, 0.0, 0.0)) + float3(0.0, 1.0e-4, 0.0));
            float tdoth = dot(hairT, H);
            float primaryLobe = pow(sqrt(max(0.0, 1.0 - tdoth * tdoth)), 18.0);
            float secondaryBand = exp(-pow((vn.y - 0.12) / 0.18, 2.0)) * 0.45;
            angelRing = max(angelRing, saturate(primaryLobe * upBand * 0.85 + secondaryBand * ndoth * 0.55));
        }
        if (gOutlineParams.w < 0.5)
        {
            finalCol = lerp(finalCol, float3(1.0, 1.0, 1.0), angelRing * 0.72);
        }
    }

    float fresnel = pow(1.0 - saturate(dot(vn, V)), 3.2);
    float rim = max(fresnel * saturate(ndotl * 0.65 + 0.45), angelRing * 0.75);

    float linDepth = clamp(-input.viewPos.z / max(gOutlineParams.z, 1.0), 0.0, 1.0);

    o.colorRT0 = float4(finalCol, 1.0);
    o.normDepthRT1 = float4(vn, linDepth);
    o.metaRT2 = float4(gMatFlags.y, gInstanceInfo.x, gMatFlags.z, saturate(rim));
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

    float3 wn = SafeNormalize(input.worldNrm, float3(0.0, 1.0, 0.0));
    if (!isFrontFace)
    {
        wn = -wn;
    }
    float3 L = SafeNormalize(gLightDir.xyz, float3(0.0, 0.707, 0.707));
    float rawNdotL = dot(wn, L);
    float ndotl = rawNdotL * 0.5 + 0.5;
    float shadow = SampleShadowPcf(input.shadowPos, rawNdotL);
    float litFactor = smoothstep(0.40, 0.58, ndotl) * lerp(0.55, 1.0, shadow);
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
        float3 H = SafeNormalize(L + SafeNormalize(gCameraPos.xyz - input.worldPos, float3(0.0, 0.0, 1.0)), L);
        float3 vn = SafeNormalize(input.viewNrm, float3(0.0, 0.0, 1.0));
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
    o.colorRT0 = float4(0.0, 0.0, 0.0, 1.0);
    /* Negative W flags an inverted-hull silhouette pixel cleanly for Pass 2 LT separation */
    o.normDepthRT1 = float4(normalize(input.viewNrm), -max(linDepth, 0.001));
    o.metaRT2 = float4(gMatFlags.y, gInstanceInfo.x, 1.0, 0.0);
    return o;
}
)hlsl";

const char *kPostLtHlslPart1 = R"hlsl(
cbuffer CbPost : register(b0)
{
    float4 gTexSize;         // x=w, y=h, z=1/w, w=1/h
    float4 gEdgeParams;      // x=lineThickness, y=depthThresh, z=normalThresh, w=rimKnockout
    float4 gToneParams;      // x=styleMode, y=toneBands, z=density, w=pitchPx
    float4 gExtraParams;     // x=angleDeg, y=depthFog, z=crosshatch, w=bluePencil
    float4 gSpeedlineParams; // x=mode(0/1/2/3), y=strength(0..1), z=vanishingX, w=vanishingY
    float4 gBackdropParams;  // x=backdropMode(0..4), y=betaNuri, z=weatherMode, w=ssaaScale
    float4 gV4StudioParams;  // x=enableStudioAo(0/1), y=inkWeightMod(0..1), z=reserved, w=reserved
    float4 gV4LightDir;      // xyz=normalized world light dir, w=reserved
};

Texture2D gRT0 : register(t0);
Texture2D gRT1 : register(t1);
Texture2D gRT2 : register(t2);
SamplerState gSampPoint : register(s0);
SamplerState gSampLinearClamp : register(s1);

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
    float4 outEffect : SV_TARGET4;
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
    int2 maxPix = int2(max(0, (int)gTexSize.x - 1), max(0, (int)gTexSize.y - 1));
    int2 pix = clamp(int2(input.pos.xy), int2(0, 0), maxPix);
    int stepPx = clamp((int)round(gEdgeParams.x * 0.72), 1, 4);

    float4 c0 = gRT0.Load(int3(pix, 0));
    float4 nd0 = gRT1.Load(int3(pix, 0));
    float4 m0 = gRT2.Load(int3(pix, 0));

    float maskCenter = step(0.5, c0.a);
    bool isHull = (nd0.w < 0.0);
    float centerDepth = abs(nd0.w);
    float maxMaskDiff = 0.0;
    float maxDepthEdge = 0.0;
    float maxNormalEdge = 0.0;
    float maxMatEdge = 0.0;
    float maxInstEdge = 0.0;
    float maxLumEdge = 0.0;

    float cLum = dot(c0.rgb, float3(0.299, 0.587, 0.114));

    static const int2 kOffsets[8] = {
        int2(-1, -1), int2(0, -1), int2(1, -1),
        int2(-1,  0),              int2(1,  0),
        int2(-1,  1), int2(0,  1), int2(1,  1)
    };
    static const float kSobelX[8] = { -1.0,  0.0,  1.0, -2.0,  2.0, -1.0, 0.0, 1.0 };
    static const float kSobelY[8] = { -1.0, -2.0, -1.0,  0.0,  0.0,  1.0, 2.0, 1.0 };

    float depthGx = 0.0, depthGy = 0.0;
    float3 nrmGx = float3(0.0, 0.0, 0.0), nrmGy = float3(0.0, 0.0, 0.0);
    float lumGx = 0.0, lumGy = 0.0;
    float maskGx = 0.0, maskGy = 0.0;
    float neighborMaskSum = 0.0;
    bool allNeighborsInside = (maskCenter > 0.5);

    [unroll]
    for (int i = 0; i < 8; ++i)
    {
        int2 np = clamp(pix + kOffsets[i] * stepPx, int2(0, 0), maxPix);
        float4 nc = gRT0.Load(int3(np, 0));
        float4 nnd = gRT1.Load(int3(np, 0));
        float4 nm = gRT2.Load(int3(np, 0));

        float nMask = step(0.5, nc.a);
        maxMaskDiff = max(maxMaskDiff, abs(maskCenter - nMask));
        maskGx += nMask * kSobelX[i];
        maskGy += nMask * kSobelY[i];
        neighborMaskSum += nMask;
        if (nMask < 0.5) allNeighborsInside = false;

        if (maskCenter > 0.5 && nMask > 0.5)
        {
            float ndepth = abs(nnd.w);
            float dDiff = abs(centerDepth - ndepth) / max(centerDepth, 0.002);
            maxDepthEdge = max(maxDepthEdge, dDiff);
            depthGx += ndepth * kSobelX[i];
            depthGy += ndepth * kSobelY[i];

            float nDiff = length(nd0.xyz - nnd.xyz);
            maxNormalEdge = max(maxNormalEdge, nDiff);
            nrmGx += nnd.xyz * kSobelX[i];
            nrmGy += nnd.xyz * kSobelY[i];

            maxMatEdge = max(maxMatEdge, abs(m0.x - nm.x));
            maxInstEdge = max(maxInstEdge, abs(m0.y - nm.y));

            float nLum = dot(nc.rgb, float3(0.299, 0.587, 0.114));
            maxLumEdge = max(maxLumEdge, abs(cLum - nLum));
            lumGx += nLum * kSobelX[i];
            lumGy += nLum * kSobelY[i];
        }
    }

    if (stepPx >= 2)
    {
        static const int2 kInner4[4] = { int2(0, -1), int2(-1, 0), int2(1, 0), int2(0, 1) };
        int innerStep = max(1, stepPx / 2);
        [unroll]
        for (int j = 0; j < 4; ++j)
        {
            int2 np = clamp(pix + kInner4[j] * innerStep, int2(0, 0), maxPix);
            float4 nc = gRT0.Load(int3(np, 0));
            float4 nnd = gRT1.Load(int3(np, 0));
            float4 nm = gRT2.Load(int3(np, 0));
            float nMask = step(0.5, nc.a);
            maxMaskDiff = max(maxMaskDiff, abs(maskCenter - nMask));
            if (maskCenter > 0.5 && nMask > 0.5)
            {
                maxDepthEdge = max(maxDepthEdge, abs(centerDepth - abs(nnd.w)) / max(centerDepth, 0.002));
                maxNormalEdge = max(maxNormalEdge, length(nd0.xyz - nnd.xyz));
                maxMatEdge = max(maxMatEdge, abs(m0.x - nm.x));
                maxInstEdge = max(maxInstEdge, abs(m0.y - nm.y));
            }
        }
    }

    if (allNeighborsInside)
    {
        float sobelDepth = (length(float2(depthGx, depthGy)) * 0.25) / max(centerDepth, 0.002);
        float sobelNorm = length(nrmGx) * 0.25 + length(nrmGy) * 0.25;
        float sobelLum = length(float2(lumGx, lumGy)) * 0.25;
        maxDepthEdge = max(maxDepthEdge, sobelDepth);
        maxNormalEdge = max(maxNormalEdge, sobelNorm * 0.72);
        maxLumEdge = max(maxLumEdge, sobelLum);
    }

    float depthThresh = max(0.004, gEdgeParams.y);
    float normalThresh = max(0.10, gEdgeParams.z);
    float faceSuppress = m0.z; // 0=eye highlights, ~0.34=skin face, 1.0=hair/clothes

    float sobelMask = length(float2(maskGx, maskGy)) * 0.25;
    float outerEdge = smoothstep(0.18, 0.72, max(sobelMask, maxMaskDiff * 0.82));
    float depthLine = smoothstep(depthThresh, depthThresh * 1.9, maxDepthEdge);
    float normLine = smoothstep(normalThresh / max(faceSuppress, 0.12), (normalThresh * 1.8) / max(faceSuppress, 0.12), maxNormalEdge) * step(0.05, faceSuppress);
    float matLine = smoothstep(0.002, 0.0038, maxMatEdge);
    float instLine = smoothstep(0.0018, 0.0035, maxInstEdge);
    float detailLumThresh = lerp(0.18, 0.34, 1.0 - faceSuppress);
    float detailLine = smoothstep(detailLumThresh, detailLumThresh + 0.14, maxLumEdge);

    float hullAlpha = isHull ? smoothstep(0.5, 4.0, neighborMaskSum + 1.0) : 0.0;
    float rawInk = isHull
        ? hullAlpha
        : max(outerEdge, max(instLine, max(depthLine, max(normLine, max(matLine * 0.85, detailLine * 0.82)))));

    /* Wave 26B: Lighting- & depth-modulated variable G-Pen ink weight (strictly guarded!) */
    if (gV4StudioParams.y > 0.01 && (maskCenter > 0.5 || isHull))
    {
        float ndl = dot(normalize(nd0.xyz + float3(0.0, 0.0, 1e-4)), normalize(gV4LightDir.xyz));
        float shadowBoost = lerp(1.52, 0.62, saturate(ndl * 0.5 + 0.5));
        float depthWeight = lerp(1.22, 0.72, saturate(centerDepth * 0.30));
        float modFactor = lerp(1.0, shadowBoost * depthWeight, saturate(gV4StudioParams.y));
        rawInk = saturate(rawInk * modFactor);
    }

    if (gEdgeParams.w > 0.5 && m0.w > 0.62 && (outerEdge > 0.5 || isHull))
    {
        rawInk *= 0.18;
    }

    float3 inkRgb = (gExtraParams.w > 0.5) ? float3(0.16, 0.45, 0.86) : float3(0.0, 0.0, 0.0);
)hlsl";

const char *kPostLtHlslPart1b = R"hlsl(
    if (gExtraParams.w <= 0.5 && gToneParams.x > 1.5 && gV4StudioParams.z > 0.5 && (rawInk > 0.05 || isHull))
    {
        /* Wave 39: lilToon / Genshin tinted outlines ONLY in Webtoon Color mode (Mode 0 stays pure #000!) */
        float3 nearAlbedo = c0.rgb;
        if (isHull || maskCenter < 0.5)
        {
            float3 acc = float3(0.0, 0.0, 0.0);
            float cnt = 0.0;
            [unroll]
            for (int ti = 0; ti < 8; ++ti)
            {
                int2 tp = clamp(pix + kOffsets[ti] * max(1, stepPx), int2(0, 0), maxPix);
                float4 tc = gRT0.Load(int3(tp, 0));
                float4 tnd = gRT1.Load(int3(tp, 0));
                if (tc.a > 0.5 && tnd.w > 0.0)
                {
                    acc += tc.rgb;
                    cnt += 1.0;
                }
            }
            if (cnt > 0.5) nearAlbedo = acc / cnt;
        }
        inkRgb = clamp(nearAlbedo * float3(0.36, 0.27, 0.30) + float3(0.04, 0.025, 0.035), 0.04, 0.42);
    }
    o.outInk = float4(inkRgb, saturate(rawInk) * max(maskCenter, outerEdge));
    o.outMask = (maskCenter > 0.5) ? float4(1.0, 1.0, 1.0, 1.0) : float4(0.0, 0.0, 0.0, 0.0);

    /* Tonal Fill / Screentone / Webtoon Color */
    float3 toneRgb = float3(1.0, 1.0, 1.0);
    float toneAlpha = 0.0;

    if (maskCenter > 0.5 && !isHull)
    {
        /* Wave 26B: Optional 8-tap Horizon Screen-Space Ambient Occlusion (GTAO-style, guarded!) */
        float aoFactor = 1.0;
        if (gV4StudioParams.x > 0.5)
        {
            float3 nCenter = normalize(nd0.xyz + float3(0.0, 0.0, 1e-4));
            float occ = 0.0;
            float ssaaAo = max(1.0, gBackdropParams.w);
            [unroll]
            for (int r = 0; r < 2; ++r)
            {
                float radPx = ((r == 0) ? 2.5 : 6.0) * ssaaAo;
                [unroll]
                for (int k = 0; k < 4; ++k)
                {
                    int idx = (r == 0) ? (k * 2) : (k * 2 + 1);
                    int2 sp = clamp(pix + (int2)round((float2)kOffsets[idx] * radPx), int2(0, 0), maxPix);
                    float4 s0 = gRT0.Load(int3(sp, 0));
                    if (s0.a < 0.5) continue;
                    float4 snd = gRT1.Load(int3(sp, 0));
                    float sd = abs(snd.w);
                    float dz = centerDepth - sd;
                    float nDiffAo = 1.0 - saturate(dot(nCenter, normalize(snd.xyz + float3(0.0, 0.0, 1e-4))));
                    if (dz > 0.008 && dz < 0.28)
                    {
                        occ += saturate(dz * 8.0) * (0.45 + 0.55 * nDiffAo);
                    }
                }
            }
            aoFactor = clamp(1.0 - (occ * 0.14), 0.56, 1.0);
        }

        /* Wave 35: Anime NPR v5.0 — Screen-Space Hair-Shadow on Face + Depth-Offset Rim Light */
        float v5HairShadow = 0.0;
        float v5DepthRim = 0.0;
        if (gV4StudioParams.z > 0.5)
        {
            float ssaa = max(1.0, gBackdropParams.w);
            if (faceSuppress > 0.15 && faceSuppress < 0.55)
            {
                /* pix.y = 0 is TOP of screen, so stepping UP toward overhead light is -gV4LightDir.y */
                float2 l2d = normalize(float2(gV4LightDir.x, -gV4LightDir.y) + float2(1.0e-4, -1.0e-4));
                [unroll]
                for (int ht = 0; ht < 3; ++ht)
                {
                    float tapDist = ((ht == 0) ? 3.5 : ((ht == 1) ? 7.0 : 11.0)) * ssaa;
                    int2 hsp = clamp(pix + (int2)round(l2d * tapDist), int2(0, 0), maxPix);
                    float4 hs0 = gRT0.Load(int3(hsp, 0));
                    float4 hsnd = gRT1.Load(int3(hsp, 0));
                    float4 hsm = gRT2.Load(int3(hsp, 0));
                    if (hs0.a > 0.5 && abs(hsnd.w) + 0.0015 < centerDepth && hsm.z > 0.75)
                    {
                        v5HairShadow = max(v5HairShadow, (ht == 0) ? 1.0 : ((ht == 1) ? 0.78 : 0.48));
                    }
                }
            }
            float2 rimDir2D = normalize(float2(nd0.x, -nd0.y) + float2(1.0e-4, 0.0));
            int2 rsp = clamp(pix + (int2)round(rimDir2D * (3.2 * ssaa)), int2(0, 0), maxPix);
            float4 rs0 = gRT0.Load(int3(rsp, 0));
            float4 rsnd = gRT1.Load(int3(rsp, 0));
            if (rs0.a < 0.5 || (abs(rsnd.w) - centerDepth) > 0.025)
            {
                v5DepthRim = saturate(dot(normalize(nd0.xyz + float3(0.0, 0.0, 1.0e-4)), normalize(gV4LightDir.xyz)) * 0.55 + 0.55);
            }
        }

        float bands = max(2.0, floor(gToneParams.y + 0.5));
        float fog = saturate(centerDepth * 2.2 * gExtraParams.y);
        float baseLum = saturate(lerp(cLum * aoFactor, 1.0, fog * 0.55));
        if (v5HairShadow > 0.01) baseLum *= lerp(1.0, 0.82, v5HairShadow);
        float qLum = floor(baseLum * bands + 0.35) / bands;
        qLum = saturate(lerp(qLum, baseLum, 0.25));

        if (gToneParams.x > 1.5)
        {
            /* Mode 2: WebtoonColor (+ lilToon cool shadow hue shift when Studio AO is enabled) */
            float3 colBase = c0.rgb;
            if (gV4StudioParams.x > 0.5)
            {
                float3 coolShadow = colBase * float3(0.84, 0.88, 1.04) * aoFactor;
                float litMix = smoothstep(0.32, 0.72, cLum * aoFactor);
                colBase = lerp(coolShadow, colBase * lerp(0.82, 1.04, aoFactor), litMix);
            }
            if (v5HairShadow > 0.01)
            {
                colBase = lerp(colBase, colBase * float3(0.84, 0.80, 0.90), 0.58 * v5HairShadow);
            }
            toneRgb = lerp(colBase, float3(1.0, 1.0, 1.0), fog * 0.35);
            if (v5DepthRim > 0.05)
            {
                toneRgb = lerp(toneRgb, float3(1.0, 0.97, 0.92), v5DepthRim * 0.62);
            }
            toneAlpha = 1.0;
        }
        else if (gToneParams.x > 0.5)
        {
            /* Mode 1: Greyscale Manga */
            float gVal = clamp(0.12 + qLum * 0.88, 0.08, 1.0);
            if (v5DepthRim > 0.05) gVal = lerp(gVal, 1.0, v5DepthRim * 0.55);
            toneRgb = float3(gVal, gVal, gVal);
            toneAlpha = 1.0;
        }
        else
        {
            /* Mode 0: MangaScreentone — calibrated lit paper-white highlights + pure #000 halftone dots */
            float2 screenPx = input.pos.xy;
            float pitch = max(3.0, gToneParams.w);
            float rad = radians(gExtraParams.x);
            float2 rp = rot2(screenPx, rad);
            float2 cell = frac(rp / pitch) - 0.5;
            float distToDot = length(cell);

            float litWhiteCutoff = (faceSuppress < 0.5) ? 0.60 : 0.72;
            float darkness = saturate((litWhiteCutoff - qLum) * gToneParams.z * 1.65);
            float paperVal = 1.0;

            float betaCut = clamp(gBackdropParams.y, 0.08, 0.42);
            if (v5DepthRim > 0.35 && o.outInk.a < 0.5)
            {
                /* Crisp manga white rim knockout separating silhouette from dark tones */
                paperVal = 1.0;
            }
            else if (qLum < betaCut)
            {
                /* Solid Kuro / Beta-Nuri dramatic manga blacks */
                paperVal = 0.0;
            }
            else if (qLum < litWhiteCutoff && darkness > 0.05)
            {
                float dotRadius = sqrt(saturate(darkness)) * 0.48;
                float isDot = 1.0 - smoothstep(dotRadius - 0.07, dotRadius + 0.07, distToDot);
                paperVal = lerp(1.0, 0.0, isDot);

                /* Shadow Crosshatch (Kake-Ami: 2-layer legacy, 3-layer deep shadow on SSAA/Seinen) */
                if (qLum < 0.40 && gExtraParams.z > 0.05)
                {
                    float2 hp1 = rot2(screenPx, radians(45.0));
                    float2 hp2 = rot2(screenPx, radians(-45.0));
                    float h1 = 1.0 - smoothstep(0.08, 0.22, abs(frac(hp1.x / (pitch * 0.9)) - 0.5));
                    float h2 = 1.0 - smoothstep(0.08, 0.22, abs(frac(hp2.x / (pitch * 0.9)) - 0.5));
                    float hatch = saturate((h1 + h2 * 0.7) * gExtraParams.z * 0.65);
                    if ((gBackdropParams.w > 1.05 || betaCut > 0.145) && qLum < 0.28)
                    {
                        float2 hp3 = rot2(screenPx, radians(12.0));
                        float h3 = 1.0 - smoothstep(0.07, 0.19, abs(frac(hp3.x / (pitch * 0.78)) - 0.5));
                        hatch = saturate(hatch + h3 * gExtraParams.z * 0.55);
                    }
                    paperVal = min(paperVal, lerp(1.0, 0.0, hatch));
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
)hlsl";

const char *kPostLtHlslPart2 = R"hlsl(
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

    /* Keep character/prop ink pure in outInk; write speedlines + weather FX strictly to outEffect */
    float weatherAlpha = 0.0;
    int wMode = (int)(gBackdropParams.z + 0.5);
    if (wMode > 0 && gExtraParams.w <= 0.5)
    {
        float2 aspectUv = float2(uv.x * (gTexSize.x * gTexSize.w), uv.y);
        if (wMode == 1)
        {
            /* 1: MangaRain — crisp multi-layer diagonal rain streaks (-16 deg) */
            float2 rp1 = rot2(aspectUv, radians(-16.0));
            float col1 = floor(rp1.x * 58.0);
            float h1 = frac(sin(col1 * 127.1 + 31.7) * 43758.5453);
            float line1 = 1.0 - smoothstep(0.04, 0.11, abs(frac(rp1.x * 58.0) - 0.5));
            float seg1 = step(0.42, frac(rp1.y * 4.2 + h1 * 7.3));
            float2 rp2 = rot2(aspectUv, radians(-16.0));
            float col2 = floor(rp2.x * 96.0);
            float h2 = frac(sin(col2 * 269.5 + 18.3) * 43758.5453);
            float line2 = 1.0 - smoothstep(0.03, 0.09, abs(frac(rp2.x * 96.0) - 0.5));
            float seg2 = step(0.56, frac(rp2.y * 6.5 + h2 * 5.1));
            float rainMask = (maskCenter < 0.5) ? 0.90 : 0.42;
            weatherAlpha = saturate(max(line1 * seg1 * 0.82, line2 * seg2 * 0.52) * rainMask);
        }
        else if (wMode == 2)
        {
            /* 2: SakuraPetals — angled floating manga petals */
            float2 cellId = floor(aspectUv * 9.0);
            float2 cellF = frac(aspectUv * 9.0) - 0.5;
            float hh = frac(sin(dot(cellId, float2(127.1, 311.7))) * 43758.5453);
            float2 off = float2(frac(hh * 13.7) - 0.5, frac(hh * 29.3) - 0.5) * 0.55;
            float2 d = rot2(cellF - off, hh * 6.28);
            float petal = (1.0 - smoothstep(0.09, 0.13, length(d * float2(1.0, 2.0)))) * step(0.52, hh);
            weatherAlpha = saturate(petal * ((maskCenter < 0.5) ? 0.85 : 0.35));
        }
        else if (wMode == 3)
        {
            /* 3: EmbersSparks — crisp rising action embers */
            float2 cellId = floor(aspectUv * 18.0);
            float2 cellF = frac(aspectUv * 18.0) - 0.5;
            float hh = frac(sin(dot(cellId, float2(41.7, 289.5))) * 43758.5453);
            float2 off = float2(frac(hh * 17.3) - 0.5, frac(hh * 7.9) - 0.5) * 0.6;
            float2 d = rot2(cellF - off, 0.35);
            float spark = (1.0 - smoothstep(0.03, 0.08, length(d * float2(2.6, 0.8)))) * step(0.68, hh);
            weatherAlpha = saturate(spark * 0.85);
        }
        else if (wMode == 4)
        {
            /* 4: NoirBlinds — iconic diagonal Venetian-blind light/shadow bars */
            float2 bp = rot2(aspectUv, radians(22.0));
            float bar = smoothstep(0.45, 0.55, frac(bp.y * 9.5));
            weatherAlpha = (maskCenter < 0.5) ? (bar * 0.36) : 0.0;
        }
    }
    o.outEffect = float4(inkRgb, saturate(max(speedAlpha, weatherAlpha)));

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

    float bgToneAlpha = (maskCenter < 0.5 && !isHull && bdMode > 0 && gExtraParams.w <= 0.5) ? 1.0 : 0.0;
    o.outTone = float4((maskCenter > 0.5 && !isHull) ? toneRgb : backdropRgb,
                       (maskCenter > 0.5 && !isHull) ? toneAlpha : bgToneAlpha);
    float3 paperBg = (maskCenter < 0.5 && !isHull) ? backdropRgb : float3(1.0, 1.0, 1.0);
    float3 comp = lerp(paperBg, toneRgb, toneAlpha);
    comp = lerp(comp, inkRgb, o.outEffect.a);
    comp = lerp(comp, inkRgb, o.outInk.a);
    o.outComp = float4(comp, 1.0);
    return o;
}

/* Wave 39/v6.1: Single-pass HLSL FXAA 3.11 with true bilinear SampleLevel filtering */
float FxaaLuma(float3 rgb) { return dot(rgb, float3(0.299, 0.587, 0.114)); }

float4 PS_Fxaa(VS_QUAD_OUT input) : SV_TARGET0
{
    float2 invSize = gTexSize.zw;
    float2 uv = input.uv;
    float4 cM = gRT0.SampleLevel(gSampLinearClamp, uv, 0);
    float3 rgbNW = gRT0.SampleLevel(gSampLinearClamp, uv + float2(-1.0, -1.0) * invSize, 0).rgb;
    float3 rgbNE = gRT0.SampleLevel(gSampLinearClamp, uv + float2( 1.0, -1.0) * invSize, 0).rgb;
    float3 rgbSW = gRT0.SampleLevel(gSampLinearClamp, uv + float2(-1.0,  1.0) * invSize, 0).rgb;
    float3 rgbSE = gRT0.SampleLevel(gSampLinearClamp, uv + float2( 1.0,  1.0) * invSize, 0).rgb;
    float lM = FxaaLuma(cM.rgb);
    float lNW = FxaaLuma(rgbNW), lNE = FxaaLuma(rgbNE), lSW = FxaaLuma(rgbSW), lSE = FxaaLuma(rgbSE);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if ((lMax - lMin) < max(0.0312, lMax * 0.125)) return cM;

    float2 dir;
    dir.x = -((lNW + lNE) - (lSW + lSE));
    dir.y =  ((lNW + lSW) - (lNE + lSE));
    float dirReduce = max((lNW + lNE + lSW + lSE) * 0.03125, 1.0 / 128.0);
    float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, float2(-6.0, -6.0), float2(6.0, 6.0));

    float3 rgbA = 0.5 * (
        gRT0.SampleLevel(gSampLinearClamp, uv + dir * (-1.0 / 6.0) * invSize, 0).rgb +
        gRT0.SampleLevel(gSampLinearClamp, uv + dir * ( 1.0 / 6.0) * invSize, 0).rgb);
    float3 rgbB = rgbA * 0.5 + 0.25 * (
        gRT0.SampleLevel(gSampLinearClamp, uv + dir * -0.5 * invSize, 0).rgb +
        gRT0.SampleLevel(gSampLinearClamp, uv + dir *  0.5 * invSize, 0).rgb);
    float lB = FxaaLuma(rgbB);
    return float4((lB < lMin || lB > lMax) ? rgbA : rgbB, cM.a);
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
    ComPtr<ID3D11PixelShader> psFxaa;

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
    ComPtr<ID3D11SamplerState> sampLinearClamp;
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

    ComPtr<ID3D11Texture2D> outInkTex, outToneTex, outMaskTex, outCompTex, outEffectTex, outFxaaTex;
    ComPtr<ID3D11RenderTargetView> outInkRtv, outToneRtv, outMaskRtv, outCompRtv, outEffectRtv, outFxaaRtv;
    ComPtr<ID3D11ShaderResourceView> outCompSrv;
    ComPtr<ID3D11Texture2D> stagingTex;
    ComPtr<ID3D11Texture2D> rt1StageTex;

    /* GPU LRU Model Cache (up to 8 VRM models by contentSha256) */
    std::deque<QString> lruKeys;
    QHash<QString, GpuModelCacheEntry> gpuModels;

    /* Cached morphed vertex buffers keyed by modelSha|mesh|prim|quantizedWeights.
       Wrap ComPtr in a struct so Qt QHash never triggers ComPtr::operator&() (ReleaseAndGetAddressOf). */
    struct CachedMorphVb
    {
        ComPtr<ID3D11Buffer> vb;
    };
    std::deque<QString> morphLru;
    QHash<QString, CachedMorphVb> morphVbCache;
    quint64 morphCacheHits = 0;
    quint64 morphCacheMisses = 0;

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
    ComPtr<ID3DBlob> vsQuadBlob, psLtBlob, psFxaaBlob;

    const std::string meshShaderSrc = std::string(kMeshShaderHlslPart1) + kMeshShaderHlslPart2;
    if (!compileShader(meshShaderSrc.c_str(), "VS_Shadow", "vs_5_0", &vsShadowBlob, errOut)) return false;
    if (!compileShader(meshShaderSrc.c_str(), "PS_Shadow", "ps_5_0", &psShadowBlob, errOut)) return false;
    if (!compileShader(meshShaderSrc.c_str(), "VS_Main", "vs_5_0", &vsMainBlob, errOut)) return false;
    if (!compileShader(meshShaderSrc.c_str(), "VS_Hull", "vs_5_0", &vsHullBlob, errOut)) return false;
    if (!compileShader(meshShaderSrc.c_str(), "PS_GBuffer", "ps_5_0", &psGBufBlob, errOut)) return false;
    if (!compileShader(meshShaderSrc.c_str(), "PS_Blend", "ps_5_0", &psBlendBlob, errOut)) return false;
    if (!compileShader(meshShaderSrc.c_str(), "PS_Hull", "ps_5_0", &psHullBlob, errOut)) return false;
    const std::string postLtSrc = std::string(kPostLtHlslPart1) + kPostLtHlslPart1b + kPostLtHlslPart2;
    if (!compileShader(postLtSrc.c_str(), "VS_Quad", "vs_5_0", &vsQuadBlob, errOut)) return false;
    if (!compileShader(postLtSrc.c_str(), "PS_LtComposite", "ps_5_0", &psLtBlob, errOut)) return false;
    if (!compileShader(postLtSrc.c_str(), "PS_Fxaa", "ps_5_0", &psFxaaBlob, errOut)) return false;

    if (FAILED(dev->CreateVertexShader(vsShadowBlob->GetBufferPointer(), vsShadowBlob->GetBufferSize(), nullptr, &vsShadow))) return false;
    if (FAILED(dev->CreatePixelShader(psShadowBlob->GetBufferPointer(), psShadowBlob->GetBufferSize(), nullptr, &psShadow))) return false;
    if (FAILED(dev->CreateVertexShader(vsMainBlob->GetBufferPointer(), vsMainBlob->GetBufferSize(), nullptr, &vsMain))) return false;
    if (FAILED(dev->CreateVertexShader(vsHullBlob->GetBufferPointer(), vsHullBlob->GetBufferSize(), nullptr, &vsHull))) return false;
    if (FAILED(dev->CreatePixelShader(psGBufBlob->GetBufferPointer(), psGBufBlob->GetBufferSize(), nullptr, &psGBuffer))) return false;
    if (FAILED(dev->CreatePixelShader(psBlendBlob->GetBufferPointer(), psBlendBlob->GetBufferSize(), nullptr, &psBlend))) return false;
    if (FAILED(dev->CreatePixelShader(psHullBlob->GetBufferPointer(), psHullBlob->GetBufferSize(), nullptr, &psHull))) return false;
    if (FAILED(dev->CreateVertexShader(vsQuadBlob->GetBufferPointer(), vsQuadBlob->GetBufferSize(), nullptr, &vsQuad))) return false;
    if (FAILED(dev->CreatePixelShader(psLtBlob->GetBufferPointer(), psLtBlob->GetBufferSize(), nullptr, &psLtComposite))) return false;
    if (FAILED(dev->CreatePixelShader(psFxaaBlob->GetBufferPointer(), psFxaaBlob->GetBufferSize(), nullptr, &psFxaa))) return false;

    const D3D11_INPUT_ELEMENT_DESC layoutDesc[] = {
        {"POSITION",     0, DXGI_FORMAT_R32G32B32_FLOAT,    0, static_cast<UINT>(offsetof(VrmVertex, pos)),          D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL",       0, DXGI_FORMAT_R32G32B32_FLOAT,    0, static_cast<UINT>(offsetof(VrmVertex, normal)),       D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     0, DXGI_FORMAT_R32G32_FLOAT,       0, static_cast<UINT>(offsetof(VrmVertex, uv)),           D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDINDICES", 0, DXGI_FORMAT_R16G16B16A16_UINT,  0, static_cast<UINT>(offsetof(VrmVertex, joints)),       D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDWEIGHT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(VrmVertex, weights)),      D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     1, DXGI_FORMAT_R32_UINT,           0, static_cast<UINT>(offsetof(VrmVertex, materialId)),   D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     2, DXGI_FORMAT_R32G32B32_FLOAT,    0, static_cast<UINT>(offsetof(VrmVertex, smoothNormal)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     3, DXGI_FORMAT_R32_FLOAT,          0, static_cast<UINT>(offsetof(VrmVertex, vertexAo)),     D3D11_INPUT_PER_VERTEX_DATA, 0}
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
    if (FAILED(dev->CreateSamplerState(&sd, &sampLinear))) {
        errOut = QStringLiteral("Failed to create linear sampler state.");
        return false;
    }

    sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    if (FAILED(dev->CreateSamplerState(&sd, &sampLinearClamp))) {
        errOut = QStringLiteral("Failed to create linear clamp sampler state.");
        return false;
    }

    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    if (FAILED(dev->CreateSamplerState(&sd, &sampPoint))) {
        errOut = QStringLiteral("Failed to create point sampler state.");
        return false;
    }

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
            const float cheekSoft = -0.06f * std::sin(v * 3.14159265f);
            for (int x = 0; x < kSdfDim; ++x) {
                const float u = static_cast<float>(x) / static_cast<float>(kSdfDim - 1);
                const float duNose = (u - 0.50f);
                const float noseBump = 0.08f * std::exp(-(duNose * duNose) / 0.010f)
                    * std::exp(-(dyNose * dyNose) / 0.045f);
                const float centerEnv = 1.0f - std::abs(2.0f * u - 1.0f);
                const float raw = u + cheekSoft * centerEnv + noseBump;
                const float cl = std::clamp(raw, 0.04f, 0.96f);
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
    if (FAILED(dev->CreateDepthStencilView(shadowTex.Get(), &dsvd, &shadowDsv))) {
        errOut = QStringLiteral("Failed to create shadow map DSV.");
        return false;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC srvd = {};
    srvd.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    srvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvd.Texture2D.MipLevels = 1;
    if (FAILED(dev->CreateShaderResourceView(shadowTex.Get(), &srvd, &shadowSrv))) {
        errOut = QStringLiteral("Failed to create shadow map SRV.");
        return false;
    }

    return true;
}

bool LtMangaRenderer::Impl::ensureRenderTargets(int width, int height, QString &errOut)
{
    if (targetWidth == width && targetHeight == height && rt0Rtv && outInkRtv) {
        return true;
    }
    targetWidth = 0;
    targetHeight = 0;
    rt1StageTex.Reset();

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
        || !makeRt(DXGI_FORMAT_R8G8B8A8_UNORM, outCompTex, outCompRtv, &outCompSrv)
        || !makeRt(DXGI_FORMAT_R8G8B8A8_UNORM, outFxaaTex, outFxaaRtv, nullptr)
        || !makeRt(DXGI_FORMAT_R8G8B8A8_UNORM, outEffectTex, outEffectRtv, nullptr)) {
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
    QString key = model.contentSha256.isEmpty() ? model.sourcePath : model.contentSha256;
    if (key.isEmpty()) {
        key = QStringLiteral("__ptr_%1").arg(reinterpret_cast<quintptr>(&model), 0, 16);
    }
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
                QVector3D sumPos(0.0f, 0.0f, 0.0f);
                for (const VrmVertex &v : prim.vertices) {
                    sumPos += QVector3D(v.pos[0], v.pos[1], v.pos[2]);
                }
                gpuPrim.localCentroid = sumPos / static_cast<float>(prim.vertices.size());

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
    if (img.isNull()) {
        dc->Unmap(stagingTex.Get(), 0);
        return {};
    }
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
    m_impl = std::make_unique<Impl>();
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
    const QString prefix = contentSha256 + QLatin1Char('|');
    for (auto mit = m_impl->morphLru.begin(); mit != m_impl->morphLru.end();) {
        if (mit->startsWith(prefix)) {
            m_impl->morphVbCache.remove(*mit);
            mit = m_impl->morphLru.erase(mit);
        } else {
            ++mit;
        }
    }
}

void LtMangaRenderer::clearGpuCache()
{
    m_impl->gpuModels.clear();
    m_impl->lruKeys.clear();
    m_impl->morphVbCache.clear();
    m_impl->morphLru.clear();
}

quint64 LtMangaRenderer::morphVbCacheHits() const
{
    return m_impl->morphCacheHits;
}

quint64 LtMangaRenderer::morphVbCacheMisses() const
{
    return m_impl->morphCacheMisses;
}

bool LtMangaRenderer::renderGpuPasses(
    const std::vector<PosedCharacterInstance> &characters,
    const Camera3DParams &camera,
    const LtRenderParams &params,
    int width,
    int height,
    QString &errOut,
    SpringSimulationCache *springCache)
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
    const float hullLineThickness = params.ssaa2x ? (params.lineThickness / 1.65f) : params.lineThickness;
    frameData.outlineParams[0] = params.invertOutline ? std::clamp(hullLineThickness * 0.0014f, 0.0004f, 0.0065f) : 0.0f;
    frameData.outlineParams[1] = cam.nearPlane;
    frameData.outlineParams[2] = cam.farPlane;
    frameData.outlineParams[3] = params.showClayPreview ? 1.0f : 0.0f;
    frameData.animeStyleParams[0] = std::clamp(params.foreshorteningStrength, 0.0f, 1.0f);
    frameData.animeStyleParams[1] = params.enableFaceSdf ? 1.0f : 0.0f;
    frameData.animeStyleParams[2] = params.enableHairAngelRing ? 1.0f : 0.0f;
    frameData.animeStyleParams[3] = params.enableAnimeNprV5 ? 1.0f : 0.0f;
    dc->UpdateSubresource(m_impl->cbFrame.Get(), 0, nullptr, &frameData, 0, 0);

    /* Evaluate characters & ensure GPU cache buffers */
    struct PreparedChar
    {
        EvaluatedCharacter eval;
        const GpuModelCacheEntry *gpu = nullptr;
        CharacterLookOverrides look;
        float charCenterViewZ = 1.45f;
        int instanceIndex = 0;
    };
    std::vector<PreparedChar> prepared;
    prepared.reserve(characters.size());
    int nextInstanceIdx = 1;
    for (const PosedCharacterInstance &ch : characters) {
        if (!ch.model || !ch.model->valid) {
            continue;
        }
        PreparedChar pc;
        pc.eval = PoseEngine::evaluateCharacter(ch, springCache);
        pc.gpu = m_impl->getOrUploadModel(*ch.model);
        pc.look = ch.lookOverrides;
        pc.instanceIndex = nextInstanceIdx++;
        if (pc.gpu) {
            const QVector3D viewHead = cam.view.map(pc.eval.headWorldPos);
            pc.charCenterViewZ = std::max(0.5f, -viewHead.z());
            prepared.push_back(std::move(pc));
        }
    }

    auto bindBonesForDraw = [&](const PreparedChar &pc, int skinIndex) {
        if (skinIndex < 0 || static_cast<size_t>(skinIndex) >= pc.eval.skinJointMatrices.size()) {
            return;
        }
        const auto &mats = pc.eval.skinJointMatrices[static_cast<size_t>(skinIndex)];
        const size_t cnt = std::min<size_t>(mats.size(), kMaxGpuBones);
        if (cnt == 0) {
            return;
        }
        for (size_t j = 0; j < cnt; ++j) {
            copyMatrixColMajor(mats[j], m_impl->stagingBones[j].m);
        }
        D3D11_MAPPED_SUBRESOURCE mapped = {};
        if (SUCCEEDED(dc->Map(m_impl->bonesBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            std::memcpy(mapped.pData, m_impl->stagingBones.data(), cnt * sizeof(GpuBoneMatrix));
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

        /* Apply morph deltas using LRU-cached vertex buffers */
        ComPtr<ID3D11Buffer> morphedVb;
        QString morphKey;
        bool hasActiveMorph = false;
        if (!pc.eval.activeMorphWeights.isEmpty() && !cpuPrim.morphTargets.empty()) {
            for (size_t t = 0; t < cpuPrim.morphTargets.size(); ++t) {
                const quint64 k = (static_cast<quint64>(static_cast<quint32>(drawItem.meshIndex)) << 32)
                    | static_cast<quint64>(static_cast<quint32>(t));
                const float w = pc.eval.activeMorphWeights.value(k, 0.0f);
                if (w > 0.001f) {
                    if (!hasActiveMorph) {
                        hasActiveMorph = true;
                        morphKey = pc.gpu->sha256 + QLatin1Char('|') + QString::number(drawItem.meshIndex)
                            + QLatin1Char('|') + QString::number(primIndex);
                    }
                    morphKey += QLatin1Char('|') + QString::number(t) + QLatin1Char(':') + QString::number(qRound(w * 1000.0f));
                }
            }
        }
        if (hasActiveMorph) {
            if (m_impl->morphVbCache.contains(morphKey)) {
                morphedVb = m_impl->morphVbCache.value(morphKey).vb;
                ++m_impl->morphCacheHits;
                auto mit = std::find(m_impl->morphLru.begin(), m_impl->morphLru.end(), morphKey);
                if (mit != m_impl->morphLru.end()) m_impl->morphLru.erase(mit);
                m_impl->morphLru.push_back(morphKey);
            } else {
                ++m_impl->morphCacheMisses;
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
                if (SUCCEEDED(dev->CreateBuffer(&vbd, &initData, &morphedVb)) && morphedVb) {
                    while (m_impl->morphLru.size() >= kMaxCachedMorphVbs) {
                        const QString evict = m_impl->morphLru.front();
                        m_impl->morphLru.pop_front();
                        m_impl->morphVbCache.remove(evict);
                    }
                    m_impl->morphVbCache.insert(morphKey, Impl::CachedMorphVb{morphedVb});
                    m_impl->morphLru.push_back(morphKey);
                }
            }
        }

        CbDrawData drawData = {};
        copyMatrixColMajor(drawItem.nodeWorld, drawData.nodeWorld);
        std::memcpy(drawData.baseColor, mat.baseColor, sizeof(drawData.baseColor));
        std::memcpy(drawData.shadeColor, mat.shadeColor, sizeof(drawData.shadeColor));
        if (pc.look.enabled) {
            const float *tint = nullptr;
            if (mat.role == VrmMaterialRole::Hair) tint = pc.look.hairTint;
            else if (mat.role == VrmMaterialRole::BodyCloth) tint = pc.look.clothTint;
            else if (mat.role == VrmMaterialRole::FaceSkin || mat.role == VrmMaterialRole::BodySkin) tint = pc.look.skinTint;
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
        drawData.instanceInfo[0] = encodeMatId(pc.instanceIndex);
        drawData.instanceInfo[1] = std::clamp(mat.outlineWidthFactor, 0.0f, 4.0f);
        drawData.instanceInfo[2] = params.enableDualQuatSkinning ? 1.0f : 0.0f;
        drawData.instanceInfo[3] = 0.0f;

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

    /* ==================== PASS 1.5: Depth-Sorted Transparent BLEND Materials onto RT0 ==================== */
    ID3D11RenderTargetView *blendRtv = m_impl->rt0Rtv.Get();
    dc->OMSetRenderTargets(1, &blendRtv, m_impl->depthDsv.Get());
    dc->OMSetDepthStencilState(m_impl->dsBlendReadOnly.Get(), 0);
    dc->OMSetBlendState(m_impl->bsAlphaBlend.Get(), nullptr, 0xFFFFFFFF);
    dc->VSSetShader(m_impl->vsMain.Get(), nullptr, 0);
    dc->PSSetShader(m_impl->psBlend.Get(), nullptr, 0);

    struct BlendDrawOrderItem
    {
        size_t pcIdx = 0;
        size_t drawIdx = 0;
        int primIdx = 0;
        bool doubleSided = true;
        float viewZ = 0.0f;
    };
    std::vector<BlendDrawOrderItem> blendItems;
    for (size_t pcIdx = 0; pcIdx < prepared.size(); ++pcIdx) {
        const PreparedChar &pc = prepared[pcIdx];
        for (size_t dIdx = 0; dIdx < pc.eval.draws.size(); ++dIdx) {
            const EvaluatedMeshDraw &d = pc.eval.draws[dIdx];
            const auto &mesh = pc.eval.model->meshes[static_cast<size_t>(d.meshIndex)];
            const auto &gpuMesh = pc.gpu->meshes[static_cast<size_t>(d.meshIndex)];
            for (size_t p = 0; p < mesh.primitives.size(); ++p) {
                const int matIdx = mesh.primitives[p].materialIndex;
                VrmMaterial mat;
                if (matIdx >= 0 && static_cast<size_t>(matIdx) < pc.eval.model->materials.size()) {
                    mat = pc.eval.model->materials[static_cast<size_t>(matIdx)];
                }
                if (mat.alphaMode != VrmAlphaMode::Blend) continue;
                const QVector3D worldC = d.nodeWorld.map(gpuMesh.primitives[p].localCentroid);
                const QVector3D viewC = cam.view.map(worldC);
                blendItems.push_back({pcIdx, dIdx, static_cast<int>(p), mat.doubleSided, viewC.z()});
            }
        }
    }
    /* Right-handed view space: more negative viewZ is farther from camera -> draw farthest first */
    std::stable_sort(blendItems.begin(), blendItems.end(),
        [](const BlendDrawOrderItem &a, const BlendDrawOrderItem &b) { return a.viewZ < b.viewZ; });

    size_t lastBlendPc = static_cast<size_t>(-1);
    int lastBlendSkin = -999;
    for (const BlendDrawOrderItem &bi : blendItems) {
        const PreparedChar &pc = prepared[bi.pcIdx];
        const EvaluatedMeshDraw &d = pc.eval.draws[bi.drawIdx];
        if (bi.pcIdx != lastBlendPc || d.skinIndex != lastBlendSkin) {
            bindBonesForDraw(pc, d.skinIndex);
            lastBlendPc = bi.pcIdx;
            lastBlendSkin = d.skinIndex;
        }
        dc->RSSetState(bi.doubleSided ? m_impl->rsCullNone.Get() : m_impl->rsCullBack.Get());
        drawPrimitive(pc, d, bi.primIdx, true);
    }

    /* ==================== PASS 2: Fullscreen Export-DPI LT Compositor ==================== */
    dc->OMSetRenderTargets(0, nullptr, nullptr);
    const float clearBlackTrans[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const float clearWhiteTrans[4] = {1.0f, 1.0f, 1.0f, 0.0f};
    dc->ClearRenderTargetView(m_impl->outInkRtv.Get(), clearBlackTrans);
    dc->ClearRenderTargetView(m_impl->outToneRtv.Get(), clearWhiteTrans);
    dc->ClearRenderTargetView(m_impl->outMaskRtv.Get(), clearBlackTrans);
    dc->ClearRenderTargetView(m_impl->outCompRtv.Get(), clearWhiteTrans);
    dc->ClearRenderTargetView(m_impl->outEffectRtv.Get(), clearBlackTrans);

    ID3D11RenderTargetView *postRtvs[] = {
        m_impl->outInkRtv.Get(),
        m_impl->outToneRtv.Get(),
        m_impl->outMaskRtv.Get(),
        m_impl->outCompRtv.Get(),
        m_impl->outEffectRtv.Get()
    };
    dc->OMSetRenderTargets(5, postRtvs, nullptr);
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
        QVector3D focusPos = prepared[0].eval.headWorldPos;
        const QString focusBone = NormalizedBoneRig::canonicalBoneName(params.speedlinesFocusBone);
        if (!focusBone.isEmpty() && focusBone != QLatin1String("head") && prepared[0].eval.model) {
            const int nodeIdx = prepared[0].eval.model->humanoid.boneNameToNodeIndex.value(focusBone, -1);
            if (nodeIdx >= 0 && static_cast<size_t>(nodeIdx) < prepared[0].eval.nodeWorldMatrices.size()) {
                focusPos = prepared[0].eval.nodeWorldMatrices[static_cast<size_t>(nodeIdx)].column(3).toVector3D();
            }
        }
        const QVector4D clipFocus = cam.viewProj.map(QVector4D(focusPos, 1.0f));
        if (std::abs(clipFocus.w()) > 1e-4f) {
            vanishU = std::clamp((clipFocus.x() / clipFocus.w()) * 0.5f + 0.5f, 0.12f, 0.88f);
            vanishV = std::clamp(0.5f - (clipFocus.y() / clipFocus.w()) * 0.5f, 0.12f, 0.88f);
        }
    }
    postData.speedlineParams[0] = static_cast<float>(std::clamp(params.speedlinesMode, 0, 3));
    postData.speedlineParams[1] = std::clamp(params.speedlinesStrength, 0.0f, 1.0f);
    postData.speedlineParams[2] = vanishU;
    postData.speedlineParams[3] = vanishV;
    postData.backdropParams[0] = static_cast<float>(std::clamp(params.backdropMode, 0, 4));
    postData.backdropParams[1] = std::clamp(params.betaNuriThreshold, 0.08f, 0.42f);
    postData.backdropParams[2] = static_cast<float>(std::clamp(params.weatherMode, 0, 4));
    postData.backdropParams[3] = params.ssaa2x ? 2.0f : 1.0f;
    postData.v4StudioParams[0] = params.enableStudioAo ? 1.0f : 0.0f;
    postData.v4StudioParams[1] = std::clamp(params.inkWeightModulation, 0.0f, 1.0f);
    postData.v4StudioParams[2] = params.enableAnimeNprV5 ? 1.0f : 0.0f;
    {
        /* Upload view-space light direction so PS_LtComposite matches view-space RT1 normals & screen space */
        const QVector3D vLight = cam.view.mapVector(lightDir).normalized();
        postData.v4LightDir[0] = vLight.x();
        postData.v4LightDir[1] = vLight.y();
        postData.v4LightDir[2] = vLight.z();
    }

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

    /* Wave 39: Optional single-pass HLSL FXAA 3.11 for Webtoon Color under NPR v5/v6 (leaves Mode 0 razor-sharp!) */
    if (params.enableAnimeNprV5 && params.styleMode == LtStyleMode::WebtoonColor && !params.bluePencilDraft && m_impl->psFxaa && m_impl->outCompSrv && m_impl->outFxaaRtv) {
        ID3D11RenderTargetView *fxRtv = m_impl->outFxaaRtv.Get();
        dc->OMSetRenderTargets(1, &fxRtv, nullptr);
        ID3D11SamplerState *fxSamp = m_impl->sampLinearClamp.Get();
        dc->PSSetSamplers(1, 1, &fxSamp);
        ID3D11ShaderResourceView *fxSrv = m_impl->outCompSrv.Get();
        dc->PSSetShaderResources(0, 1, &fxSrv);
        dc->PSSetShader(m_impl->psFxaa.Get(), nullptr, 0);
        dc->Draw(3, 0);
        dc->PSSetShaderResources(0, 1, nullSrvs);
        dc->OMSetRenderTargets(0, nullptr, nullptr);
        dc->CopyResource(m_impl->outCompTex.Get(), m_impl->outFxaaTex.Get());
    }
    return true;
}

namespace
{
float halfToFloat(std::uint16_t h)
{
    const std::uint32_t sign = (static_cast<std::uint32_t>(h & 0x8000u)) << 16;
    const std::uint32_t exp = (h >> 10) & 0x1Fu;
    const std::uint32_t mant = h & 0x03FFu;
    std::uint32_t fBits = 0u;
    if (exp == 0) {
        if (mant == 0) {
            fBits = sign;
        } else {
            float m = static_cast<float>(mant) / 1024.0f;
            m = std::ldexp(m, -14);
            return (sign != 0) ? -m : m;
        }
    } else if (exp == 31) {
        return 0.0f; // Clamp NaN/Inf cleanly
    } else {
        fBits = sign | ((exp + 112u) << 23) | (mant << 13);
    }
    float out = 0.0f;
    std::memcpy(&out, &fBits, sizeof(out));
    return std::isfinite(out) ? out : 0.0f;
}

QImage downsample2xBox(const QImage &src, bool forcePureInkRgb = false)
{
    if (src.isNull() || src.width() < 2 || src.height() < 2) return src;
    const QImage s = src.convertToFormat(QImage::Format_RGBA8888);
    const int dw = s.width() / 2;
    const int dh = s.height() / 2;
    QImage dst(dw, dh, QImage::Format_RGBA8888);
    for (int y = 0; y < dh; ++y) {
        const auto *r0 = reinterpret_cast<const uchar *>(s.constScanLine(y * 2));
        const auto *r1 = reinterpret_cast<const uchar *>(s.constScanLine(y * 2 + 1));
        auto *out = reinterpret_cast<uchar *>(dst.scanLine(y));
        for (int x = 0; x < dw; ++x) {
            const int i0 = x * 8;
            const int i1 = i0 + 4;
            const int aSum = r0[i0 + 3] + r0[i1 + 3] + r1[i0 + 3] + r1[i1 + 3];
            if (forcePureInkRgb) {
                out[x * 4 + 0] = 0;
                out[x * 4 + 1] = 0;
                out[x * 4 + 2] = 0;
                out[x * 4 + 3] = static_cast<uchar>(aSum / 4);
            } else if (aSum > 0) {
                const int wR = r0[i0 + 0] * r0[i0 + 3] + r0[i1 + 0] * r0[i1 + 3] + r1[i0 + 0] * r1[i0 + 3] + r1[i1 + 0] * r1[i1 + 3];
                const int wG = r0[i0 + 1] * r0[i0 + 3] + r0[i1 + 1] * r0[i1 + 3] + r1[i0 + 1] * r1[i0 + 3] + r1[i1 + 1] * r1[i1 + 3];
                const int wB = r0[i0 + 2] * r0[i0 + 3] + r0[i1 + 2] * r0[i1 + 3] + r1[i0 + 2] * r1[i0 + 3] + r1[i1 + 2] * r1[i1 + 3];
                out[x * 4 + 0] = static_cast<uchar>(wR / aSum);
                out[x * 4 + 1] = static_cast<uchar>(wG / aSum);
                out[x * 4 + 2] = static_cast<uchar>(wB / aSum);
                out[x * 4 + 3] = static_cast<uchar>(aSum / 4);
            } else {
                out[x * 4 + 0] = 0;
                out[x * 4 + 1] = 0;
                out[x * 4 + 2] = 0;
                out[x * 4 + 3] = 0;
            }
        }
    }
    return dst;
}

QImage renderOpenPoseSkeleton(
    const std::vector<PosedCharacterInstance> &characters,
    const Camera3DParams &camera,
    int width,
    int height)
{
    QImage img(width, height, QImage::Format_RGBA8888);
    img.fill(QColor(0, 0, 0, 255));
    if (characters.empty()) return img;

    const float aspect = static_cast<float>(width) / static_cast<float>(std::max(1, height));
    const CameraMatrices cam = PoseEngine::computeCameraMatrices(characters, camera, aspect);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    auto projectWorld = [&](const QVector3D &wp, QPointF &outPt) -> bool {
        const QVector4D clip = cam.viewProj * QVector4D(wp, 1.0f);
        if (clip.w() <= 1e-4f) return false;
        const float ndcX = clip.x() / clip.w();
        const float ndcY = clip.y() / clip.w();
        outPt = QPointF((ndcX * 0.5f + 0.5f) * width, (0.5f - ndcY * 0.5f) * height);
        return true;
    };

    struct BoneEdge { const char *a; const char *b; QColor col; };
    static const BoneEdge kEdges[] = {
        {"hips", "neck", QColor(255, 55, 55)},
        {"neck", "head", QColor(255, 160, 0)},
        {"neck", "leftUpperArm", QColor(255, 220, 0)},
        {"leftUpperArm", "leftLowerArm", QColor(120, 255, 0)},
        {"leftLowerArm", "leftHand", QColor(0, 255, 120)},
        {"neck", "rightUpperArm", QColor(255, 100, 0)},
        {"rightUpperArm", "rightLowerArm", QColor(255, 0, 120)},
        {"rightLowerArm", "rightHand", QColor(200, 0, 255)},
        {"hips", "leftUpperLeg", QColor(0, 220, 255)},
        {"leftUpperLeg", "leftLowerLeg", QColor(0, 130, 255)},
        {"leftLowerLeg", "leftFoot", QColor(60, 60, 255)},
        {"hips", "rightUpperLeg", QColor(0, 255, 200)},
        {"rightUpperLeg", "rightLowerLeg", QColor(0, 190, 140)},
        {"rightLowerLeg", "rightFoot", QColor(0, 140, 200)}
    };

    const qreal lw = std::max(2.0, width * 0.0085);
    for (const PosedCharacterInstance &ch : characters) {
        if (!ch.model || !ch.model->valid || ch.model->humanoid.boneNameToNodeIndex.size() < 8) {
            continue;
        }
        const EvaluatedCharacter ev = PoseEngine::evaluateCharacter(ch, nullptr);
        auto bonePt = [&](const char *name, QPointF &outPt) -> bool {
            const int nIdx = ch.model->humanoid.boneNameToNodeIndex.value(QString::fromLatin1(name), -1);
            if (nIdx < 0 || static_cast<size_t>(nIdx) >= ev.nodeWorldMatrices.size()) return false;
            const QVector3D wp = ev.nodeWorldMatrices[static_cast<size_t>(nIdx)].map(QVector3D(0.0f, 0.0f, 0.0f));
            return projectWorld(wp, outPt);
        };
        for (const BoneEdge &e : kEdges) {
            QPointF pA, pB;
            if (bonePt(e.a, pA) && bonePt(e.b, pB)) {
                p.setPen(QPen(e.col, lw, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(pA, pB);
            }
        }
        for (auto it = ch.model->humanoid.boneNameToNodeIndex.constBegin(); it != ch.model->humanoid.boneNameToNodeIndex.constEnd(); ++it) {
            if (it.key().contains(QLatin1String("Thumb")) || it.key().contains(QLatin1String("Index"))
                || it.key().contains(QLatin1String("Middle")) || it.key().contains(QLatin1String("Ring"))
                || it.key().contains(QLatin1String("Little"))) {
                continue;
            }
            const int nIdx = it.value();
            if (nIdx < 0 || static_cast<size_t>(nIdx) >= ev.nodeWorldMatrices.size()) continue;
            QPointF pt;
            if (projectWorld(ev.nodeWorldMatrices[static_cast<size_t>(nIdx)].map(QVector3D(0.0f, 0.0f, 0.0f)), pt)) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(255, 255, 255));
                p.drawEllipse(pt, lw * 0.65, lw * 0.65);
            }
        }
    }
    p.end();
    return img;
}
} // namespace

LtRenderOutput LtMangaRenderer::renderScene(
    const std::vector<PosedCharacterInstance> &characters,
    const Camera3DParams &camera,
    const LtRenderParams &params,
    SpringSimulationCache *springCache)
{
    QElapsedTimer timer;
    timer.start();

    LtRenderOutput out;
    const int targetW = std::clamp(params.width, 64, 4096);
    const int targetH = std::clamp(params.height, 64, 4096);
    const bool useSsaa = params.ssaa2x && (targetW * 2 <= 4096) && (targetH * 2 <= 4096);
    const int renderW = useSsaa ? (targetW * 2) : targetW;
    const int renderH = useSsaa ? (targetH * 2) : targetH;

    LtRenderParams renderParams = params;
    renderParams.width = renderW;
    renderParams.height = renderH;
    renderParams.ssaa2x = useSsaa;
    if (useSsaa) {
        renderParams.lineThickness *= 1.65f;
        renderParams.screentonePitchPx *= 2.0f;
    }

    QString err;
    if (!renderGpuPasses(characters, camera, renderParams, renderW, renderH, err, springCache)) {
        out.errorMessage = err;
        return out;
    }

    out.usedSoftwareWarp = m_impl->ctx->isSoftwareWarp();
    QImage inkRaw = m_impl->readbackTexture(m_impl->outInkTex.Get(), renderW, renderH, QImage::Format_RGBA8888);
    QImage toneRaw = m_impl->readbackTexture(m_impl->outToneTex.Get(), renderW, renderH, QImage::Format_RGBA8888);
    QImage maskRaw = m_impl->readbackTexture(m_impl->outMaskTex.Get(), renderW, renderH, QImage::Format_RGBA8888);
    QImage effectRaw = m_impl->readbackTexture(m_impl->outEffectTex.Get(), renderW, renderH, QImage::Format_RGBA8888);
    QImage compRaw = m_impl->readbackTexture(m_impl->outCompTex.Get(), renderW, renderH, QImage::Format_RGBA8888);

    if (useSsaa) {
        const bool pureInk = (!params.bluePencilDraft && params.styleMode != LtStyleMode::WebtoonColor);
        out.inkLayer = downsample2xBox(inkRaw, pureInk);
        out.toneLayer = downsample2xBox(toneRaw, false);
        out.maskLayer = downsample2xBox(maskRaw, false);
        out.effectLayer = downsample2xBox(effectRaw, false);
        out.compositePreview = downsample2xBox(compRaw, false);
    } else {
        out.inkLayer = std::move(inkRaw);
        out.toneLayer = std::move(toneRaw);
        out.maskLayer = std::move(maskRaw);
        out.effectLayer = std::move(effectRaw);
        out.compositePreview = std::move(compRaw);
    }
    if (params.styleMode == LtStyleMode::WebtoonColor) {
        out.colorLayer = out.toneLayer;
    }

    if (params.captureConditioningPasses) {
        /* 1. Instance ID map from rt2 (R8G8B8A8_UNORM) — point-sample under SSAA to preserve discrete IDs */
        const QImage rt2Raw = m_impl->readbackTexture(m_impl->rt2Tex.Get(), renderW, renderH, QImage::Format_RGBA8888);
        QImage idImg(targetW, targetH, QImage::Format_RGBA8888);
        idImg.fill(QColor(0, 0, 0, 255));
        struct Rgb8 { uchar r, g, b; };
        static const Rgb8 kPalette[12] = {
            {239, 68, 68},   {59, 130, 246},
            {34, 197, 94},   {245, 158, 11},
            {168, 85, 247},  {20, 184, 166},
            {236, 72, 153},  {132, 204, 22},
            {249, 115, 22},  {99, 102, 241},
            {14, 165, 233},  {234, 179, 8}
        };
        const int idStep = useSsaa ? 2 : 1;
        if (!rt2Raw.isNull() && !out.maskLayer.isNull()) {
            for (int y = 0; y < targetH; ++y) {
                const int sy = std::min(renderH - 1, y * idStep);
                const auto *ml = reinterpret_cast<const uchar *>(out.maskLayer.constScanLine(y));
                const auto *r2 = reinterpret_cast<const uchar *>(rt2Raw.constScanLine(sy));
                auto *dst = reinterpret_cast<uchar *>(idImg.scanLine(y));
                for (int x = 0; x < targetW; ++x) {
                    if (ml[x * 4 + 0] > 80) {
                        const int sx = std::min(renderW - 1, x * idStep);
                        const int instId = r2[sx * 4 + 1];
                        const Rgb8 c = kPalette[instId % 12];
                        dst[x * 4 + 0] = c.r;
                        dst[x * 4 + 1] = c.g;
                        dst[x * 4 + 2] = c.b;
                        dst[x * 4 + 3] = 255;
                    }
                }
            }
        }
        out.instanceIdMap = std::move(idImg);

        /* 2. Depth & View-Space Normal Maps from rt1 (R16G16B16A16_FLOAT) */
        QImage depthImg(targetW, targetH, QImage::Format_RGBA8888);
        QImage normImg(targetW, targetH, QImage::Format_RGBA8888);
        depthImg.fill(QColor(0, 0, 0, 255));
        normImg.fill(QColor(128, 128, 255, 255));
        ID3D11Device *dev = m_impl->ctx->native()->device.Get();
        ID3D11DeviceContext *dc = m_impl->ctx->native()->context.Get();
        if (!m_impl->rt1StageTex) {
            D3D11_TEXTURE2D_DESC sDesc = {};
            sDesc.Width = static_cast<UINT>(renderW);
            sDesc.Height = static_cast<UINT>(renderH);
            sDesc.MipLevels = 1;
            sDesc.ArraySize = 1;
            sDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
            sDesc.SampleDesc.Count = 1;
            sDesc.Usage = D3D11_USAGE_STAGING;
            sDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            dev->CreateTexture2D(&sDesc, nullptr, &m_impl->rt1StageTex);
        }
        ComPtr<ID3D11Texture2D> rt1Stage = m_impl->rt1StageTex;
        if (rt1Stage) {
            dc->CopyResource(rt1Stage.Get(), m_impl->rt1Tex.Get());
            D3D11_MAPPED_SUBRESOURCE mapped = {};
            if (SUCCEEDED(dc->Map(rt1Stage.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
                const int step = useSsaa ? 2 : 1;
                for (int y = 0; y < targetH; ++y) {
                    const int sy = std::min(renderH - 1, y * step);
                    const auto *row = reinterpret_cast<const std::uint16_t *>(
                        static_cast<const uchar *>(mapped.pData) + static_cast<size_t>(sy) * mapped.RowPitch);
                    const auto *ml = out.maskLayer.isNull() ? nullptr : reinterpret_cast<const QRgb *>(out.maskLayer.constScanLine(y));
                    auto *dOut = reinterpret_cast<uchar *>(depthImg.scanLine(y));
                    auto *nOut = reinterpret_cast<uchar *>(normImg.scanLine(y));
                    for (int x = 0; x < targetW; ++x) {
                        const int sx = std::min(renderW - 1, x * step);
                        const bool isFg = (ml && qRed(ml[x]) > 80);
                        if (!isFg) continue;
                        const float nx = std::clamp(halfToFloat(row[sx * 4 + 0]), -1.0f, 1.0f);
                        const float ny = std::clamp(halfToFloat(row[sx * 4 + 1]), -1.0f, 1.0f);
                        const float nz = std::clamp(halfToFloat(row[sx * 4 + 2]), -1.0f, 1.0f);
                        const float linDepth = std::abs(halfToFloat(row[sx * 4 + 3]));
                        const float dNorm = std::clamp(1.0f - linDepth * 2.8f, 0.0f, 1.0f);
                        const uchar dv = static_cast<uchar>(qRound(dNorm * 255.0f));
                        dOut[x * 4 + 0] = dv; dOut[x * 4 + 1] = dv; dOut[x * 4 + 2] = dv; dOut[x * 4 + 3] = 255;
                        nOut[x * 4 + 0] = static_cast<uchar>(std::clamp(qRound((nx * 0.5f + 0.5f) * 255.0f), 0, 255));
                        nOut[x * 4 + 1] = static_cast<uchar>(std::clamp(qRound((ny * 0.5f + 0.5f) * 255.0f), 0, 255));
                        nOut[x * 4 + 2] = static_cast<uchar>(std::clamp(qRound((nz * 0.5f + 0.5f) * 255.0f), 0, 255));
                        nOut[x * 4 + 3] = 255;
                    }
                }
                dc->Unmap(rt1Stage.Get(), 0);
            }
        }
        out.depthMap = std::move(depthImg);
        out.normalMap = std::move(normImg);

        /* 3. OpenPose Skeleton Map */
        out.openPoseMap = renderOpenPoseSkeleton(characters, camera, targetW, targetH);
    }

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
