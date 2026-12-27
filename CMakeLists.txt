cmake_minimum_required(VERSION 3.27)

project(MangaStudioNative VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.6 REQUIRED COMPONENTS Core Gui GuiPrivate Widgets PrintSupport)

qt_standard_project_setup()

# --- Vendored Wave 2 Third-Party Libraries (isolated from first-party /W4) ---
add_library(clipper2_bundled STATIC
    third_party/clipper2/CPP/Clipper2Lib/src/clipper.engine.cpp
    third_party/clipper2/CPP/Clipper2Lib/src/clipper.offset.cpp
    third_party/clipper2/CPP/Clipper2Lib/src/clipper.rectclip.cpp
    third_party/clipper2/CPP/Clipper2Lib/src/clipper.triangulation.cpp
)
target_include_directories(clipper2_bundled PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/clipper2/CPP/Clipper2Lib/include"
)
target_compile_options(clipper2_bundled PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W0>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>
)

add_library(sqlite3_bundled STATIC
    third_party/SQLiteCpp/sqlite3/sqlite3.c
)
target_include_directories(sqlite3_bundled PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/SQLiteCpp/sqlite3"
)
target_compile_definitions(sqlite3_bundled PUBLIC
    SQLITE_ENABLE_COLUMN_METADATA
    SQLITE_THREADSAFE=1
)
target_compile_options(sqlite3_bundled PRIVATE
    $<$<C_COMPILER_ID:MSVC>:/w>
    $<$<NOT:$<C_COMPILER_ID:MSVC>>:-w>
)

add_library(sqlitecpp_bundled STATIC
    third_party/SQLiteCpp/src/Backup.cpp
    third_party/SQLiteCpp/src/Column.cpp
    third_party/SQLiteCpp/src/Database.cpp
    third_party/SQLiteCpp/src/Exception.cpp
    third_party/SQLiteCpp/src/Savepoint.cpp
    third_party/SQLiteCpp/src/Statement.cpp
    third_party/SQLiteCpp/src/Transaction.cpp
)
target_include_directories(sqlitecpp_bundled PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/SQLiteCpp/include"
)
target_link_libraries(sqlitecpp_bundled PUBLIC sqlite3_bundled)
target_compile_definitions(sqlitecpp_bundled PUBLIC SQLITE_ENABLE_COLUMN_METADATA)
target_compile_options(sqlitecpp_bundled PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W0>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>
)

add_library(tinygizmo_bundled STATIC
    third_party/tinygizmo/tiny-gizmo.cpp
)
target_include_directories(tinygizmo_bundled PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinygizmo"
)
target_compile_options(tinygizmo_bundled PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W0>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>
)

# --- Wave 26A: Vendored zeux/meshoptimizer (MIT) for GPU vertex cache / overdraw / fetch ---
add_library(meshoptimizer_bundled STATIC
    third_party/meshoptimizer/src/allocator.cpp
    third_party/meshoptimizer/src/clusterizer.cpp
    third_party/meshoptimizer/src/indexanalyzer.cpp
    third_party/meshoptimizer/src/indexcodec.cpp
    third_party/meshoptimizer/src/indexgenerator.cpp
    third_party/meshoptimizer/src/overdrawoptimizer.cpp
    third_party/meshoptimizer/src/quantization.cpp
    third_party/meshoptimizer/src/simplifier.cpp
    third_party/meshoptimizer/src/spatialorder.cpp
    third_party/meshoptimizer/src/stripifier.cpp
    third_party/meshoptimizer/src/vcacheoptimizer.cpp
    third_party/meshoptimizer/src/vertexcodec.cpp
    third_party/meshoptimizer/src/vertexfilter.cpp
    third_party/meshoptimizer/src/vfetchoptimizer.cpp
)
target_include_directories(meshoptimizer_bundled PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/meshoptimizer/src"
)
target_compile_options(meshoptimizer_bundled PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W0>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>
)

