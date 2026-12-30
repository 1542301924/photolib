cmake_minimum_required(VERSION 3.24)
project(PhotoLib VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_definitions(LIBHEIF_STATIC_BUILD)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Sql Concurrent Test)

set(CODECS_PREFIX "E:/Dev/deps/install" CACHE PATH "Prefix for static libheif/libde265/LibRaw/libjpeg")
set(ONNXRUNTIME_DLL "E:/Dev/deps/ort/runtimes/win-x64/native/onnxruntime.dll" CACHE FILEPATH "Path to onnxruntime.dll for bundling")

# --- Static codec libraries ---
add_library(heif_static STATIC IMPORTED GLOBAL)
set_target_properties(heif_static PROPERTIES
    IMPORTED_LOCATION "${CODECS_PREFIX}/lib/libheif.a"
    INTERFACE_INCLUDE_DIRECTORIES "${CODECS_PREFIX}/include"
)
add_library(de265_static STATIC IMPORTED GLOBAL)
set_target_properties(de265_static PROPERTIES
    IMPORTED_LOCATION "${CODECS_PREFIX}/lib/libde265.a"
)
add_library(raw_static STATIC IMPORTED GLOBAL)
set_target_properties(raw_static PROPERTIES
    IMPORTED_LOCATION "${CODECS_PREFIX}/lib/libraw.a"
    INTERFACE_INCLUDE_DIRECTORIES "${CODECS_PREFIX}/include"
)
add_library(jpeg_static STATIC IMPORTED GLOBAL)
set_target_properties(jpeg_static PROPERTIES
    IMPORTED_LOCATION "${CODECS_PREFIX}/lib/libjpeg.a"
    INTERFACE_INCLUDE_DIRECTORIES "${CODECS_PREFIX}/include"
)

set(APP_SOURCES
    src/main.cpp
    src/core/Paths.h src/core/Paths.cpp
    src/core/Types.h
    src/core/Database.h src/core/Database.cpp
    src/core/ExifReader.h src/core/ExifReader.cpp
    src/core/ImageDecoder.h src/core/ImageDecoder.cpp
    src/core/ThumbnailCache.h src/core/ThumbnailCache.cpp
    src/core/Scanner.h src/core/Scanner.cpp
    src/core/LibraryController.h src/core/LibraryController.cpp
    src/core/PhotoImageProvider.h src/core/PhotoImageProvider.cpp
    src/models/YearModel.h src/models/YearModel.cpp
    src/models/MonthModel.h src/models/MonthModel.cpp
    src/models/SectionModel.h src/models/SectionModel.cpp
    src/models/SidebarAlbumModel.h src/models/SidebarAlbumModel.cpp
    src/models/SimpleListModel.h src/models/SimpleListModel.cpp
    src/face/FaceService.h src/face/FaceService.cpp
    src/core/NativeOps.h src/core/NativeOps.cpp
)

qt_standard_project_setup(REQUIRES 6.8)

set(PL_QML_FILES
    qml/Theme.qml
    qml/IconGlyph.qml
    qml/SideItem.qml
    qml/Main.qml
    qml/Sidebar.qml
    qml/TopBar.qml
    qml/YearOverview.qml
    qml/MonthOverview.qml
    qml/SectionPhotoGrid.qml
    qml/PhotoTile.qml
    qml/PhotoViewer.qml
    qml/InspectorPanel.qml
    qml/InspectorContent.qml
    qml/AlbumTreeDelegate.qml
    qml/Dialogs.qml
)

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
foreach(pl_qml IN LISTS PL_QML_FILES)
    get_filename_component(pl_qml_name "${pl_qml}" NAME)
    set_source_files_properties("${pl_qml}" PROPERTIES QT_RESOURCE_ALIAS "${pl_qml_name}")
endforeach()

qt_add_executable(PhotoLib WIN32
    ${APP_SOURCES}
    assets/icons/app_icon.rc
)

qt_add_resources(PhotoLib "appicons" PREFIX "/" FILES assets/icons/app_icon.png)

qt_add_qml_module(PhotoLib
    URI PhotoLib
    VERSION 1.0
    QML_FILES ${PL_QML_FILES}
)

target_include_directories(PhotoLib PRIVATE
    src
    third_party/onnxruntime
)

target_link_libraries(PhotoLib PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Sql Qt6::Concurrent
    heif_static de265_static raw_static jpeg_static
    ws2_32 m ole32 shell32 shlwapi uuid dwmapi psapi user32
)

