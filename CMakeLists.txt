cmake_minimum_required(VERSION 3.27)

project(MangaStudioNative VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(Qt6 6.6 REQUIRED COMPONENTS Core Gui Widgets PrintSupport)

qt_standard_project_setup()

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
    Qt6::Widgets
    Qt6::PrintSupport
)

if(WIN32)
    target_link_libraries(mangastudio_native PRIVATE DbgHelp)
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
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/library" PREFIX "Library Resources" FILES
    library/panel-templates.built-in.json
    library/balloon-styles.built-in.json
    library/screentones.built-in.json
    library/sfx.built-in.json
    library/text-styles.built-in.json
    library/cast.built-in.json
)
