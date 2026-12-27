#include "StagePropFactory.h"
#include "MeshSculptKernel.h"
#include "NormalizedBoneRig.h"

#include <QQuaternion>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <limits>

namespace Render3D
{
namespace
{

void appendTransformedBox(
    VrmPrimitive &prim,
    const QVector3D &center,
    const QVector3D &halfExtents,
    const QQuaternion &rot,
    int matId)
{
    const QVector3D corners[8] = {
        {-halfExtents.x(), -halfExtents.y(), -halfExtents.z()},
        { halfExtents.x(), -halfExtents.y(), -halfExtents.z()},
        { halfExtents.x(),  halfExtents.y(), -halfExtents.z()},
        {-halfExtents.x(),  halfExtents.y(), -halfExtents.z()},
        {-halfExtents.x(), -halfExtents.y(),  halfExtents.z()},
        { halfExtents.x(), -halfExtents.y(),  halfExtents.z()},
        { halfExtents.x(),  halfExtents.y(),  halfExtents.z()},
        {-halfExtents.x(),  halfExtents.y(),  halfExtents.z()}
    };
    struct Face { int idx[4]; QVector3D n; };
    const Face faces[6] = {
        {{4, 5, 6, 7}, { 0,  0,  1}}, // +Z
        {{1, 0, 3, 2}, { 0,  0, -1}}, // -Z
        {{5, 1, 2, 6}, { 1,  0,  0}}, // +X
        {{0, 4, 7, 3}, {-1,  0,  0}}, // -X
        {{7, 6, 2, 3}, { 0,  1,  0}}, // +Y
        {{0, 1, 5, 4}, { 0, -1,  0}}  // -Y
    };
    const float uv[4][2] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};