# Copy runtime resources (models + onnxruntime.dll) next to built exe
add_custom_command(TARGET PhotoLib POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:PhotoLib>/models"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/assets/models/scrfd.onnx"
        "${CMAKE_SOURCE_DIR}/assets/models/arcface_mbf.onnx"
        "$<TARGET_FILE_DIR:PhotoLib>/models/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${ONNXRUNTIME_DLL}"
        "$<TARGET_FILE_DIR:PhotoLib>/onnxruntime.dll"
    COMMENT "Copying AI models and onnxruntime.dll"
)

# --- Unit tests (core logic, non-GUI database/scanner/exif) ---
qt_add_executable(PhotoLibTests
    tests/tst_core.cpp
    src/core/Paths.cpp
    src/core/ExifReader.cpp
    src/core/ImageDecoder.cpp
    src/core/ThumbnailCache.cpp
    src/core/Database.cpp
    src/core/NativeOps.cpp
    src/face/FaceService.cpp
)
target_include_directories(PhotoLibTests PRIVATE src third_party/onnxruntime)
target_link_libraries(PhotoLibTests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Sql Qt6::Test Qt6::Concurrent
    heif_static de265_static raw_static jpeg_static
    ws2_32 m ole32 shell32 shlwapi uuid dwmapi
)
add_custom_command(TARGET PhotoLibTests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${ONNXRUNTIME_DLL}"
        "$<TARGET_FILE_DIR:PhotoLibTests>/onnxruntime.dll"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:PhotoLibTests>/fixtures"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/tests/fixtures/red_sample.heic"
        "$<TARGET_FILE_DIR:PhotoLibTests>/fixtures/red_sample.heic"
)

enable_testing()
add_test(NAME CoreTests COMMAND PhotoLibTests)



add_executable(PhotoLibRemoveSafetyTests
    tests/tst_remove_safety.cpp
    src/core/Paths.cpp
    src/core/ExifReader.cpp
    src/core/ImageDecoder.cpp
    src/core/ThumbnailCache.cpp
    src/core/Database.cpp
    src/core/Scanner.cpp
    src/core/LibraryController.cpp
    src/core/NativeOps.cpp
    src/face/FaceService.cpp
    src/models/YearModel.cpp
    src/models/MonthModel.cpp
    src/models/SectionModel.cpp
    src/models/SidebarAlbumModel.cpp
    src/models/SimpleListModel.cpp
)
target_include_directories(PhotoLibRemoveSafetyTests PRIVATE src third_party/onnxruntime)
target_link_libraries(PhotoLibRemoveSafetyTests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Sql Qt6::Concurrent Qt6::Test
    heif_static de265_static raw_static jpeg_static
    ws2_32 m ole32 shell32 shlwapi uuid dwmapi
)
add_custom_command(TARGET PhotoLibRemoveSafetyTests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${ONNXRUNTIME_DLL}"
        "$<TARGET_FILE_DIR:PhotoLibRemoveSafetyTests>/onnxruntime.dll"
)
add_test(NAME RemoveSafetyTests COMMAND PhotoLibRemoveSafetyTests)


add_executable(PhotoLibProbe
    tests/media_probe.cpp
    src/core/Paths.cpp
    src/core/ExifReader.cpp
    src/core/ImageDecoder.cpp
    src/core/ThumbnailCache.cpp
    src/core/Database.cpp
    src/core/Scanner.cpp
    src/core/Scanner.h
    src/face/FaceService.cpp
)
target_include_directories(PhotoLibProbe PRIVATE src third_party/onnxruntime)
target_link_libraries(PhotoLibProbe PRIVATE
    Qt6::Core Qt6::Gui Qt6::Sql Qt6::Concurrent
    heif_static de265_static raw_static jpeg_static
    ws2_32 m ole32 shell32 shlwapi uuid dwmapi
)
add_custom_command(TARGET PhotoLibProbe POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:PhotoLibProbe>/models"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/assets/models/scrfd.onnx"
        "${CMAKE_SOURCE_DIR}/assets/models/arcface_mbf.onnx"
        "$<TARGET_FILE_DIR:PhotoLibProbe>/models/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${ONNXRUNTIME_DLL}"
        "$<TARGET_FILE_DIR:PhotoLibProbe>/onnxruntime.dll"
)
