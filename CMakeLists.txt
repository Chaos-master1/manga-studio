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

set_target_properties(clipper2_bundled sqlite3_bundled sqlitecpp_bundled tinygizmo_bundled
    PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
)

qt_add_executable(mangastudio_native
    src/app/main.cpp
    src/app/DocumentModel.cpp
    src/app/DocumentModel.h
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
    src/ai/LocalHttpClient.cpp
    src/ai/LocalHttpClient.h
    src/ai/KalidoPoseSolver.cpp
    src/ai/KalidoPoseSolver.h
    src/ai/OnnxAiEngine.cpp
    src/ai/OnnxAiEngine.h
    src/ai/LocalStoryDirector.cpp
    src/ai/LocalStoryDirector.h
    src/ai/LocalDiffusionBridge.cpp
    src/ai/LocalDiffusionBridge.h
    src/render3d/VrmTypes.h
    src/render3d/StagePropFactory.cpp
    src/render3d/StagePropFactory.h
    src/render3d/NormalizedBoneRig.cpp
    src/render3d/NormalizedBoneRig.h
    src/render3d/D3D11Context.cpp
    src/render3d/D3D11Context.h
    src/render3d/D3D11Internal.h
    src/render3d/GlbVrmLoader.cpp
    src/render3d/GlbVrmLoader.h
    src/render3d/VrmaLoader.cpp
    src/render3d/VrmaLoader.h
    src/render3d/PoseEngine.cpp
    src/render3d/PoseEngine.h
    src/render3d/LtMangaRenderer.cpp
    src/render3d/LtMangaRenderer.h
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

target_link_libraries(mangastudio_native PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::GuiPrivate
    Qt6::Widgets
    Qt6::PrintSupport
    clipper2_bundled
    sqlitecpp_bundled
    tinygizmo_bundled
)

target_include_directories(mangastudio_native PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/minipsd/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime/include"
)

if(MSVC)
    target_compile_options(mangastudio_native PRIVATE /W4 /permissive-)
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
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime/lib/onnxruntime.lib"
    )
    target_compile_definitions(mangastudio_native PRIVATE
        CROW_HAS_ONNXRUNTIME=1
        CROW_HAS_DIRECTML=1
    )
    file(GLOB CROW_ORT_DLLS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime/bin/*.dll")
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
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/src" PREFIX "Source Files" FILES
    src/app/main.cpp
    src/app/DocumentModel.cpp
    src/app/DocumentModel.h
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
    src/ai/LocalHttpClient.cpp
    src/ai/LocalHttpClient.h
    src/ai/KalidoPoseSolver.cpp
    src/ai/KalidoPoseSolver.h
    src/ai/OnnxAiEngine.cpp
    src/ai/OnnxAiEngine.h
    src/ai/LocalStoryDirector.cpp
    src/ai/LocalStoryDirector.h
    src/ai/LocalDiffusionBridge.cpp
    src/ai/LocalDiffusionBridge.h
    src/render3d/VrmTypes.h
    src/render3d/StagePropFactory.cpp
    src/render3d/StagePropFactory.h
    src/render3d/NormalizedBoneRig.cpp
    src/render3d/NormalizedBoneRig.h
    src/render3d/D3D11Context.cpp
    src/render3d/D3D11Context.h
    src/render3d/D3D11Internal.h
    src/render3d/GlbVrmLoader.cpp
    src/render3d/GlbVrmLoader.h
    src/render3d/VrmaLoader.cpp
    src/render3d/VrmaLoader.h
    src/render3d/PoseEngine.cpp
    src/render3d/PoseEngine.h
    src/render3d/LtMangaRenderer.cpp
    src/render3d/LtMangaRenderer.h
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
