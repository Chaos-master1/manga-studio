#pragma once

#include <QColor>
#include <QImage>
#include <QList>
#include <QMap>
#include <QMatrix4x4>
#include <QQuaternion>
#include <QString>
#include <QVector3D>
#include <QVector4D>

#include <array>
#include <cstdint>
#include <vector>

namespace Render3D
{

enum class VrmSpecVersion
{
    Unknown = 0,
    Gltf2 = 1,
    Vrm0 = 2,
    Vrm1 = 3
};

enum class LtStyleMode
{
    MangaScreentone = 0,
    Greyscale = 1,
    WebtoonColor = 2
};

enum class VrmAlphaMode
{
    Opaque = 0,
    Mask = 1,
    Blend = 2
};

enum class VrmMaterialRole
{
    BodyCloth = 0,
    FaceSkin = 1,
    EyeFeature = 2,
    Hair = 3
};

struct VrmVertex
{
    float pos[3] = {0.0f, 0.0f, 0.0f};
    float normal[3] = {0.0f, 1.0f, 0.0f};
    float uv[2] = {0.0f, 0.0f};
    std::uint16_t joints[4] = {0, 0, 0, 0};
    float weights[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    std::uint32_t materialId = 0;
};

struct VrmMaterial
{
    QString name;
    float baseColor[4] = {0.9f, 0.9f, 0.92f, 1.0f};
    float shadeColor[4] = {0.65f, 0.65f, 0.72f, 1.0f};
    int baseColorTextureIndex = -1;
    VrmAlphaMode alphaMode = VrmAlphaMode::Opaque;
    VrmMaterialRole role = VrmMaterialRole::BodyCloth;
    float alphaCutoff = 0.5f;
    float outlineWidthFactor = 1.0f;
    bool doubleSided = false;
    bool isMToon = false;
    bool isFaceMaterial = false;
    bool suppressOutline = false; // Eye highlights/eyelines/lashes should not extrude inverted hulls
};

struct VrmMorphTarget
{
    QString name;
    std::vector<QVector3D> positionDeltas;
};

struct VrmPrimitive
{
    std::vector<VrmVertex> vertices;
    std::vector<std::uint32_t> indices;
    int materialIndex = 0;
    std::vector<VrmMorphTarget> morphTargets;
};

struct VrmMesh
{
    QString name;
    std::vector<VrmPrimitive> primitives;
};

struct VrmNode
{
    QString name;
    int parentIndex = -1;
    std::vector<int> children;
    int meshIndex = -1;
    int skinIndex = -1;
    QVector3D restTranslation = QVector3D(0.0f, 0.0f, 0.0f);
    QQuaternion restRotation; // Default constructs to identity (1, 0, 0, 0)
    QVector3D restScale = QVector3D(1.0f, 1.0f, 1.0f);
    QQuaternion restWorldRotation; // Captured on load for NormalizedBoneRig
};

struct VrmSkin
{
    QString name;
    int skeletonRootNode = -1;
    std::vector<int> jointNodeIndices;
    std::vector<QMatrix4x4> inverseBindMatrices;
};

struct VrmTexture
{
    QString name;
    QImage imageRgba8; // QImage::Format_RGBA8888, glTF top-left origin
};

struct VrmMorphBind
{
    int meshIndex = -1;
    int targetIndex = -1;
    float weight = 1.0f; // Normalized 0..1
};

struct VrmExpressionPreset
{
    QString presetName; // neutral, happy/joy, angry, sad/sorrow, surprised, blink
    QList<VrmMorphBind> binds;
};

struct VrmHumanoidRig
{
    QMap<QString, int> boneNameToNodeIndex; // Canonical camelCase VRM humanoid keys
    std::vector<QQuaternion> nodeRestWorldRotations;
};

struct VrmSpringCollider
{
    int nodeIndex = -1;
    QVector3D offset = QVector3D(0.0f, 0.0f, 0.0f);
    float radius = 0.08f;
};

struct VrmSpringChain
{
    QString name;
    std::vector<int> jointNodeIndices;
    float stiffness = 1.0f;
    float dragForce = 0.4f;
    float gravityPower = 0.35f;
    QVector3D gravityDir = QVector3D(0.0f, -1.0f, 0.0f);
    float hitRadius = 0.025f;
    std::vector<int> colliderIndices;
};

struct VrmModel
{
    bool valid = false;
    VrmSpecVersion specVersion = VrmSpecVersion::Unknown;
    QString title;
    QString sourcePath;
    QString contentSha256;
    QString errorMessage;