# --- Vendored Wave 12 Third-Party Libraries (isolated from first-party /W4) ---
add_library(lcms2_bundled STATIC
    third_party/lcms2/src/cmsalpha.c
    third_party/lcms2/src/cmscam02.c
    third_party/lcms2/src/cmscgats.c
    third_party/lcms2/src/cmscnvrt.c
    third_party/lcms2/src/cmserr.c
    third_party/lcms2/src/cmsgamma.c
    third_party/lcms2/src/cmsgmt.c
    third_party/lcms2/src/cmshalf.c
    third_party/lcms2/src/cmsintrp.c
    third_party/lcms2/src/cmsio0.c
    third_party/lcms2/src/cmsio1.c
    third_party/lcms2/src/cmslut.c
    third_party/lcms2/src/cmsmd5.c
    third_party/lcms2/src/cmsmtrx.c
    third_party/lcms2/src/cmsnamed.c
    third_party/lcms2/src/cmsopt.c
    third_party/lcms2/src/cmspack.c
    third_party/lcms2/src/cmspcs.c
    third_party/lcms2/src/cmsplugin.c
    third_party/lcms2/src/cmsps2.c
    third_party/lcms2/src/cmssamp.c
    third_party/lcms2/src/cmssm.c
    third_party/lcms2/src/cmstypes.c
    third_party/lcms2/src/cmsvirt.c
    third_party/lcms2/src/cmswtpnt.c
    third_party/lcms2/src/cmsxform.c
)
target_include_directories(lcms2_bundled PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lcms2/include"
)
target_compile_options(lcms2_bundled PRIVATE
    $<$<C_COMPILER_ID:MSVC>:/w>
    $<$<NOT:$<C_COMPILER_ID:MSVC>>:-w>
)

add_library(freetype_bundled STATIC
    third_party/freetype/src/autofit/autofit.c
    third_party/freetype/src/base/ftbase.c
    third_party/freetype/src/base/ftbbox.c
    third_party/freetype/src/base/ftbitmap.c
    third_party/freetype/src/base/ftdebug.c
    third_party/freetype/src/base/ftglyph.c
    third_party/freetype/src/base/ftinit.c
    third_party/freetype/src/base/ftmm.c
    third_party/freetype/src/base/ftstroke.c
    third_party/freetype/src/base/ftsystem.c
    third_party/freetype/src/cff/cff.c
    third_party/freetype/src/gzip/ftgzip.c
    third_party/freetype/src/psaux/psaux.c
    third_party/freetype/src/pshinter/pshinter.c
    third_party/freetype/src/psnames/psnames.c
    third_party/freetype/src/sfnt/sfnt.c
    third_party/freetype/src/smooth/smooth.c
    third_party/freetype/src/truetype/truetype.c
)
target_include_directories(freetype_bundled PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/freetype_config"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/freetype/include"
)
target_compile_definitions(freetype_bundled PRIVATE
    FT2_BUILD_LIBRARY
    FT_CONFIG_MODULES_H=<ftmodule.h>
)
target_compile_options(freetype_bundled PRIVATE
    $<$<C_COMPILER_ID:MSVC>:/w>
    $<$<NOT:$<C_COMPILER_ID:MSVC>>:-w>
)

add_library(harfbuzz_bundled STATIC
    third_party/harfbuzz/src/harfbuzz.cc
)
target_include_directories(harfbuzz_bundled PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/harfbuzz/src"
)
target_link_libraries(harfbuzz_bundled PUBLIC freetype_bundled)
target_compile_definitions(harfbuzz_bundled PRIVATE
    HAVE_FREETYPE=1
    HB_NO_PRAGMA_GCC_DIAGNOSTIC_ERROR=1
)
target_compile_options(harfbuzz_bundled PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W0 /bigobj>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>
)

