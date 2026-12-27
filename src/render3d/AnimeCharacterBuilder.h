#pragma once

#include "VrmTypes.h"

#include <QColor>
#include <QString>
#include <QStringList>

namespace Render3D
{

enum class AnimeHairStyle
{
    SpikyShonen = 0,
    LongStraight = 1,
    BobCut = 2,
    TwinTails = 3,
    Ponytail = 4,
    WolfCutSeinen = 5,
    SamuraiTopknot = 6,
    ShortCrop = 7
};

enum class AnimeBangStyle
{
    Swept = 0,
    FullFringe = 1,
    CenterPart = 2,
    CurtainBangs = 3,
    HimeCut = 4
};

enum class AnimeOutfitStyle
{
    SchoolBlazer = 0,
    ActionHoodie = 1,
    SamuraiHaori = 2,
    CyberJacket = 3,
    DetectiveTrenchcoat = 4,
    TacticalArmor = 5
};

enum class AnimeScarStyle
{
    None = 0,
    CheekCross = 1,
    EyeSlash = 2,
    BridgeBandage = 3
};

struct AnimeParametricParams
{
    QString presetName = QStringLiteral("shonen_hero");

    /* Proportions & Body DNA */
    float heightScale = 1.0f;        // 0.72 (chibi) .. 1.18 (tall seinen)
    float headRatio = 1.0f;          // 0.86 (seinen) .. 1.48 (chibi)
    float shoulderWidth = 1.0f;      // 0.80 .. 1.25
    float limbLength = 1.0f;         // 0.80 .. 1.20
    float bodyMusculature = 0.45f;   // 0.0 (slender) .. 1.0 (athletic/broad)
    float waistTaper = 0.55f;        // 0.0 (straight) .. 1.0 (narrow waist)
    float chestDepth = 0.50f;        // 0.2 .. 1.0
    float hipWidth = 1.0f;           // 0.82 .. 1.24

    /* Cranium & Face DNA */
    float headWidth = 1.0f;          // 0.85 .. 1.18
    float headLength = 1.0f;         // 0.85 .. 1.18
    float chinLength = 0.50f;        // 0.0 .. 1.0
    float cheekboneFullness = 0.50f; // 0.0 .. 1.0
    float foreheadHeight = 0.50f;    // 0.0 .. 1.0
    float noseBridgeHeight = 0.55f;  // 0.0 .. 1.0
    float noseTipLength = 0.55f;     // 0.0 .. 1.0
    float mouthWidth = 0.50f;        // 0.2 .. 1.0
    float lipFullness = 0.45f;       // 0.0 .. 1.0
    float earSize = 1.0f;            // 0.70 .. 1.45
    float jawSharpness = 0.55f;      // 0.20 (round) .. 0.90 (sharp anime chin)

    /* Eyes, Brows & Character Marks */
    float eyeScale = 1.0f;           // 0.72 .. 1.38
    float eyeTiltDeg = 0.0f;         // -14 (gentle/droopy) .. +14 (sharp/tsurime)
    float eyeSpacing = 1.0f;         // 0.82 .. 1.22
    float eyeHeight = 0.50f;         // 0.0 (low) .. 1.0 (high)
    float irisScale = 1.0f;          // 0.70 .. 1.32
    float browThickness = 0.55f;     // 0.2 .. 1.0
    float browAngleDeg = 0.0f;       // -14 .. +14
    AnimeScarStyle scarStyle = AnimeScarStyle::None;
    float underEyeFatigue = 0.0f;    // 0.0 .. 1.0 (seinen dark circles / sleepless look)

    /* Hair DNA */
    AnimeHairStyle hairStyle = AnimeHairStyle::SpikyShonen;
    AnimeBangStyle bangStyle = AnimeBangStyle::Swept;
    float hairLength = 1.0f;         // 0.65 .. 1.45
    float hairVolume = 1.0f;         // 0.75 .. 1.40
    bool hasAhoge = false;

    /* Outfit & Accessories */
    AnimeOutfitStyle outfitStyle = AnimeOutfitStyle::ActionHoodie;
    bool useSkirt = false;
    bool hasGlasses = false;
    bool hasScarf = false;
    bool hasHeadband = false;
    bool hasEarrings = false;
    bool hasCape = false;

    /* Palette */
    QColor skinColor = QColor(253, 232, 221);
    QColor hairColor = QColor(36, 44, 72);
    QColor hairHighlightColor = QColor(78, 96, 148);
    QColor eyeColor = QColor(218, 72, 68);
    QColor outfitPrimaryColor = QColor(42, 48, 66);
    QColor outfitSecondaryColor = QColor(212, 52, 68);
    QColor outfitBottomColor = QColor(32, 36, 48);
};

class AnimeCharacterBuilder
{
public:
    static bool isAnimeBuiltinUri(const QString &uri);
    static QStringList presetNames();
    static QStringList supportedExpressions();
    static AnimeParametricParams presetParams(const QString &presetName);
    static AnimeParametricParams blendArchetypes(
        const AnimeParametricParams &a,
        const AnimeParametricParams &b,
        const AnimeParametricParams &c,
        float wa,
        float wb,
        float wc);
    static AnimeParametricParams fromUri(const QString &uri);
    static QString toUri(const AnimeParametricParams &params);

    /* Builds a complete VRM 1.0-compatible 59-joint rigged + 3D-layered-eye + 18-expression anime VrmModel */
    static VrmModel build(const AnimeParametricParams &params);
    static VrmModel buildFromUri(const QString &uri);

    /* String helpers for UI/serialization */
    static QString hairStyleId(AnimeHairStyle s);
    static AnimeHairStyle parseHairStyle(const QString &id);
    static QString bangStyleId(AnimeBangStyle s);
    static AnimeBangStyle parseBangStyle(const QString &id);
    static QString outfitStyleId(AnimeOutfitStyle s);
    static AnimeOutfitStyle parseOutfitStyle(const QString &id);
    static QString scarStyleId(AnimeScarStyle s);
    static AnimeScarStyle parseScarStyle(const QString &id);
};

} // namespace Render3D