    for (const Face &f : faces) {
        const std::uint32_t base = static_cast<std::uint32_t>(prim.vertices.size());
        const QVector3D rn = rot.rotatedVector(f.n).normalized();
        for (int k = 0; k < 4; ++k) {
            const QVector3D p = center + rot.rotatedVector(corners[f.idx[k]]);
            VrmVertex v;
            v.pos[0] = p.x(); v.pos[1] = p.y(); v.pos[2] = p.z();
            v.normal[0] = rn.x(); v.normal[1] = rn.y(); v.normal[2] = rn.z();
            v.uv[0] = uv[k][0]; v.uv[1] = uv[k][1];
            v.joints[0] = 0; v.weights[0] = 1.0f;
            v.materialId = static_cast<std::uint32_t>(matId);
            prim.vertices.push_back(v);
        }
        prim.indices.push_back(base + 0);
        prim.indices.push_back(base + 1);
        prim.indices.push_back(base + 2);
        prim.indices.push_back(base + 0);
        prim.indices.push_back(base + 2);
        prim.indices.push_back(base + 3);
    }
}

void appendCylinderSegment(
    VrmPrimitive &prim,
    const QVector3D &p0,
    const QVector3D &p1,
    float r0,
    float r1,
    int radialSegs,
    int matId)
{
    const QVector3D axis = p1 - p0;
    const float len = axis.length();
    if (len < 1e-5f) {
        return;
    }
    const QVector3D up = axis / len;
    const QVector3D ref = (std::abs(up.y()) < 0.9f) ? QVector3D(0.0f, 1.0f, 0.0f) : QVector3D(1.0f, 0.0f, 0.0f);
    const QVector3D tangent = QVector3D::crossProduct(ref, up).normalized();
    const QVector3D bitangent = QVector3D::crossProduct(up, tangent).normalized();

    const std::uint32_t base = static_cast<std::uint32_t>(prim.vertices.size());
    for (int ring = 0; ring < 2; ++ring) {
        const QVector3D c = (ring == 0) ? p0 : p1;
        const float rad = (ring == 0) ? r0 : r1;
        for (int s = 0; s <= radialSegs; ++s) {
            const float a = (2.0f * static_cast<float>(M_PI) * s) / radialSegs;
            const QVector3D radial = tangent * std::cos(a) + bitangent * std::sin(a);
            const QVector3D p = c + radial * rad;
            const QVector3D n = radial.normalized();
            VrmVertex v;
            v.pos[0] = p.x(); v.pos[1] = p.y(); v.pos[2] = p.z();
            v.normal[0] = n.x(); v.normal[1] = n.y(); v.normal[2] = n.z();
            v.uv[0] = static_cast<float>(s) / radialSegs;
            v.uv[1] = static_cast<float>(ring);
            v.joints[0] = 0; v.weights[0] = 1.0f;
            v.materialId = static_cast<std::uint32_t>(matId);
            prim.vertices.push_back(v);
        }
    }

    const int stride = radialSegs + 1;
    for (int s = 0; s < radialSegs; ++s) {
        const std::uint32_t i0 = base + static_cast<std::uint32_t>(s);
        const std::uint32_t i1 = i0 + 1;
        const std::uint32_t i2 = i0 + static_cast<std::uint32_t>(stride);
        const std::uint32_t i3 = i2 + 1;
        /* Outward CCW winding (matches D3D11 FrontCounterClockwise = TRUE and +radial normal) */
        prim.indices.push_back(i0); prim.indices.push_back(i1); prim.indices.push_back(i2);
        prim.indices.push_back(i1); prim.indices.push_back(i3); prim.indices.push_back(i2);
    }

    /* End caps */
    for (int ring = 0; ring < 2; ++ring) {
        const QVector3D c = (ring == 0) ? p0 : p1;
        const float rad = (ring == 0) ? r0 : r1;
        const QVector3D capN = (ring == 0) ? -up : up;
        const std::uint32_t centerIdx = static_cast<std::uint32_t>(prim.vertices.size());
        VrmVertex cv;
        cv.pos[0] = c.x(); cv.pos[1] = c.y(); cv.pos[2] = c.z();
        cv.normal[0] = capN.x(); cv.normal[1] = capN.y(); cv.normal[2] = capN.z();
        cv.uv[0] = 0.5f; cv.uv[1] = 0.5f;
        cv.joints[0] = 0; cv.weights[0] = 1.0f;
        cv.materialId = static_cast<std::uint32_t>(matId);
        prim.vertices.push_back(cv);

        for (int s = 0; s <= radialSegs; ++s) {
            const float a = (2.0f * static_cast<float>(M_PI) * s) / radialSegs;
            const QVector3D radial = tangent * std::cos(a) + bitangent * std::sin(a);
            const QVector3D p = c + radial * rad;
            VrmVertex v = cv;
            v.pos[0] = p.x(); v.pos[1] = p.y(); v.pos[2] = p.z();
            prim.vertices.push_back(v);
        }
        for (int s = 0; s < radialSegs; ++s) {
            const std::uint32_t v1 = centerIdx + 1 + static_cast<std::uint32_t>(s);
            const std::uint32_t v2 = v1 + 1;
            if (ring == 0) {
                /* Bottom cap faces -up: (v2 - center) x (v1 - center) = -up (CCW from outside) */
                prim.indices.push_back(centerIdx); prim.indices.push_back(v2); prim.indices.push_back(v1);
            } else {
                /* Top cap faces +up: (v1 - center) x (v2 - center) = +up (CCW from outside) */
                prim.indices.push_back(centerIdx); prim.indices.push_back(v1); prim.indices.push_back(v2);
            }
        }
    }
}

VrmMaterial makeMat(const QString &name, float r, float g, float b, float sr, float sg, float sb, float outline = 1.0f)
{
    VrmMaterial m;
    m.name = name;
    m.baseColor[0] = r; m.baseColor[1] = g; m.baseColor[2] = b; m.baseColor[3] = 1.0f;
    m.shadeColor[0] = sr; m.shadeColor[1] = sg; m.shadeColor[2] = sb; m.shadeColor[3] = 1.0f;
    /* Calibrate prop shadow floor so shadowed prop surfaces shade to manga tone instead of pitch-black blobs. */
    const float shadeLum = 0.299f * m.shadeColor[0] + 0.587f * m.shadeColor[1] + 0.114f * m.shadeColor[2];
    if (shadeLum < 0.15f) {
        const float mult = 0.15f / std::max(0.005f, shadeLum);
        m.shadeColor[0] = std::min(1.0f, m.shadeColor[0] * mult);
        m.shadeColor[1] = std::min(1.0f, m.shadeColor[1] * mult);
        m.shadeColor[2] = std::min(1.0f, m.shadeColor[2] * mult);
    }
    m.role = VrmMaterialRole::BodyCloth;
    m.outlineWidthFactor = outline;
    m.isMToon = true;
    return m;
}

void finalizePropModel(VrmModel &model, const QString &key, const QString &title)
{
    model.valid = true;
    model.specVersion = VrmSpecVersion::Vrm1;
    model.title = title;
    model.sourcePath = QStringLiteral("builtin://prop/") + key;
    model.contentSha256 = QStringLiteral("builtin-prop-") + key;

    VrmNode rootNode;
    rootNode.name = QStringLiteral("PropRoot_") + key;
    rootNode.meshIndex = 0;
    rootNode.skinIndex = -1;
    model.nodes.push_back(rootNode);
    model.sceneRootNodes.push_back(0);

    NormalizedBoneRig::captureRestPose(model);

    QVector3D bmin(std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
    QVector3D bmax(std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest());
    for (VrmMesh &mesh : model.meshes) {
        for (VrmPrimitive &prim : mesh.primitives) {
            MeshSculptKernel::computeSmoothOutlineNormals(prim);
            for (const VrmVertex &v : prim.vertices) {
                bmin.setX(std::min(bmin.x(), v.pos[0]));
                bmin.setY(std::min(bmin.y(), v.pos[1]));
                bmin.setZ(std::min(bmin.z(), v.pos[2]));
                bmax.setX(std::max(bmax.x(), v.pos[0]));
                bmax.setY(std::max(bmax.y(), v.pos[1]));
                bmax.setZ(std::max(bmax.z(), v.pos[2]));
            }
        }
    }
    model.boundsMin = bmin;
    model.boundsMax = bmax;
}

} // namespace

QStringList StagePropFactory::availablePropKeys()
{
    return {
        QStringLiteral("katana"),
        QStringLiteral("classroom_desk"),
        QStringLiteral("rooftop_fence"),
        QStringLiteral("torii_gate"),
        QStringLiteral("city_blocks"),
        QStringLiteral("manga_pedestal"),
        QStringLiteral("shrine_lantern"),
        QStringLiteral("street_lamp"),
        QStringLiteral("cafe_table"),
        QStringLiteral("cyber_arch")
    };
}

QString StagePropFactory::displayNameForKey(const QString &propKey)
{
    const QString k = propKey.trimmed().toLower();
    if (k == QLatin1String("katana"))         return QStringLiteral("Japanese Katana");
    if (k == QLatin1String("classroom_desk")) return QStringLiteral("School Desk & Chair");
    if (k == QLatin1String("rooftop_fence"))  return QStringLiteral("Rooftop Wire Fence");
    if (k == QLatin1String("torii_gate"))     return QStringLiteral("Shrine Torii Gate");
    if (k == QLatin1String("city_blocks"))    return QStringLiteral("Tokyo City Skyline");
    if (k == QLatin1String("manga_pedestal")) return QStringLiteral("Studio Stage Pedestal");
    if (k == QLatin1String("shrine_lantern")) return QStringLiteral("Stone Shrine Lantern");
    if (k == QLatin1String("street_lamp"))    return QStringLiteral("Urban Street Lamp");
    if (k == QLatin1String("cafe_table"))     return QStringLiteral("Manga Cafe Table");
    if (k == QLatin1String("cyber_arch"))     return QStringLiteral("Sci-Fi Cyber Arch");
    return QStringLiteral("3D Prop");
}

VrmModel StagePropFactory::createProp(const QString &propKey)
{
    const QString k = propKey.trimmed().toLower();
    VrmModel model;
    VrmMesh mesh;
    mesh.name = QStringLiteral("PropMesh_") + k;

    if (k == QLatin1String("katana")) {
        model.materials = {
            makeMat("Steel_Blade", 0.92f, 0.94f, 0.98f, 0.55f, 0.60f, 0.72f, 0.85f),
            makeMat("Bronze_Tsuba", 0.76f, 0.58f, 0.28f, 0.42f, 0.30f, 0.14f, 1.0f),
            makeMat("Crimson_Tsuka", 0.78f, 0.18f, 0.20f, 0.38f, 0.08f, 0.10f, 1.0f)
        };
        VrmPrimitive blade, guard, hilt;
        blade.materialIndex = 0; guard.materialIndex = 1; hilt.materialIndex = 2;

        /* Dramatic drawn slash diagonal (+42 deg around grip pivot) so sword arcs across stance cleanly */
        const QQuaternion slashTilt = QQuaternion::fromEulerAngles(14.0f, 8.0f, -40.0f);
        auto placeKatana = [&](const QVector3D &p) -> QVector3D {
            return slashTilt.rotatedVector(p);
        };

        /* Curved blade composed of subtle arched segments */
        const int segs = 12;
        for (int i = 0; i < segs; ++i) {
            const float t = (static_cast<float>(i) + 0.5f) / segs;
            const float y = 0.05f + t * 0.82f;
            const float zCurve = 0.045f * t * t;
            const float pitch = -4.2f * t;
            const float widthZ = 0.017f * (1.0f - 0.32f * t);
            appendTransformedBox(
                blade,
                placeKatana(QVector3D(0.0f, y, zCurve)),
                QVector3D(0.0055f, 0.041f, widthZ),
                slashTilt * QQuaternion::fromEulerAngles(pitch, 0.0f, 0.0f),
                0);
        }
        /* Kissaki point bevel */
        appendTransformedBox(blade, placeKatana(QVector3D(0.0f, 0.90f, 0.050f)), QVector3D(0.004f, 0.032f, 0.009f),
                             slashTilt * QQuaternion::fromEulerAngles(-12.0f, 0.0f, 0.0f), 0);
        /* Tsuba guard & Habaki collar */
        appendCylinderSegment(guard, placeKatana(QVector3D(0.0f, 0.035f, -0.001f)), placeKatana(QVector3D(0.0f, 0.049f, 0.001f)), 0.048f, 0.048f, 18, 1);
        appendTransformedBox(guard, placeKatana(QVector3D(0.0f, 0.058f, 0.0f)), QVector3D(0.008f, 0.014f, 0.020f), slashTilt, 1);
        /* Wrapped Tsuka handle + Kashira pommel */
        appendCylinderSegment(hilt, placeKatana(QVector3D(0.0f, -0.24f, 0.0f)), placeKatana(QVector3D(0.0f, 0.035f, 0.0f)), 0.016f, 0.017f, 12, 2);
        appendCylinderSegment(guard, placeKatana(QVector3D(0.0f, -0.255f, 0.0f)), placeKatana(QVector3D(0.0f, -0.238f, 0.0f)), 0.018f, 0.018f, 12, 1);

        mesh.primitives = {std::move(blade), std::move(guard), std::move(hilt)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("katana"), QStringLiteral("Japanese Katana"));
        return model;
    }

    if (k == QLatin1String("classroom_desk")) {
        model.materials = {
            makeMat("Warm_Oak", 0.85f, 0.68f, 0.45f, 0.56f, 0.42f, 0.25f, 1.0f),
            makeMat("Steel_Frame", 0.42f, 0.45f, 0.52f, 0.22f, 0.24f, 0.30f, 1.0f)
        };
        VrmPrimitive wood, steel;
        wood.materialIndex = 0; steel.materialIndex = 1;

        /* Desk wooden top & under-shelf */
        appendTransformedBox(wood, QVector3D(0.0f, 0.72f, 0.0f), QVector3D(0.32f, 0.018f, 0.22f), QQuaternion(), 0);
        appendTransformedBox(steel, QVector3D(0.0f, 0.61f, 0.0f), QVector3D(0.28f, 0.010f, 0.19f), QQuaternion(), 1);
        /* Desk legs */
        const float lx[2] = {-0.27f, 0.27f};
        const float lz[2] = {-0.17f, 0.17f};
        for (float x : lx) {
            for (float z : lz) {
                appendCylinderSegment(steel, QVector3D(x, 0.0f, z), QVector3D(x, 0.71f, z), 0.015f, 0.015f, 10, 1);
            }
            appendCylinderSegment(steel, QVector3D(x, 0.16f, -0.17f), QVector3D(x, 0.16f, 0.17f), 0.012f, 0.012f, 8, 1);
        }
        /* Companion school chair slightly pulled out on -Z */
        appendTransformedBox(wood, QVector3D(0.0f, 0.43f, -0.42f), QVector3D(0.20f, 0.015f, 0.19f), QQuaternion(), 0);
        appendTransformedBox(wood, QVector3D(0.0f, 0.72f, -0.60f), QVector3D(0.20f, 0.11f, 0.014f), QQuaternion(), 0);
        for (float x : {-0.17f, 0.17f}) {
            appendCylinderSegment(steel, QVector3D(x, 0.0f, -0.26f), QVector3D(x, 0.42f, -0.26f), 0.013f, 0.013f, 8, 1);
            appendCylinderSegment(steel, QVector3D(x, 0.0f, -0.59f), QVector3D(x, 0.80f, -0.59f), 0.013f, 0.013f, 8, 1);
        }

        mesh.primitives = {std::move(wood), std::move(steel)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("classroom_desk"), QStringLiteral("School Desk & Chair"));
        return model;
    }

    if (k == QLatin1String("rooftop_fence")) {
        model.materials = {
            makeMat("Concrete_Curb", 0.78f, 0.79f, 0.81f, 0.50f, 0.52f, 0.56f, 0.85f),
            makeMat("Galvanized_Fence", 0.54f, 0.58f, 0.64f, 0.28f, 0.31f, 0.38f, 0.40f)
        };
        VrmPrimitive concrete, metal;
        concrete.materialIndex = 0; metal.materialIndex = 1;

        /* Concrete rooftop ledge */
        appendTransformedBox(concrete, QVector3D(0.0f, 0.14f, 0.0f), QVector3D(1.85f, 0.14f, 0.14f), QQuaternion(), 0);
        /* Vertical fence posts */
        for (int i = -3; i <= 3; ++i) {
            const float x = i * 0.56f;
            appendCylinderSegment(metal, QVector3D(x, 0.28f, 0.0f), QVector3D(x, 1.62f, 0.0f), 0.018f, 0.018f, 10, 1);
        }
        /* Top & mid rails */
        appendCylinderSegment(metal, QVector3D(-1.75f, 1.60f, 0.0f), QVector3D(1.75f, 1.60f, 0.0f), 0.013f, 0.013f, 10, 1);
        appendCylinderSegment(metal, QVector3D(-1.75f, 0.94f, 0.0f), QVector3D(1.75f, 0.94f, 0.0f), 0.010f, 0.010f, 10, 1);
        appendCylinderSegment(metal, QVector3D(-1.75f, 0.32f, 0.0f), QVector3D(1.75f, 0.32f, 0.0f), 0.010f, 0.010f, 10, 1);
        /* Fine chain-link crossbars (slim v6 radius so mesh reads delicately behind characters) */
        for (int i = -6; i < 6; ++i) {
            const float x0 = i * 0.28f;
            const float x1 = (i + 1) * 0.28f;
            appendCylinderSegment(metal, QVector3D(x0, 0.34f, 0.0f), QVector3D(x1, 1.58f, 0.0f), 0.0022f, 0.0022f, 5, 1);
            appendCylinderSegment(metal, QVector3D(x1, 0.34f, 0.0f), QVector3D(x0, 1.58f, 0.0f), 0.0022f, 0.0022f, 5, 1);
        }

        mesh.primitives = {std::move(concrete), std::move(metal)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("rooftop_fence"), QStringLiteral("Rooftop Wire Fence"));
        return model;
    }

    if (k == QLatin1String("torii_gate")) {
        model.materials = {
            makeMat("Vermilion_Lacquer", 0.84f, 0.22f, 0.16f, 0.48f, 0.10f, 0.08f, 1.1f),
            makeMat("Obsidian_Trim", 0.15f, 0.16f, 0.20f, 0.06f, 0.07f, 0.10f, 1.0f),
            makeMat("Granite_Base", 0.62f, 0.63f, 0.66f, 0.35f, 0.36f, 0.40f, 1.0f)
        };
        VrmPrimitive vermilion, darkCap, stone;
        vermilion.materialIndex = 0; darkCap.materialIndex = 1; stone.materialIndex = 2;

        /* Twin granite kamebara plinths + slightly inward-canted hashira pillars */
        appendCylinderSegment(stone, QVector3D(-0.82f, 0.0f, 0.0f), QVector3D(-0.82f, 0.22f, 0.0f), 0.16f, 0.13f, 14, 2);
        appendCylinderSegment(stone, QVector3D( 0.82f, 0.0f, 0.0f), QVector3D( 0.82f, 0.22f, 0.0f), 0.16f, 0.13f, 14, 2);
        appendCylinderSegment(vermilion, QVector3D(-0.82f, 0.20f, 0.0f), QVector3D(-0.74f, 2.32f, 0.0f), 0.105f, 0.092f, 14, 0);
        appendCylinderSegment(vermilion, QVector3D( 0.82f, 0.20f, 0.0f), QVector3D( 0.74f, 2.32f, 0.0f), 0.105f, 0.092f, 14, 0);
        /* Nuki crossbeam + central gakuzuka strut + name plaque */
        appendTransformedBox(vermilion, QVector3D(0.0f, 1.88f, 0.0f), QVector3D(1.06f, 0.065f, 0.06f), QQuaternion(), 0);
        appendTransformedBox(vermilion, QVector3D(0.0f, 2.10f, 0.0f), QVector3D(0.065f, 0.20f, 0.055f), QQuaternion(), 0);
        appendTransformedBox(darkCap, QVector3D(0.0f, 2.08f, 0.065f), QVector3D(0.11f, 0.15f, 0.025f), QQuaternion(), 1);
        /* Shimaki lintel + upturned Kasagi cap beam */
        appendTransformedBox(vermilion, QVector3D(0.0f, 2.28f, 0.0f), QVector3D(1.16f, 0.065f, 0.085f), QQuaternion(), 0);
        appendTransformedBox(darkCap, QVector3D(0.0f, 2.38f, 0.0f), QVector3D(1.24f, 0.052f, 0.105f), QQuaternion(), 1);
        appendTransformedBox(darkCap, QVector3D(-1.26f, 2.41f, 0.0f), QVector3D(0.18f, 0.048f, 0.10f),
                             QQuaternion::fromEulerAngles(0.0f, 0.0f, -12.0f), 1);
        appendTransformedBox(darkCap, QVector3D( 1.26f, 2.41f, 0.0f), QVector3D(0.18f, 0.048f, 0.10f),
                             QQuaternion::fromEulerAngles(0.0f, 0.0f,  12.0f), 1);

        mesh.primitives = {std::move(vermilion), std::move(darkCap), std::move(stone)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("torii_gate"), QStringLiteral("Shrine Torii Gate"));
        return model;
    }

    if (k == QLatin1String("city_blocks")) {
        model.materials = {
            makeMat("Tower_Concrete", 0.78f, 0.80f, 0.85f, 0.45f, 0.48f, 0.56f, 1.0f),
            makeMat("Window_Band", 0.25f, 0.30f, 0.38f, 0.12f, 0.15f, 0.22f, 0.85f)
        };
        VrmPrimitive bldg, wins;
        bldg.materialIndex = 0; wins.materialIndex = 1;

        struct B { float x, z, w, h, d; };
        const B towers[5] = {
            {-1.25f, -0.40f, 0.34f, 1.35f, 0.32f},
            {-0.52f, -0.75f, 0.38f, 1.95f, 0.35f},
            { 0.18f, -0.90f, 0.44f, 2.35f, 0.40f},
            { 0.92f, -0.60f, 0.36f, 1.65f, 0.34f},
            { 1.48f, -0.30f, 0.30f, 1.12f, 0.30f}
        };
        for (const B &b : towers) {
            appendTransformedBox(bldg, QVector3D(b.x, b.h * 0.5f, b.z), QVector3D(b.w, b.h * 0.5f, b.d), QQuaternion(), 0);
            /* Horizontal manga window strips */
            for (float y = 0.25f; y < b.h - 0.18f; y += 0.24f) {
                appendTransformedBox(wins, QVector3D(b.x, y, b.z + b.d + 0.008f), QVector3D(b.w * 0.84f, 0.055f, 0.008f), QQuaternion(), 1);
            }
            /* Rooftop AC / penthouse box */
            appendTransformedBox(bldg, QVector3D(b.x - b.w * 0.25f, b.h + 0.10f, b.z), QVector3D(b.w * 0.36f, 0.10f, b.d * 0.45f), QQuaternion(), 0);
        }
        /* Water tower & antenna */
        appendCylinderSegment(wins, QVector3D(0.28f, 2.35f, -0.90f), QVector3D(0.28f, 2.78f, -0.90f), 0.025f, 0.015f, 8, 1);

        mesh.primitives = {std::move(bldg), std::move(wins)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("city_blocks"), QStringLiteral("Tokyo City Skyline"));
        return model;
    }

    if (k == QLatin1String("shrine_lantern")) {
        model.materials = {
            makeMat("Moss_Granite", 0.86f, 0.87f, 0.88f, 0.58f, 0.60f, 0.62f, 0.95f),
            makeMat("Warm_Washi", 0.99f, 0.88f, 0.62f, 0.85f, 0.64f, 0.34f, 0.4f),
            makeMat("Dark_Capstone", 0.56f, 0.58f, 0.62f, 0.30f, 0.32f, 0.36f, 0.95f)
        };
        VrmPrimitive stone, glow, cap;
        stone.materialIndex = 0; glow.materialIndex = 1; cap.materialIndex = 2;

        /* Tiered stone pedestal & hexagonal shaft */
        appendCylinderSegment(stone, QVector3D(0.0f, 0.0f, 0.0f), QVector3D(0.0f, 0.14f, 0.0f), 0.34f, 0.28f, 6, 0);
        appendCylinderSegment(stone, QVector3D(0.0f, 0.14f, 0.0f), QVector3D(0.0f, 0.96f, 0.0f), 0.13f, 0.11f, 8, 0);
        appendCylinderSegment(stone, QVector3D(0.0f, 0.96f, 0.0f), QVector3D(0.0f, 1.12f, 0.0f), 0.16f, 0.26f, 6, 0);
        /* Firebox chamber (hibukuro): paper glow + four corner mullions */
        appendCylinderSegment(glow,  QVector3D(0.0f, 1.12f, 0.0f), QVector3D(0.0f, 1.46f, 0.0f), 0.16f, 0.16f, 6, 1);
        for (int c = 0; c < 4; ++c) {
            const float a = static_cast<float>(M_PI) * 0.25f + c * static_cast<float>(M_PI) * 0.5f;
            const float px = 0.18f * std::cos(a);
            const float pz = 0.18f * std::sin(a);
            appendCylinderSegment(cap, QVector3D(px, 1.12f, pz), QVector3D(px, 1.46f, pz), 0.022f, 0.022f, 6, 2);
        }
        /* Pagoda hipped roof (kasa) + hoju jewel finial */
        appendCylinderSegment(cap, QVector3D(0.0f, 1.46f, 0.0f), QVector3D(0.0f, 1.66f, 0.0f), 0.36f, 0.11f, 6, 2);
        appendCylinderSegment(cap, QVector3D(0.0f, 1.66f, 0.0f), QVector3D(0.0f, 1.80f, 0.0f), 0.09f, 0.02f, 10, 2);

        mesh.primitives = {std::move(stone), std::move(glow), std::move(cap)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("shrine_lantern"), QStringLiteral("Stone Shrine Lantern"));
        return model;
    }

    if (k == QLatin1String("street_lamp")) {
        model.materials = {
            makeMat("Cast_Iron", 0.20f, 0.22f, 0.27f, 0.09f, 0.10f, 0.14f, 0.9f),
            makeMat("Lamp_Glass", 0.98f, 0.94f, 0.78f, 0.78f, 0.70f, 0.50f, 0.5f)
        };
        VrmPrimitive iron, bulb;
        iron.materialIndex = 0; bulb.materialIndex = 1;

        /* Fluted base plinth & tall tapered lamp pole */
        appendCylinderSegment(iron, QVector3D(0.0f, 0.0f, 0.0f), QVector3D(0.0f, 0.36f, 0.0f), 0.13f, 0.08f, 12, 0);
        appendCylinderSegment(iron, QVector3D(0.0f, 0.36f, 0.0f), QVector3D(0.0f, 2.38f, 0.0f), 0.055f, 0.036f, 12, 0);
        /* Curved gooseneck bracket extending +X */
        appendCylinderSegment(iron, QVector3D(0.0f, 2.36f, 0.0f), QVector3D(0.24f, 2.48f, 0.0f), 0.030f, 0.024f, 10, 0);
        appendCylinderSegment(iron, QVector3D(0.24f, 2.48f, 0.0f), QVector3D(0.46f, 2.40f, 0.0f), 0.024f, 0.020f, 10, 0);
        /* Lantern hood + glowing globe */
        appendCylinderSegment(iron, QVector3D(0.46f, 2.40f, 0.0f), QVector3D(0.46f, 2.28f, 0.0f), 0.05f, 0.16f, 12, 0);
        appendCylinderSegment(bulb, QVector3D(0.46f, 2.28f, 0.0f), QVector3D(0.46f, 2.04f, 0.0f), 0.11f, 0.08f, 12, 1);

        mesh.primitives = {std::move(iron), std::move(bulb)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("street_lamp"), QStringLiteral("Urban Street Lamp"));
        return model;
    }

    if (k == QLatin1String("cafe_table")) {
        model.materials = {
            makeMat("Bistro_Walnut", 0.56f, 0.36f, 0.22f, 0.28f, 0.16f, 0.10f, 1.0f),
            makeMat("Bistro_Iron", 0.20f, 0.21f, 0.25f, 0.10f, 0.11f, 0.14f, 0.85f),
            makeMat("Porcelain_Cup", 0.96f, 0.96f, 0.95f, 0.72f, 0.72f, 0.75f, 0.65f)
        };
        VrmPrimitive wood, iron, cup;
        wood.materialIndex = 0; iron.materialIndex = 1; cup.materialIndex = 2;

        /* Round tabletop + pedestal column + cross foot */
        appendCylinderSegment(wood, QVector3D(0.0f, 0.73f, 0.0f), QVector3D(0.0f, 0.77f, 0.0f), 0.42f, 0.42f, 20, 0);
        appendCylinderSegment(iron, QVector3D(0.0f, 0.06f, 0.0f), QVector3D(0.0f, 0.73f, 0.0f), 0.042f, 0.036f, 10, 1);
        appendTransformedBox(iron, QVector3D(0.0f, 0.03f, 0.0f), QVector3D(0.28f, 0.025f, 0.04f), QQuaternion(), 1);
        appendTransformedBox(iron, QVector3D(0.0f, 0.03f, 0.0f), QVector3D(0.04f, 0.025f, 0.28f), QQuaternion(), 1);
        /* Two coffee mugs on the table */
        appendCylinderSegment(cup, QVector3D(-0.15f, 0.77f,  0.08f), QVector3D(-0.15f, 0.87f,  0.08f), 0.045f, 0.050f, 12, 2);
        appendCylinderSegment(cup, QVector3D( 0.16f, 0.77f, -0.07f), QVector3D( 0.16f, 0.87f, -0.07f), 0.045f, 0.050f, 12, 2);
        /* Companion bistro chairs on -X and +X */
        for (float sx : {-1.0f, 1.0f}) {
            const float cx = sx * 0.62f;
            appendCylinderSegment(wood, QVector3D(cx, 0.44f, 0.0f), QVector3D(cx, 0.47f, 0.0f), 0.20f, 0.20f, 14, 0);
            appendTransformedBox(wood, QVector3D(cx + sx * 0.17f, 0.72f, 0.0f), QVector3D(0.018f, 0.16f, 0.15f), QQuaternion(), 0);
            for (float z : {-0.13f, 0.13f}) {
                appendCylinderSegment(iron, QVector3D(cx - sx * 0.13f, 0.0f, z), QVector3D(cx - sx * 0.13f, 0.44f, z), 0.014f, 0.014f, 8, 1);
                appendCylinderSegment(iron, QVector3D(cx + sx * 0.15f, 0.0f, z), QVector3D(cx + sx * 0.15f, 0.88f, z), 0.014f, 0.014f, 8, 1);
            }
        }

        mesh.primitives = {std::move(wood), std::move(iron), std::move(cup)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("cafe_table"), QStringLiteral("Manga Cafe Table"));
        return model;
    }

    if (k == QLatin1String("cyber_arch")) {
        model.materials = {
            makeMat("Alloy_Dark", 0.22f, 0.25f, 0.32f, 0.10f, 0.12f, 0.18f, 1.0f),
            makeMat("Cyber_Trim", 0.86f, 0.24f, 0.20f, 0.56f, 0.12f, 0.10f, 0.6f),
            makeMat("Cyber_Cyan", 0.25f, 0.84f, 0.92f, 0.12f, 0.48f, 0.62f, 0.5f)
        };
        VrmPrimitive alloy, crimson, cyan;
        alloy.materialIndex = 0; crimson.materialIndex = 1; cyan.materialIndex = 2;

        /* Stepped floor threshold deck */
        appendTransformedBox(alloy, QVector3D(0.0f, 0.04f, 0.0f), QVector3D(1.38f, 0.04f, 0.42f), QQuaternion(), 0);
        appendTransformedBox(cyan,  QVector3D(0.0f, 0.082f, 0.36f), QVector3D(1.18f, 0.01f, 0.025f), QQuaternion(), 2);
        /* Chamfered twin canted gateway pylons */
        appendTransformedBox(alloy, QVector3D(-1.02f, 1.18f, 0.0f), QVector3D(0.18f, 1.16f, 0.24f),
                             QQuaternion::fromEulerAngles(0.0f, 0.0f, -6.0f), 0);
        appendTransformedBox(alloy, QVector3D( 1.02f, 1.18f, 0.0f), QVector3D(0.18f, 1.16f, 0.24f),
                             QQuaternion::fromEulerAngles(0.0f, 0.0f,  6.0f), 0);
        /* Glowing crimson & cyan vertical strip conduits */
        appendTransformedBox(crimson, QVector3D(-0.84f, 1.18f, 0.22f), QVector3D(0.025f, 0.95f, 0.025f),
                             QQuaternion::fromEulerAngles(0.0f, 0.0f, -6.0f), 1);
        appendTransformedBox(crimson, QVector3D( 0.84f, 1.18f, 0.22f), QVector3D(0.025f, 0.95f, 0.025f),
                             QQuaternion::fromEulerAngles(0.0f, 0.0f,  6.0f), 1);
        /* Heavy angled upper header beam */
        appendTransformedBox(alloy, QVector3D(0.0f, 2.38f, 0.0f), QVector3D(1.26f, 0.16f, 0.26f), QQuaternion(), 0);
        appendTransformedBox(cyan,  QVector3D(0.0f, 2.24f, 0.25f), QVector3D(0.88f, 0.025f, 0.025f), QQuaternion(), 2);

        mesh.primitives = {std::move(alloy), std::move(crimson), std::move(cyan)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("cyber_arch"), QStringLiteral("Sci-Fi Cyber Arch"));
        return model;
    }

    /* Default: manga_pedestal */
    model.materials = {
        makeMat("Marble_Stone", 0.88f, 0.88f, 0.90f, 0.58f, 0.60f, 0.66f, 1.0f),
        makeMat("Accent_Trim", 0.80f, 0.22f, 0.20f, 0.46f, 0.10f, 0.10f, 1.0f)
    };
    VrmPrimitive stone, trim;
    stone.materialIndex = 0; trim.materialIndex = 1;
    appendCylinderSegment(stone, QVector3D(0.0f, 0.0f, 0.0f), QVector3D(0.0f, 0.12f, 0.0f), 0.85f, 0.82f, 24, 0);
    appendCylinderSegment(stone, QVector3D(0.0f, 0.12f, 0.0f), QVector3D(0.0f, 0.26f, 0.0f), 0.66f, 0.64f, 24, 0);
    appendCylinderSegment(trim,  QVector3D(0.0f, 0.26f, 0.0f), QVector3D(0.0f, 0.30f, 0.0f), 0.66f, 0.66f, 24, 1);
    for (int c = 0; c < 4; ++c) {
        const float a = static_cast<float>(M_PI) * 0.25f + c * static_cast<float>(M_PI) * 0.5f;
        const float px = 0.68f * std::cos(a);
        const float pz = 0.68f * std::sin(a);
        appendTransformedBox(stone, QVector3D(px, 0.45f, pz), QVector3D(0.08f, 0.45f, 0.08f), QQuaternion(), 0);
    }

    mesh.primitives = {std::move(stone), std::move(trim)};
    model.meshes.push_back(std::move(mesh));
    finalizePropModel(model, QStringLiteral("manga_pedestal"), QStringLiteral("Studio Stage Pedestal"));
    return model;
}

QStringList StagePropFactory::availableStageSetKeys()
{
    return {
        QStringLiteral("tokyo_rooftop"),
        QStringLiteral("rainy_alley"),
        QStringLiteral("highschool_classroom"),
        QStringLiteral("shrine_courtyard"),
        QStringLiteral("detective_office"),
        QStringLiteral("dojo_hall")
    };
}

QString StagePropFactory::displayNameForSetKey(const QString &setKey)
{
    const QString k = setKey.trimmed().toLower();
    if (k == QLatin1String("tokyo_rooftop"))        return QStringLiteral("Tokyo School Rooftop");
    if (k == QLatin1String("rainy_alley"))          return QStringLiteral("Rainy Tokyo Alley");
    if (k == QLatin1String("highschool_classroom")) return QStringLiteral("Highschool Classroom");
    if (k == QLatin1String("shrine_courtyard"))     return QStringLiteral("Shrine Courtyard");
    if (k == QLatin1String("detective_office"))     return QStringLiteral("Detective Noir Office");
    if (k == QLatin1String("dojo_hall"))            return QStringLiteral("Traditional Dojo Hall");
    return setKey;
}

VrmModel StagePropFactory::createStageSet(const QString &setKey)
{
    const QString k = setKey.trimmed().toLower();
    VrmModel model;
    VrmMesh mesh;
    mesh.name = QStringLiteral("StageSet_%1").arg(k);

    auto addBox = [](VrmPrimitive &pr, float cx, float cy, float cz, float hx, float hy, float hz, int matId, const QQuaternion &rot = QQuaternion()) {
        appendTransformedBox(pr, QVector3D(cx, cy, cz), QVector3D(hx, hy, hz), rot, matId);
    };
    auto addCyl = [](VrmPrimitive &pr, float x0, float y0, float z0, float x1, float y1, float z1, float r0, float r1, int segs, int matId) {
        appendCylinderSegment(pr, QVector3D(x0, y0, z0), QVector3D(x1, y1, z1), r0, r1, segs, matId);
    };

    if (k == QLatin1String("tokyo_rooftop")) {
        model.materials = {
            makeMat("Concrete_Light", 0.78f, 0.79f, 0.82f, 0.50f, 0.52f, 0.56f, 0.85f),
            makeMat("Steel_Dark",     0.28f, 0.30f, 0.35f, 0.14f, 0.16f, 0.20f, 0.55f),
            makeMat("Building_Mid",   0.52f, 0.56f, 0.64f, 0.28f, 0.30f, 0.38f, 0.60f),
            makeMat("Window_Glass",   0.20f, 0.24f, 0.32f, 0.10f, 0.12f, 0.18f, 0.45f)
        };
        VrmPrimitive conc, steel, bldg, win;
        conc.materialIndex = 0; steel.materialIndex = 1; bldg.materialIndex = 2; win.materialIndex = 3;

        /* Roof slab + rear parapet wall */
        addBox(conc, 0.0f, -0.05f, -0.8f, 3.8f, 0.05f, 2.8f, 0);
        addBox(conc, 0.0f, 0.48f, -1.85f, 3.8f, 0.48f, 0.12f, 0);
        addBox(conc, 0.0f, 0.99f, -1.85f, 3.85f, 0.04f, 0.16f, 0); // Parapet cap

        /* Tall chain-link safety fence (posts + rails + diagonal top arms + criss-cross bars) */
        for (int i = -4; i <= 4; ++i) {
            const float px = i * 0.86f;
            addCyl(steel, px, 0.98f, -1.85f, px, 2.48f, -1.85f, 0.024f, 0.024f, 8, 1);
            addCyl(steel, px, 2.48f, -1.85f, px, 2.74f, -1.62f, 0.016f, 0.016f, 6, 1);
        }
        for (float ry : {1.08f, 1.72f, 2.46f}) {
            addCyl(steel, -3.55f, ry, -1.85f, 3.55f, ry, -1.85f, 0.018f, 0.018f, 8, 1);
        }
        for (int i = -10; i < 10; ++i) {
            const float x0 = i * 0.34f;
            addCyl(steel, x0, 1.02f, -1.85f, x0 + 0.68f, 2.46f, -1.85f, 0.0022f, 0.0022f, 5, 1);
            addCyl(steel, x0 + 0.68f, 1.02f, -1.85f, x0, 2.46f, -1.85f, 0.0022f, 0.0022f, 5, 1);
        }
        /* Parapet safety handrail bar */
        addCyl(steel, -3.55f, 1.06f, -1.78f, 3.55f, 1.06f, -1.78f, 0.012f, 0.012f, 6, 1);

        /* Stairwell penthouse door (left) + cylindrical water tower (right) + access ladder + AC unit */
        addBox(conc, -2.55f, 1.25f, -2.55f, 0.95f, 1.25f, 0.72f, 0);
        addBox(steel, -2.35f, 1.05f, -1.82f, 0.42f, 0.95f, 0.04f, 1);
        addCyl(bldg, 2.35f, 1.50f, -2.65f, 2.35f, 2.75f, -2.65f, 0.56f, 0.56f, 16, 2);
        addCyl(bldg, 2.35f, 2.75f, -2.65f, 2.35f, 3.12f, -2.65f, 0.60f, 0.06f, 16, 2);
        for (float lx : {1.98f, 2.72f}) {
            for (float lz : {-2.32f, -2.98f}) {
                addCyl(steel, lx, 0.0f, lz, lx, 1.52f, lz, 0.04f, 0.04f, 8, 1);
            }
        }
        /* Water tower access ladder */
        addCyl(steel, 1.72f, 0.0f, -2.42f, 1.72f, 2.72f, -2.42f, 0.014f, 0.014f, 6, 1);
        addCyl(steel, 1.94f, 0.0f, -2.42f, 1.94f, 2.72f, -2.42f, 0.014f, 0.014f, 6, 1);
        for (float ly = 0.25f; ly <= 2.65f; ly += 0.28f) {
            addCyl(steel, 1.72f, ly, -2.42f, 1.94f, ly, -2.42f, 0.010f, 0.010f, 5, 1);
        }
        addBox(conc, 1.35f, 0.45f, -2.25f, 0.34f, 0.42f, 0.24f, 0);
        addCyl(steel, 1.35f, 0.48f, -2.01f, 1.35f, 0.48f, -1.96f, 0.22f, 0.22f, 14, 1);

        /* Distant Tokyo skyscraper skyline silhouettes (z = -5.2) + spire antennas */
        struct Tower { float x, h, w; };
        const Tower towers[7] = {
            {-3.4f, 4.6f, 0.58f}, {-2.1f, 6.2f, 0.52f}, {-0.95f, 5.1f, 0.48f},
            {0.15f, 7.2f, 0.62f}, {1.35f, 4.9f, 0.50f}, {2.55f, 6.0f, 0.56f}, {3.75f, 4.4f, 0.52f}
        };
        for (const Tower &t : towers) {
            addBox(bldg, t.x, t.h * 0.5f - 1.2f, -5.2f, t.w, t.h * 0.5f, 0.45f, 2);
            for (float wy = 0.8f; wy < t.h - 1.6f; wy += 0.72f) {
                addBox(win, t.x, wy, -4.74f, t.w * 0.82f, 0.14f, 0.02f, 3);
            }
        }
        /* Rooftop antenna spires on the two tallest skyscrapers */
        addCyl(steel,  0.15f, 6.0f, -5.2f,  0.15f, 7.95f, -5.2f, 0.032f, 0.008f, 6, 1);
        addCyl(steel, -2.10f, 5.0f, -5.2f, -2.10f, 6.65f, -5.2f, 0.028f, 0.008f, 6, 1);

        mesh.primitives = {std::move(conc), std::move(steel), std::move(bldg), std::move(win)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("set_tokyo_rooftop"), QStringLiteral("Tokyo School Rooftop"));
        return model;
    }

    if (k == QLatin1String("rainy_alley")) {
        model.materials = {
            makeMat("Wet_Asphalt",    0.26f, 0.28f, 0.33f, 0.12f, 0.14f, 0.18f, 0.80f),
            makeMat("Concrete_Wall",  0.62f, 0.64f, 0.68f, 0.34f, 0.36f, 0.42f, 0.85f),
            makeMat("Neon_Sign",      0.92f, 0.94f, 0.98f, 0.65f, 0.70f, 0.78f, 0.65f),
            makeMat("Alley_Metal",    0.20f, 0.22f, 0.26f, 0.08f, 0.10f, 0.14f, 0.65f)
        };
        VrmPrimitive road, wall, sign, metal;
        road.materialIndex = 0; wall.materialIndex = 1; sign.materialIndex = 2; metal.materialIndex = 3;

        /* Alley asphalt deck + back fog block wall */
        addBox(road, 0.0f, -0.05f, -1.8f, 2.2f, 0.05f, 3.8f, 0);
        addBox(wall, 0.0f, 2.4f, -4.9f, 2.4f, 2.4f, 0.18f, 1);

        /* Left & right flanking concrete building walls */
        addBox(wall, -2.05f, 2.4f, -1.8f, 0.22f, 2.4f, 3.6f, 1);
        addBox(wall,  2.05f, 2.4f, -1.8f, 0.22f, 2.4f, 3.6f, 1);

        /* Framed apartment windows + projecting AC units + drainage pipes */
        for (float z : {-1.2f, -2.7f, -4.0f}) {
            addBox(metal, -1.81f, 2.4f, z, 0.04f, 0.52f, 0.42f, 3);
            addBox(metal,  1.81f, 2.4f, z, 0.04f, 0.52f, 0.42f, 3);
            addBox(wall,  -1.66f, 1.55f, z + 0.55f, 0.16f, 0.24f, 0.34f, 1);
            addBox(metal,  1.66f, 1.55f, z - 0.45f, 0.16f, 0.24f, 0.34f, 3);
        }
        addCyl(metal, -1.78f, 0.0f, -2.1f, -1.78f, 4.4f, -2.1f, 0.04f, 0.04f, 8, 3);
        addCyl(metal,  1.78f, 0.0f, -1.5f,  1.78f, 4.4f, -1.5f, 0.04f, 0.04f, 8, 3);

        /* Glowing Japanese vending machine (left) w/ drink rows & coin panel + protruding vertical signs */
        addBox(metal, -1.48f, 0.92f, -1.85f, 0.30f, 0.92f, 0.44f, 3);
        addBox(sign,  -1.17f, 1.18f, -1.85f, 0.02f, 0.48f, 0.36f, 2);
        for (float dy : {0.98f, 1.18f, 1.38f}) {
            addBox(metal, -1.145f, dy, -1.85f, 0.008f, 0.022f, 0.32f, 3);
        }
        addBox(metal, -1.15f, 0.42f, -1.85f, 0.02f, 0.12f, 0.30f, 3); // Pickup slot
        addBox(sign,  -1.48f, 3.05f, -2.55f, 0.28f, 0.72f, 0.08f, 2);
        addBox(sign,   1.48f, 2.75f, -2.15f, 0.26f, 0.62f, 0.08f, 2);
        /* Hanging izakaya lanterns + wet pavement reflection strips */
        addBox(metal, -1.52f, 2.38f, -1.05f, 0.22f, 0.02f, 0.02f, 3);
        addBox(sign,  -1.36f, 2.18f, -1.05f, 0.11f, 0.18f, 0.11f, 2);
        addBox(metal,  1.52f, 2.48f, -1.35f, 0.22f, 0.02f, 0.02f, 3);
        addBox(sign,   1.36f, 2.28f, -1.35f, 0.11f, 0.18f, 0.11f, 2);
        addBox(sign,  -0.45f, 0.004f, -1.45f, 0.18f, 0.003f, 0.85f, 2);
        addBox(sign,   0.35f, 0.004f, -2.85f, 0.14f, 0.003f, 0.95f, 2);

        /* Utility pole + crossarm + overhead power lines */
        addCyl(metal, 1.38f, 0.0f, -2.6f, 1.38f, 4.6f, -2.6f, 0.10f, 0.075f, 10, 3);
        addBox(metal, 1.02f, 3.75f, -2.6f, 0.65f, 0.05f, 0.05f, 3);
        addCyl(metal, -1.85f, 3.75f, -2.6f, 1.65f, 3.75f, -2.6f, 0.012f, 0.012f, 5, 3);
        addCyl(metal, -1.85f, 3.48f, -1.9f, 1.65f, 3.68f, -2.6f, 0.010f, 0.010f, 5, 3);

        mesh.primitives = {std::move(road), std::move(wall), std::move(sign), std::move(metal)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("set_rainy_alley"), QStringLiteral("Rainy Tokyo Alley"));
        return model;
    }

    if (k == QLatin1String("highschool_classroom")) {
        model.materials = {
            makeMat("Wood_Desk",      0.70f, 0.52f, 0.34f, 0.42f, 0.28f, 0.16f, 0.85f),
            makeMat("Plaster_Wall",   0.92f, 0.91f, 0.87f, 0.66f, 0.64f, 0.60f, 0.70f),
            makeMat("Chalkboard",     0.22f, 0.34f, 0.27f, 0.12f, 0.20f, 0.16f, 0.80f),
            makeMat("Classroom_Steel",0.32f, 0.34f, 0.38f, 0.16f, 0.18f, 0.22f, 0.60f)
        };
        VrmPrimitive wood, wall, board, steel;
        wood.materialIndex = 0; wall.materialIndex = 1; board.materialIndex = 2; steel.materialIndex = 3;

        /* Floor + front chalkboard wall + right wall */
        addBox(wood, 0.0f, -0.05f, -1.2f, 3.4f, 0.05f, 3.2f, 0);
        addBox(wall, 0.0f, 1.85f, -2.85f, 3.4f, 1.85f, 0.12f, 1);
        addBox(wall, 2.85f, 1.85f, -1.2f, 0.12f, 1.85f, 2.8f, 1);
        addBox(board, 0.0f, 1.55f, -2.71f, 1.85f, 0.68f, 0.03f, 2);
        addBox(wood,  0.0f, 0.86f, -2.66f, 1.88f, 0.04f, 0.08f, 0);
        addCyl(steel, 0.0f, 2.62f, -2.70f, 0.0f, 2.62f, -2.64f, 0.20f, 0.20f, 16, 3); // Wall clock
        addBox(wood,  0.0f, 0.50f, -2.18f, 0.52f, 0.50f, 0.28f, 0); // Podium

        /* Left mullioned classroom window wall */
        addBox(wall, -2.75f, 0.48f, -1.2f, 0.12f, 0.48f, 2.8f, 1);
        addBox(wall, -2.75f, 3.20f, -1.2f, 0.12f, 0.55f, 2.8f, 1);
        for (float z : {-2.6f, -1.35f, -0.10f, 1.15f}) {
            addBox(steel, -2.75f, 1.85f, z, 0.08f, 0.92f, 0.06f, 3);
        }
        addBox(steel, -2.75f, 1.85f, -1.2f, 0.04f, 0.04f, 2.8f, 3);

        /* 2x2 student desks & chairs placed clearly behind z=-0.9 so center stage stays open */
        for (float dx : {-1.45f, 1.45f}) {
            for (float dz : {-1.15f, -2.05f}) {
                addBox(wood, dx, 0.72f, dz, 0.34f, 0.025f, 0.24f, 0);
                for (float lx : {-0.28f, 0.28f}) {
                    for (float lz : {-0.18f, 0.18f}) {
                        addCyl(steel, dx + lx, 0.0f, dz + lz, dx + lx, 0.71f, dz + lz, 0.015f, 0.015f, 6, 3);
                    }
                }
                addBox(wood, dx, 0.43f, dz + 0.38f, 0.20f, 0.02f, 0.18f, 0);
                addBox(wood, dx, 0.70f, dz + 0.54f, 0.20f, 0.14f, 0.02f, 0);
            }
        }

        mesh.primitives = {std::move(wood), std::move(wall), std::move(board), std::move(steel)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("set_highschool_classroom"), QStringLiteral("Highschool Classroom"));
        return model;
    }

    if (k == QLatin1String("shrine_courtyard")) {
        model.materials = {
            makeMat("Torii_Vermilion", 0.84f, 0.22f, 0.18f, 0.50f, 0.10f, 0.08f, 0.90f),
            makeMat("Shrine_Stone",    0.72f, 0.71f, 0.68f, 0.40f, 0.40f, 0.42f, 0.85f),
            makeMat("Cedar_Dark",      0.34f, 0.24f, 0.18f, 0.18f, 0.12f, 0.08f, 0.85f),
            makeMat("Lantern_Glow",    0.98f, 0.94f, 0.84f, 0.76f, 0.72f, 0.64f, 0.50f)
        };
        VrmPrimitive verm, stone, cedar, glow;
        verm.materialIndex = 0; stone.materialIndex = 1; cedar.materialIndex = 2; glow.materialIndex = 3;

        /* Stone courtyard pavement + steps */
        addBox(stone, 0.0f, -0.05f, -1.6f, 3.6f, 0.05f, 3.6f, 1);
        addBox(stone, 0.0f, 0.08f, -2.9f, 2.2f, 0.08f, 0.75f, 1);

        /* Grand Vermilion Torii gate */
        addCyl(stone, -1.05f, 0.0f, -2.05f, -1.05f, 0.30f, -2.05f, 0.18f, 0.16f, 12, 1);
        addCyl(stone,  1.05f, 0.0f, -2.05f,  1.05f, 0.30f, -2.05f, 0.18f, 0.16f, 12, 1);
        addCyl(verm,  -1.05f, 0.30f, -2.05f, -1.05f, 2.65f, -2.05f, 0.12f, 0.105f, 14, 0);
        addCyl(verm,   1.05f, 0.30f, -2.05f,  1.05f, 2.65f, -2.05f, 0.12f, 0.105f, 14, 0);
        addBox(verm,   0.0f, 2.28f, -2.05f, 1.48f, 0.10f, 0.10f, 0);
        addBox(verm,   0.0f, 2.74f, -2.05f, 1.72f, 0.13f, 0.15f, 0);
        addBox(cedar,  0.0f, 2.86f, -2.05f, 1.78f, 0.05f, 0.17f, 2);
        addBox(cedar,  0.0f, 2.52f, -2.05f, 0.18f, 0.24f, 0.08f, 2);

        /* Twin stone Toro lanterns */
        for (float sx : {-1.55f, 1.55f}) {
            addCyl(stone, sx, 0.0f, -1.55f, sx, 0.22f, -1.55f, 0.26f, 0.22f, 8, 1);
            addCyl(stone, sx, 0.22f, -1.55f, sx, 1.05f, -1.55f, 0.10f, 0.09f, 8, 1);
            addBox(glow,  sx, 1.24f, -1.55f, 0.14f, 0.16f, 0.14f, 3);
            addCyl(stone, sx, 1.40f, -1.55f, sx, 1.68f, -1.55f, 0.34f, 0.06f, 8, 1);
        }

        /* Distant wooden shrine facade + eaves */
        addBox(cedar, 0.0f, 1.35f, -3.75f, 2.4f, 1.25f, 0.25f, 2);
        addBox(cedar, 0.0f, 2.72f, -3.55f, 2.8f, 0.16f, 0.85f, 2);
        for (float fx = -2.4f; fx <= 2.4f; fx += 0.96f) {
            if (std::abs(fx) < 1.2f) continue;
            addBox(verm, fx, 0.55f, -1.85f, 0.05f, 0.55f, 0.05f, 0);
        }

        mesh.primitives = {std::move(verm), std::move(stone), std::move(cedar), std::move(glow)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("set_shrine_courtyard"), QStringLiteral("Shrine Courtyard"));
        return model;
    }

    if (k == QLatin1String("detective_office")) {
        model.materials = {
            makeMat("Mahogany_Wood",  0.34f, 0.22f, 0.16f, 0.16f, 0.10f, 0.08f, 0.85f),
            makeMat("Office_Plaster", 0.72f, 0.70f, 0.66f, 0.40f, 0.38f, 0.36f, 0.75f),
            makeMat("Noir_Window",    0.94f, 0.95f, 0.98f, 0.76f, 0.78f, 0.84f, 0.35f),
            makeMat("Blind_Slats",    0.20f, 0.22f, 0.26f, 0.08f, 0.10f, 0.14f, 0.65f)
        };
        VrmPrimitive wood, wall, win, blind;
        wood.materialIndex = 0; wall.materialIndex = 1; win.materialIndex = 2; blind.materialIndex = 3;

        /* Dark wood floor + rear wall flanks */
        addBox(wood, 0.0f, -0.05f, -1.0f, 3.2f, 0.05f, 2.8f, 0);
        addBox(wall, -2.0f, 1.75f, -2.45f, 1.15f, 1.75f, 0.12f, 1);
        addBox(wall,  2.0f, 1.75f, -2.45f, 1.15f, 1.75f, 0.12f, 1);
        addBox(wall,  0.0f, 0.45f, -2.45f, 1.05f, 0.45f, 0.12f, 1);
        addBox(wall,  0.0f, 3.05f, -2.45f, 1.05f, 0.45f, 0.12f, 1);
        /* Bright backlit window + 16 REAL 3D horizontal Venetian blind slats */
        addBox(win, 0.0f, 1.75f, -2.52f, 0.96f, 0.92f, 0.02f, 2);
        for (int b = 0; b < 16; ++b) {
            const float by = 0.96f + b * 0.105f;
            addBox(blind, 0.0f, by, -2.38f, 0.95f, 0.012f, 0.06f, 3,
                   QQuaternion::fromEulerAngles(28.0f, 0.0f, 0.0f));
        }

        /* Mahogany detective desk + lamp + case folders (right) */
        addBox(wood, 1.35f, 0.72f, -1.45f, 0.72f, 0.04f, 0.38f, 0);
        addBox(wood, 0.85f, 0.36f, -1.45f, 0.16f, 0.36f, 0.34f, 0);
        addBox(wood, 1.85f, 0.36f, -1.45f, 0.16f, 0.36f, 0.34f, 0);
        addCyl(blind, 1.65f, 0.76f, -1.52f, 1.65f, 1.08f, -1.52f, 0.04f, 0.02f, 8, 3);
        addBox(win, 1.58f, 1.06f, -1.52f, 0.16f, 0.07f, 0.09f, 2);
        addBox(win, 1.12f, 0.79f, -1.42f, 0.16f, 0.03f, 0.22f, 2);
        /* Coffee mug + stacked case folder tray on detective desk */
        addCyl(win, 0.90f, 0.76f, -1.32f, 0.90f, 0.87f, -1.32f, 0.042f, 0.044f, 10, 2);
        addBox(blind, 1.32f, 0.79f, -1.55f, 0.15f, 0.035f, 0.18f, 3);
        addBox(win,   1.32f, 0.835f, -1.55f, 0.14f, 0.015f, 0.17f, 2);

        /* Hanging ceiling pendant lamp above center-right desk */
        addCyl(blind, 0.85f, 2.48f, -1.35f, 0.85f, 3.35f, -1.35f, 0.012f, 0.012f, 6, 3);
        addCyl(blind, 0.85f, 2.34f, -1.35f, 0.85f, 2.50f, -1.35f, 0.24f, 0.06f, 14, 3);
        addCyl(win,   0.85f, 2.32f, -1.35f, 0.85f, 2.36f, -1.35f, 0.07f, 0.07f, 10, 2);

        /* Tall bookshelf (left) + evidence corkboard w/ pinned photo cards & red detective strings */
        addBox(wood, -2.15f, 1.15f, -2.15f, 0.52f, 1.15f, 0.24f, 0);
        for (float sy : {0.45f, 0.90f, 1.35f, 1.80f}) {
            addBox(blind, -2.15f, sy, -2.02f, 0.44f, 0.14f, 0.14f, 3);
        }
        addBox(wood, -1.35f, 1.72f, -2.30f, 0.48f, 0.34f, 0.03f, 0);
        addBox(win,  -1.35f, 1.72f, -2.26f, 0.42f, 0.28f, 0.01f, 2);
        addBox(blind, -1.62f, 1.84f, -2.245f, 0.08f, 0.065f, 0.008f, 3);
        addBox(blind, -1.32f, 1.80f, -2.245f, 0.09f, 0.068f, 0.008f, 3);
        addBox(blind, -1.08f, 1.62f, -2.245f, 0.08f, 0.065f, 0.008f, 3);
        addBox(blind, -1.52f, 1.58f, -2.245f, 0.09f, 0.060f, 0.008f, 3);
        addCyl(blind, -1.62f, 1.84f, -2.238f, -1.32f, 1.80f, -2.238f, 0.005f, 0.005f, 5, 3);
        addCyl(blind, -1.32f, 1.80f, -2.238f, -1.08f, 1.62f, -2.238f, 0.005f, 0.005f, 5, 3);
        addCyl(blind, -1.52f, 1.58f, -2.238f, -1.32f, 1.80f, -2.238f, 0.005f, 0.005f, 5, 3);

        mesh.primitives = {std::move(wood), std::move(wall), std::move(win), std::move(blind)};
        model.meshes.push_back(std::move(mesh));
        finalizePropModel(model, QStringLiteral("set_detective_office"), QStringLiteral("Detective Noir Office"));
        return model;
    }

    /* Default: dojo_hall */
    model.materials = {
        makeMat("Tatami_Straw",   0.78f, 0.76f, 0.60f, 0.48f, 0.46f, 0.36f, 0.80f),
        makeMat("Shoji_Paper",    0.96f, 0.95f, 0.90f, 0.74f, 0.72f, 0.68f, 0.45f),
        makeMat("Cedar_Timber",   0.38f, 0.26f, 0.17f, 0.20f, 0.12f, 0.08f, 0.85f),
        makeMat("Steel_Rack",     0.22f, 0.24f, 0.28f, 0.10f, 0.12f, 0.16f, 0.65f)
    };
    VrmPrimitive tatami, shoji, cedar, steel;
    tatami.materialIndex = 0; shoji.materialIndex = 1; cedar.materialIndex = 2; steel.materialIndex = 3;

    /* Tatami mat floor + dark border strips */
    addBox(tatami, 0.0f, -0.05f, -1.2f, 3.6f, 0.05f, 3.2f, 0);
    for (float tx = -2.4f; tx <= 2.4f; tx += 1.2f) {
        addBox(cedar, tx, 0.004f, -1.2f, 0.025f, 0.006f, 3.2f, 2);
    }
    for (float tz : {-2.6f, -1.4f, -0.2f}) {
        addBox(cedar, 0.0f, 0.004f, tz, 3.6f, 0.006f, 0.025f, 2);
    }

    /* Rear shoji lattice screens + heavy exposed cedar columns & beam */
    addBox(shoji, 0.0f, 1.35f, -2.65f, 3.4f, 1.35f, 0.04f, 1);
    for (float sx = -3.0f; sx <= 3.0f; sx += 0.50f) {
        addBox(cedar, sx, 1.35f, -2.60f, 0.02f, 1.35f, 0.03f, 2);
    }
    for (float sy : {0.45f, 0.90f, 1.35f, 1.80f, 2.25f}) {
        addBox(cedar, 0.0f, sy, -2.60f, 3.4f, 0.02f, 0.03f, 2);
    }
    for (float px : {-2.6f, -0.95f, 0.95f, 2.6f}) {
        addBox(cedar, px, 1.55f, -2.55f, 0.10f, 1.55f, 0.10f, 2);
    }
    addBox(cedar, 0.0f, 2.75f, -2.55f, 3.6f, 0.14f, 0.16f, 2);

    /* Dual-katana display rack in back alcove */
    addBox(cedar, 0.0f, 0.28f, -2.25f, 0.36f, 0.28f, 0.12f, 2);
    addCyl(steel, -0.45f, 0.42f, -2.20f, 0.45f, 0.42f, -2.20f, 0.02f, 0.015f, 8, 3);
    addCyl(steel, -0.38f, 0.60f, -2.20f, 0.38f, 0.60f, -2.20f, 0.018f, 0.014f, 8, 3);

    mesh.primitives = {std::move(tatami), std::move(shoji), std::move(cedar), std::move(steel)};
    model.meshes.push_back(std::move(mesh));
    finalizePropModel(model, QStringLiteral("set_dojo_hall"), QStringLiteral("Traditional Dojo Hall"));
    return model;
}

} // namespace Render3D