# Wave 29A: Official vendored jrouwe/JoltPhysics (pure C++20 hair/cloth/collision physics)
set(TARGET_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(TARGET_HELLO_WORLD OFF CACHE BOOL "" FORCE)
set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)
set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)
set(TARGET_VIEWER OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(GENERATE_DEBUG_SYMBOLS OFF CACHE BOOL "" FORCE)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(ENABLE_OBJECT_STREAM OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(JPH_USE_DX12 OFF CACHE BOOL "" FORCE)
set(JPH_USE_VK OFF CACHE BOOL "" FORCE)
set(JPH_USE_MTL OFF CACHE BOOL "" FORCE)
set(JPH_USE_WGPU OFF CACHE BOOL "" FORCE)
set(JPH_USE_CPU_COMPUTE OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/joltphysics/Build)
if(TARGET Jolt)
    set_target_properties(Jolt PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_compile_options(Jolt PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/W0>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>
    )
endif()

# --- Wave 36: Vendored blend2d/blend2d + asmjit JIT SIMD 2D Vector Canvas ---
set(BLEND2D_STATIC ON CACHE BOOL "" FORCE)
set(BLEND2D_TEST OFF CACHE BOOL "" FORCE)
set(BLEND2D_DEMOS OFF CACHE BOOL "" FORCE)
set(BLEND2D_NO_INSTALL ON CACHE BOOL "" FORCE)
set(BLEND2D_NO_JIT_LOGGING ON CACHE BOOL "" FORCE)
add_subdirectory(third_party/blend2d)
foreach(bl_tgt IN ITEMS blend2d asmjit)
    if(TARGET ${bl_tgt})
        set_target_properties(${bl_tgt} PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_compile_options(${bl_tgt} PRIVATE
            $<$<CXX_COMPILER_ID:MSVC>:/W0>
            $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>
        )
    endif()
endforeach()

# --- Wave 37A: Vendored guillaumeblanc/ozz-animation (SIMD IK / Look-At) ---
set(ozz_build_msvc_rt_dll ON CACHE BOOL "" FORCE)
set(ozz_build_tools OFF CACHE BOOL "" FORCE)
set(ozz_build_fbx OFF CACHE BOOL "" FORCE)
set(ozz_build_gltf OFF CACHE BOOL "" FORCE)
set(ozz_build_samples OFF CACHE BOOL "" FORCE)
set(ozz_build_howtos OFF CACHE BOOL "" FORCE)
set(ozz_build_tests OFF CACHE BOOL "" FORCE)
set(ozz_build_postfix OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/ozz-animation)
foreach(ozz_tgt IN ITEMS ozz_base ozz_animation ozz_geometry ozz_options)
    if(TARGET ${ozz_tgt})
        set_target_properties(${ozz_tgt} PROPERTIES
            AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
            COMPILE_WARNING_AS_ERROR OFF)
        target_compile_options(${ozz_tgt} PRIVATE
            $<$<CXX_COMPILER_ID:MSVC>:/W0>
            $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>
        )
    endif()
endforeach()

# --- Wave 37B: Vendored spnda/fastgltf v1.0.1 + offline simdjson & simdutf v9.3.3 ---
add_library(simdjson_bundled STATIC
    third_party/simdjson/simdjson.cpp
)
target_include_directories(simdjson_bundled SYSTEM PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/simdjson"
)
target_compile_features(simdjson_bundled PUBLIC cxx_std_20)
set_target_properties(simdjson_bundled PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_options(simdjson_bundled PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W0 /bigobj>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>
)
add_library(simdjson::simdjson ALIAS simdjson_bundled)

add_library(simdutf_bundled STATIC
    third_party/simdutf/simdutf.cpp
)
target_include_directories(simdutf_bundled SYSTEM PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/simdutf"
)
target_compile_features(simdutf_bundled PUBLIC cxx_std_20)
target_compile_definitions(simdutf_bundled PUBLIC
    SIMDUTF_FEATURE_BASE64=1
    SIMDUTF_FEATURE_DETECT_ENCODING=0
    SIMDUTF_FEATURE_ASCII=0
    SIMDUTF_FEATURE_LATIN1=0
    SIMDUTF_FEATURE_UTF8=0
    SIMDUTF_FEATURE_UTF16=0
    SIMDUTF_FEATURE_UTF32=0
)
set_target_properties(simdutf_bundled PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_options(simdutf_bundled PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W0 /bigobj>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>
)
add_library(simdutf::simdutf ALIAS simdutf_bundled)

set(FASTGLTF_DOWNLOAD_SIMDJSON OFF CACHE BOOL "" FORCE)
set(FASTGLTF_DOWNLOAD_SIMDUTF OFF CACHE BOOL "" FORCE)
set(FASTGLTF_WINDOWS_MEMORY_MAP OFF CACHE BOOL "" FORCE)
set(FASTGLTF_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(FASTGLTF_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(FASTGLTF_ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
set(FASTGLTF_ENABLE_DOCS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/fastgltf)
if(TARGET fastgltf)
    set_target_properties(fastgltf PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_compile_options(fastgltf PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/W0>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>
    )
endif()

# --- Wave 42: Vendored mypaint/libmypaint (pure C zero-GLib/json-c bristle & smudge brush engine) ---
add_library(libmypaint_bundled STATIC
    third_party/libmypaint/brushmodes.c
    third_party/libmypaint/fifo.c
    third_party/libmypaint/helpers.c
    third_party/libmypaint/mypaint-brush-settings.c
    third_party/libmypaint/mypaint-brush.c
    third_party/libmypaint/mypaint-fixed-tiled-surface.c
    third_party/libmypaint/mypaint-mapping.c
    third_party/libmypaint/mypaint-matrix.c
    third_party/libmypaint/mypaint-rectangle.c
    third_party/libmypaint/mypaint-surface.c
    third_party/libmypaint/mypaint-symmetry.c
    third_party/libmypaint/mypaint-tiled-surface.c
    third_party/libmypaint/mypaint.c
    third_party/libmypaint/operationqueue.c
    third_party/libmypaint/rng-double.c
    third_party/libmypaint/tilemap.c
)
target_include_directories(libmypaint_bundled
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libmypaint"
           "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libmypaint_config"
)
target_compile_definitions(libmypaint_bundled PRIVATE
    MYPAINT_CONFIG_USE_GLIB=0
    HAVE_JSON_C=0
    _CRT_SECURE_NO_WARNINGS
)
set_target_properties(libmypaint_bundled PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_options(libmypaint_bundled PRIVATE
    $<$<C_COMPILER_ID:MSVC>:/w>
    $<$<NOT:$<C_COMPILER_ID:MSVC>>:-w>
)

set_target_properties(clipper2_bundled sqlite3_bundled sqlitecpp_bundled tinygizmo_bundled meshoptimizer_bundled lcms2_bundled freetype_bundled harfbuzz_bundled
    PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
)

qt_add_executable(mangastudio_native
    src/app/main.cpp
    src/app/SelfTestPart1b.cpp
    src/app/SelfTestExtra.cpp
    src/app/SelfTestExtra.h
    src/app/DocumentModel.cpp
    src/app/DocumentModel.h
    src/app/Theme.h
    src/app/provider/ProviderTypes.h
    src/app/core/units/PageGeometry.cpp
    src/app/core/units/PageGeometry.h
    src/app/core/color/ColorManager.cpp
    src/app/core/color/ColorManager.h
    src/app/core/text/JapaneseTextShaper.cpp
    src/app/core/text/JapaneseTextShaper.h
    src/app/ProjectStore.cpp
    src/app/ProjectStore.h
    src/app/StudioSession.cpp
    src/app/StudioSession.h
    src/app/MainWindow.cpp
    src/app/MainWindow.h
    src/app/PageCanvas.cpp
    src/app/PageCanvas.h
    src/app/core/log/StudioLog.cpp
    src/app/core/log/StudioLog.h
    src/app/core/crash/StudioCrashHandler.cpp
    src/app/core/crash/StudioCrashHandler.h
    src/app/core/profiling/StudioProfiler.cpp
    src/app/core/profiling/StudioProfiler.h
    src/app/core/shortcuts/ShortcutManager.cpp
    src/app/core/shortcuts/ShortcutManager.h
    src/app/core/cursor/CursorManager.cpp
    src/app/core/cursor/CursorManager.h
    src/app/core/threading/ExportWorker.cpp
    src/app/core/threading/ExportWorker.h
    src/app/drawing/StrokeEngine.cpp
    src/app/drawing/StrokeEngine.h
    src/app/drawing/Blend2DCanvasBridge.cpp
    src/app/drawing/Blend2DCanvasBridge.h
    src/app/drawing/MyPaintBrushEngine.cpp
    src/app/drawing/MyPaintBrushEngine.h
    src/app/drawing/StrokeGeometry.cpp
    src/app/drawing/StrokeGeometry.h
    src/app/drawing/VectorEraser.cpp
    src/app/drawing/VectorEraser.h
    src/app/library/PanelTemplateLibrary.cpp
    src/app/library/PanelTemplateLibrary.h
    src/app/library/PanelTemplatePreview.cpp
    src/app/library/PanelTemplatePreview.h
    src/app/library/PanelTemplateDialog.cpp
    src/app/library/PanelTemplateDialog.h
    src/app/library/BalloonStyleLibrary.cpp
    src/app/library/BalloonStyleLibrary.h
    src/app/library/BalloonStylePreview.cpp
    src/app/library/BalloonStylePreview.h
    src/app/library/BalloonStyleDialog.cpp
    src/app/library/BalloonStyleDialog.h
    src/app/library/ScreentoneLibrary.cpp
    src/app/library/ScreentoneLibrary.h
    src/app/library/ScreentonePreview.cpp
    src/app/library/ScreentonePreview.h
    src/app/library/ScreentoneDialog.cpp
    src/app/library/ScreentoneDialog.h
    src/app/library/SfxLibrary.cpp
    src/app/library/SfxLibrary.h
    src/app/library/SfxPreview.cpp
    src/app/library/SfxPreview.h
    src/app/library/SfxDialog.cpp
    src/app/library/SfxDialog.h
    src/app/library/TextStyleLibrary.cpp
    src/app/library/TextStyleLibrary.h
    src/app/library/TextStylePreview.cpp
    src/app/library/TextStylePreview.h
    src/app/library/TextStyleDialog.cpp
    src/app/library/TextStyleDialog.h
    src/app/library/CastLibrary.cpp
    src/app/library/CastLibrary.h
    src/app/library/CastPreview.cpp
    src/app/library/CastPreview.h
    src/app/library/CastDialog.cpp
    src/app/library/CastDialog.h
    src/app/AssistGatewayClient.cpp
    src/app/AssistGatewayClient.h
    src/app/MockAssistBroker.cpp
    src/app/MockAssistBroker.h
    src/app/ExportPipeline.cpp
    src/app/ExportPipeline.h
    src/app/io/TiffWriter.cpp
    src/app/io/TiffWriter.h
    src/app/io/PngMetadata.cpp
    src/app/io/PngMetadata.h
    src/app/io/PdfPageBoxPatch.cpp
    src/app/io/PdfPageBoxPatch.h
    src/app/io/ZipWriter.cpp
    src/app/io/ZipWriter.h
    src/app/io/BookPublisher.cpp
    src/app/io/BookPublisher.h
    src/app/io/CrowPackManager.cpp
    src/app/io/CrowPackManager.h
    src/app/PsdExporter.cpp
    src/app/PsdExporter.h
    src/app/CrowProjectDb.cpp
    src/app/CrowProjectDb.h
    src/app/CrowCharProfile.cpp
    src/app/CrowCharProfile.h
    src/app/StoryboardWallWidget.cpp
    src/app/StoryboardWallWidget.h
    src/app/WebtoonExporter.cpp
    src/app/WebtoonExporter.h
    src/app/WebtoonPreviewDialog.cpp
    src/app/WebtoonPreviewDialog.h
    src/app/ReaderPreviewDialog.cpp
    src/app/ReaderPreviewDialog.h
    src/app/AnimaticDialog.cpp
    src/app/AnimaticDialog.h
    src/app/CharacterForgeDialog.cpp
    src/app/CharacterForgeDialog.h
    src/app/NavigatorDock.cpp
    src/app/NavigatorDock.h
    src/app/ReferenceWindow.cpp
    src/app/ReferenceWindow.h
    src/app/CompliancePreflight.cpp
    src/app/CompliancePreflight.h
    src/app/PageRenderer.cpp
    src/app/PageRenderer.h
    src/app/StudioTheme.cpp
    src/app/StudioTheme.h
    src/app/StudioIcons.cpp
    src/app/StudioIcons.h
    src/app/Panel3DManager.cpp
    src/app/Panel3DManager.h
    src/app/Stage3DDock.cpp
    src/app/Stage3DDock.h
    src/app/LocalAiDock.cpp
    src/app/LocalAiDock.h
    src/app/ModelManagerDialog.cpp
    src/app/ModelManagerDialog.h
    src/ai/LocalHttpClient.cpp
    src/ai/LocalHttpClient.h
    src/ai/ByokKeyStore.cpp
    src/ai/ByokKeyStore.h
    src/ai/AssistGateways.cpp
    src/ai/AssistGateways.h
    src/ai/KalidoPoseSolver.cpp
    src/ai/KalidoPoseSolver.h
    src/ai/OnnxAiEngine.cpp
    src/ai/OnnxAiEngine.h
    src/ai/LocalStoryDirector.cpp
    src/ai/LocalStoryDirector.h
    src/ai/LocalDiffusionBridge.cpp
    src/ai/LocalDiffusionBridge.h
    src/ai/MangaWorldEngine.cpp
    src/ai/MangaWorldEngine.h
    src/ai/MangaVisualCritic.cpp
    src/ai/MangaVisualCritic.h
    src/ai/MangaPageImporter.cpp
    src/ai/MangaPageImporter.h
    src/render3d/VrmTypes.h
    src/render3d/AnimeCharacterBuilder.cpp
    src/render3d/AnimeCharacterBuilder.h
    src/render3d/MeshSculptKernel.cpp
    src/render3d/MeshSculptKernel.h
    src/render3d/MeshRaytracerBvh.cpp
    src/render3d/MeshRaytracerBvh.h
    src/render3d/VrmExporter.cpp
    src/render3d/VrmExporter.h
    src/render3d/StagePropFactory.cpp
    src/render3d/StagePropFactory.h
    src/render3d/NormalizedBoneRig.cpp
    src/render3d/NormalizedBoneRig.h
    src/render3d/D3D11Context.cpp
    src/render3d/D3D11Context.h
    src/render3d/D3D11Internal.h
    src/render3d/GlbVrmLoader.cpp
    src/render3d/GlbVrmLoader.h
    src/render3d/FastGltfBridge.cpp
    src/render3d/FastGltfBridge.h
    src/render3d/VrmaLoader.cpp
    src/render3d/VrmaLoader.h
    src/render3d/PoseEngine.cpp
    src/render3d/PoseEngine.h
    src/render3d/OzzIkSolver.cpp
    src/render3d/OzzIkSolver.h
    src/render3d/JoltClothHairSolver.cpp
    src/render3d/JoltClothHairSolver.h
    src/render3d/LtMangaRenderer.cpp
    src/render3d/LtMangaRenderer.h
    src/render3d/VectorLineArtExtractor.cpp
    src/render3d/VectorLineArtExtractor.h
    src/render3d/GizmoController.cpp
    src/render3d/GizmoController.h
    src/render3d/Stage3DRhiViewport.cpp
    src/render3d/Stage3DRhiViewport.h
    src/render3d/WicImageCodec.cpp
    src/render3d/WicImageCodec.h
)

qt_add_resources(mangastudio_native "library_resources"
    PREFIX "/library"
    BASE library
    FILES
        library/panel-templates.built-in.json
        library/balloon-styles.built-in.json
        library/screentones.built-in.json
        library/sfx.built-in.json
        library/text-styles.built-in.json
        library/cast.built-in.json
)

find_package(ZLIB REQUIRED)

target_link_libraries(mangastudio_native PRIVATE
    ZLIB::ZLIB
    Qt6::Core
    Qt6::Gui
    Qt6::GuiPrivate
    Qt6::Widgets
    Qt6::PrintSupport
    clipper2_bundled
    sqlitecpp_bundled
    tinygizmo_bundled
    meshoptimizer_bundled
    Jolt
    blend2d::blend2d
    ozz_animation
    ozz_base
    fastgltf::fastgltf
    libmypaint_bundled
    lcms2_bundled
    freetype_bundled
    harfbuzz_bundled
)

target_include_directories(mangastudio_native PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/minipsd/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinybvh"
)

if(MSVC)
    target_compile_options(mangastudio_native PRIVATE /W4 /permissive-)
    set_source_files_properties(src/app/main.cpp src/app/SelfTestPart1b.cpp src/app/SelfTestExtra.cpp PROPERTIES COMPILE_OPTIONS "/bigobj")
else()
    target_compile_options(mangastudio_native PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    target_link_libraries(mangastudio_native PRIVATE
        DbgHelp
        d3d11
        dxgi
        d3dcompiler
        windowscodecs
        ole32
        winhttp
        crypt32
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime/lib/onnxruntime.lib"
    )
    target_compile_definitions(mangastudio_native PRIVATE
        CROW_HAS_ONNXRUNTIME=1
        CROW_HAS_DIRECTML=1
    )
    file(GLOB CROW_ORT_DLLS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime/bin/*.dll")
    foreach(ORT_DLL IN LISTS CROW_ORT_DLLS)
        add_custom_command(TARGET mangastudio_native POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${ORT_DLL}"
                "$<TARGET_FILE_DIR:mangastudio_native>"
        )
    endforeach()
endif()

target_compile_definitions(mangastudio_native PRIVATE
    QT_NO_KEYWORDS
    CROW_HAS_BLEND2D=1
    CROW_HAS_OZZ_ANIMATION=1
    CROW_HAS_FASTGLTF=1
    CROW_HAS_LIBMYPAINT=1
    CROW_HAS_TINYBVH=1
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/src" PREFIX "Source Files" FILES
    src/app/main.cpp
    src/app/SelfTestPart1b.cpp
    src/app/SelfTestExtra.cpp
    src/app/SelfTestExtra.h
    src/app/DocumentModel.cpp
    src/app/DocumentModel.h
    src/app/Theme.h
    src/app/provider/ProviderTypes.h
    src/app/core/units/PageGeometry.cpp
    src/app/core/units/PageGeometry.h
    src/app/core/color/ColorManager.cpp
    src/app/core/color/ColorManager.h
    src/app/core/text/JapaneseTextShaper.cpp
    src/app/core/text/JapaneseTextShaper.h
    src/app/ProjectStore.cpp
    src/app/ProjectStore.h
    src/app/StudioSession.cpp
    src/app/StudioSession.h
    src/app/MainWindow.cpp
    src/app/MainWindow.h
    src/app/PageCanvas.cpp
    src/app/PageCanvas.h
    src/app/core/log/StudioLog.cpp
    src/app/core/log/StudioLog.h
    src/app/core/crash/StudioCrashHandler.cpp
    src/app/core/crash/StudioCrashHandler.h
    src/app/core/profiling/StudioProfiler.cpp
    src/app/core/profiling/StudioProfiler.h
    src/app/core/shortcuts/ShortcutManager.cpp
    src/app/core/shortcuts/ShortcutManager.h
    src/app/core/cursor/CursorManager.cpp
    src/app/core/cursor/CursorManager.h
    src/app/core/threading/ExportWorker.cpp
    src/app/core/threading/ExportWorker.h
    src/app/drawing/StrokeEngine.cpp
    src/app/drawing/StrokeEngine.h
    src/app/drawing/Blend2DCanvasBridge.cpp
    src/app/drawing/Blend2DCanvasBridge.h
    src/app/drawing/MyPaintBrushEngine.cpp
    src/app/drawing/MyPaintBrushEngine.h
    src/app/drawing/StrokeGeometry.cpp
    src/app/drawing/StrokeGeometry.h
    src/app/drawing/VectorEraser.cpp
    src/app/drawing/VectorEraser.h
    src/app/library/PanelTemplateLibrary.cpp
    src/app/library/PanelTemplateLibrary.h
    src/app/library/PanelTemplatePreview.cpp
    src/app/library/PanelTemplatePreview.h
    src/app/library/PanelTemplateDialog.cpp
    src/app/library/PanelTemplateDialog.h
    src/app/library/BalloonStyleLibrary.cpp
    src/app/library/BalloonStyleLibrary.h
    src/app/library/BalloonStylePreview.cpp
    src/app/library/BalloonStylePreview.h
    src/app/library/BalloonStyleDialog.cpp
    src/app/library/BalloonStyleDialog.h
    src/app/library/ScreentoneLibrary.cpp
    src/app/library/ScreentoneLibrary.h
    src/app/library/ScreentonePreview.cpp
    src/app/library/ScreentonePreview.h
    src/app/library/ScreentoneDialog.cpp
    src/app/library/ScreentoneDialog.h
    src/app/library/SfxLibrary.cpp
    src/app/library/SfxLibrary.h
    src/app/library/SfxPreview.cpp
    src/app/library/SfxPreview.h
    src/app/library/SfxDialog.cpp
    src/app/library/SfxDialog.h
    src/app/library/TextStyleLibrary.cpp
    src/app/library/TextStyleLibrary.h
    src/app/library/TextStylePreview.cpp
    src/app/library/TextStylePreview.h
    src/app/library/TextStyleDialog.cpp
    src/app/library/TextStyleDialog.h
    src/app/library/CastLibrary.cpp
    src/app/library/CastLibrary.h
    src/app/library/CastPreview.cpp
    src/app/library/CastPreview.h
    src/app/library/CastDialog.cpp
    src/app/library/CastDialog.h
    src/app/AssistGatewayClient.cpp
    src/app/AssistGatewayClient.h
    src/app/MockAssistBroker.cpp
    src/app/MockAssistBroker.h
    src/app/ExportPipeline.cpp
    src/app/ExportPipeline.h
    src/app/io/TiffWriter.cpp
    src/app/io/TiffWriter.h
    src/app/io/PngMetadata.cpp
    src/app/io/PngMetadata.h
    src/app/io/PdfPageBoxPatch.cpp
    src/app/io/PdfPageBoxPatch.h
    src/app/io/ZipWriter.cpp
    src/app/io/ZipWriter.h
    src/app/io/BookPublisher.cpp
    src/app/io/BookPublisher.h
    src/app/io/CrowPackManager.cpp
    src/app/io/CrowPackManager.h
    src/app/PsdExporter.cpp
    src/app/PsdExporter.h
    src/app/CrowProjectDb.cpp
    src/app/CrowProjectDb.h
    src/app/CrowCharProfile.cpp
    src/app/CrowCharProfile.h
    src/app/StoryboardWallWidget.cpp
    src/app/StoryboardWallWidget.h
    src/app/WebtoonExporter.cpp
    src/app/WebtoonExporter.h
    src/app/WebtoonPreviewDialog.cpp
    src/app/WebtoonPreviewDialog.h
    src/app/ReaderPreviewDialog.cpp
    src/app/ReaderPreviewDialog.h
    src/app/AnimaticDialog.cpp
    src/app/AnimaticDialog.h
    src/app/CharacterForgeDialog.cpp
    src/app/CharacterForgeDialog.h
    src/app/NavigatorDock.cpp
    src/app/NavigatorDock.h
    src/app/ReferenceWindow.cpp
    src/app/ReferenceWindow.h
    src/app/CompliancePreflight.cpp
    src/app/CompliancePreflight.h
    src/app/PageRenderer.cpp
    src/app/PageRenderer.h
    src/app/StudioTheme.cpp
    src/app/StudioTheme.h
    src/app/StudioIcons.cpp
    src/app/StudioIcons.h
    src/app/Panel3DManager.cpp
    src/app/Panel3DManager.h
    src/app/Stage3DDock.cpp
    src/app/Stage3DDock.h
    src/app/LocalAiDock.cpp
    src/app/LocalAiDock.h
    src/app/ModelManagerDialog.cpp
    src/app/ModelManagerDialog.h
    src/ai/LocalHttpClient.cpp
    src/ai/LocalHttpClient.h
    src/ai/ByokKeyStore.cpp
    src/ai/ByokKeyStore.h
    src/ai/AssistGateways.cpp
    src/ai/AssistGateways.h
    src/ai/KalidoPoseSolver.cpp
    src/ai/KalidoPoseSolver.h
    src/ai/OnnxAiEngine.cpp
    src/ai/OnnxAiEngine.h
    src/ai/LocalStoryDirector.cpp
    src/ai/LocalStoryDirector.h
    src/ai/LocalDiffusionBridge.cpp
    src/ai/LocalDiffusionBridge.h
    src/ai/MangaWorldEngine.cpp
    src/ai/MangaWorldEngine.h
    src/ai/MangaVisualCritic.cpp
    src/ai/MangaVisualCritic.h
    src/ai/MangaPageImporter.cpp
    src/ai/MangaPageImporter.h
    src/render3d/VrmTypes.h
    src/render3d/AnimeCharacterBuilder.cpp
    src/render3d/AnimeCharacterBuilder.h
    src/render3d/MeshSculptKernel.cpp
    src/render3d/MeshSculptKernel.h
    src/render3d/MeshRaytracerBvh.cpp
    src/render3d/MeshRaytracerBvh.h
    src/render3d/VrmExporter.cpp
    src/render3d/VrmExporter.h
    src/render3d/StagePropFactory.cpp
    src/render3d/StagePropFactory.h
    src/render3d/NormalizedBoneRig.cpp
    src/render3d/NormalizedBoneRig.h
    src/render3d/D3D11Context.cpp
    src/render3d/D3D11Context.h
    src/render3d/D3D11Internal.h
    src/render3d/GlbVrmLoader.cpp
    src/render3d/GlbVrmLoader.h
    src/render3d/FastGltfBridge.cpp
    src/render3d/FastGltfBridge.h
    src/render3d/VrmaLoader.cpp
    src/render3d/VrmaLoader.h
    src/render3d/PoseEngine.cpp
    src/render3d/PoseEngine.h
    src/render3d/OzzIkSolver.cpp
    src/render3d/OzzIkSolver.h
    src/render3d/JoltClothHairSolver.cpp
    src/render3d/JoltClothHairSolver.h
    src/render3d/LtMangaRenderer.cpp
    src/render3d/LtMangaRenderer.h
    src/render3d/VectorLineArtExtractor.cpp
    src/render3d/VectorLineArtExtractor.h
    src/render3d/GizmoController.cpp
    src/render3d/GizmoController.h
    src/render3d/Stage3DRhiViewport.cpp
    src/render3d/Stage3DRhiViewport.h
    src/render3d/WicImageCodec.cpp
    src/render3d/WicImageCodec.h
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/library" PREFIX "Library Resources" FILES
    library/panel-templates.built-in.json
    library/balloon-styles.built-in.json
    library/screentones.built-in.json
    library/sfx.built-in.json
    library/text-styles.built-in.json
    library/cast.built-in.json
)

qt_add_resources(mangastudio_native "brand_resources"
    PREFIX "/brand"
    BASE assets
    FILES
        assets/crow-studio-logo.png
)
