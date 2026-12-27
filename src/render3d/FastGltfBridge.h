#pragma once

#include <QByteArray>
#include <QString>
#include <cstddef>

namespace Render3D
{

struct FastGltfInspection
{
    bool valid = false;
    QString error;
    int meshCount = 0;
    int primitiveCount = 0;
    int nodeCount = 0;
    int skinCount = 0;
    int materialCount = 0;
    int textureCount = 0;
    size_t totalVertices = 0;
    size_t totalIndices = 0;
    bool hasVrm0Extension = false;
    bool hasVrm1Extension = false;
    double parseMs = 0.0;
};

struct FastGltfBenchmarkResult
{
    bool valid = false;
    double fastgltfMs = 0.0;
    double legacyQtJsonMs = 0.0;
    double speedupX = 1.0;
    size_t glbBytes = 0;
    size_t vertices = 0;
    double throughputMBs = 0.0;
};

/* Wave 37B: Ultra-fast SIMD glTF 2.0 / VRM binary inspection & ingestion benchmark
 * powered by spnda/fastgltf + simdjson + simdutf. */
class FastGltfBridge
{
public:
    static FastGltfInspection inspectGlbMemory(const QByteArray &glbBytes);
    static FastGltfBenchmarkResult benchmarkAgainstLegacyLoader(const QByteArray &glbBytes, int iterations = 15);
};

} // namespace Render3D