    std::vector<int> sceneRootNodes;
    std::vector<VrmNode> nodes;
    std::vector<VrmMesh> meshes;
    std::vector<VrmSkin> skins;
    std::vector<VrmMaterial> materials;
    std::vector<VrmTexture> textures;
    QList<VrmExpressionPreset> expressions;
    VrmHumanoidRig humanoid;
    std::vector<VrmSpringChain> springChains;
    std::vector<VrmSpringCollider> springColliders;

    QVector3D boundsMin = QVector3D(-0.5f, 0.0f, -0.5f);
    QVector3D boundsMax = QVector3D(0.5f, 1.7f, 0.5f);
    bool normalizeFacingRotateY180 = false; // True for VRM 0.0 (-Z -> +Z)
};

struct PoseBoneRotation
{
    QString boneName;
    float pitchDeg = 0.0f;
    float yawDeg = 0.0f;
    float rollDeg = 0.0f;
};

struct CharacterLookOverrides
{
    bool enabled = false;
    float hairTint[4]  = {1.0f, 1.0f, 1.0f, 0.0f}; // rgb + w=strength
    float clothTint[4] = {1.0f, 1.0f, 1.0f, 0.0f};
    float skinTint[4]  = {1.0f, 1.0f, 1.0f, 0.0f};
    float outlineWidthScale = 1.0f;
};

struct PosedCharacterInstance
{
    const VrmModel *model = nullptr;
    QVector3D position = QVector3D(0.0f, 0.0f, 0.0f);
    float yawDeg = 0.0f;
    float scale = 1.0f;
    QString posePreset = QStringLiteral("Neutral");
    QList<PoseBoneRotation> boneOverrides;
    QMap<QString, QQuaternion> vrmaBoneRotations;
    QString expressionPreset = QStringLiteral("Neutral");
    float expressionWeight = 0.0f;
    QString handPoseLeft = QStringLiteral("Relaxed");
    QString handPoseRight = QStringLiteral("Relaxed");
    bool windEnabled = false;
    float windStrength = 0.45f;
    float windAzimuthDeg = 45.0f;
    float windGustPhase = 0.0f;
    CharacterLookOverrides lookOverrides;
};

struct Camera3DParams
{
    QString preset = QStringLiteral("Bust");
    float yawDeg = 12.0f;
    float pitchDeg = 4.0f;
    float distance = 1.45f;
    float fovDeg = 35.0f;
    QVector3D targetOffset = QVector3D(0.0f, 0.0f, 0.0f);
};

struct LtRenderParams
{
    LtStyleMode styleMode = LtStyleMode::MangaScreentone;
    int width = 512;
    int height = 512;
    float lightYawDeg = 38.0f;
    float lightPitchDeg = 32.0f;
    float lineThickness = 1.35f;
    float depthEdgeThreshold = 0.018f;
    float normalEdgeThreshold = 0.42f;
    int toneBands = 3;
    float screentoneDensity = 0.55f;
    float screentonePitchPx = 5.0f;
    float screentoneAngleDeg = 45.0f;
    bool invertOutline = true;
    bool rimWhiteKnockout = true;
    float depthFogStrength = 0.25f;
    float crosshatchStrength = 0.35f;
    bool shadowsEnabled = true;
    bool showClayPreview = false;
    bool bluePencilDraft = false;
    float foreshorteningStrength = 0.0f;
    int speedlinesMode = 0; // 0=None, 1=RadialFocus, 2=ActionHoriz, 3=ZoomStreaks
    float speedlinesStrength = 0.0f;
    bool enableFaceSdf = true;
    bool enableHairAngelRing = true;
    int backdropMode = 0; // 0=PaperWhite, 1=MangaSky, 2=ShojoSakura, 3=NoirVignette, 4=CyberHorizon
};

struct LtRenderOutput
{
    bool success = false;
    QImage inkLayer;
    QImage toneLayer;
    QImage colorLayer;
    QImage maskLayer;
    QImage compositePreview;
    bool usedSoftwareWarp = false;
    qint64 renderTimeMs = 0;
    QString errorMessage;
};

} // namespace Render3D
