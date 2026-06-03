# CMakeLists.txt
# 奕播影音项目构建配置文件
# 使用CMake 3.16+ 构建，支持Qt5/Qt6，集成SDL2、FFmpeg、whisper.cpp等库

# 最低CMake版本要求
cmake_minimum_required(VERSION 3.16)

# 项目名称和版本
project(YiBoyingyin VERSION 0.1 LANGUAGES CXX)

# 启用Qt的自动工具（uic/moc/rcc）
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# 设置C++标准为17，强制要求
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ===================== 0) Qt 依赖查找 =====================
# 查找Qt（支持Qt5和Qt6），需要Core、Gui、Widgets、Network模块
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui Widgets Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Widgets Network)

# ===================== 1) 第三方库路径设置 =====================
# SDL2 目录结构：根目录下包含include/和lib/x64/
set(SDL_ROOT            ${CMAKE_CURRENT_SOURCE_DIR}/SDL)
set(SDL_INCLUDE_DIR     ${SDL_ROOT}/include)      # MSVC环境下头文件直接位于include下
set(SDL_LIB_DIR         ${SDL_ROOT}/lib/x64)      # MSVC x64库目录

# FFmpeg 目录结构：根目录下包含include/和lib/
set(FFMPEG_INCLUDE_DIR  ${CMAKE_CURRENT_SOURCE_DIR}/ffmpeg/include)
set(FFMPEG_LIB_DIR      ${CMAKE_CURRENT_SOURCE_DIR}/ffmpeg/lib)

# 库名称列表
set(SDL_LIBS SDL2)
set(FFMPEG_LIBS avformat avcodec avutil swscale swresample avfilter)

# ===================== 2) 项目源文件列表 =====================
set(PROJECT_SOURCES
    main.cpp
    subtitleentry.h
    videoslider.h videoslider.cpp
    videowidget.h videowidget.cpp
    videoplayer.h videoplayer.cpp
    videoplayer_audio.cpp
    videoplayer_video.cpp
    mainwindow.h mainwindow.cpp
    condmutex.h condmutex.cpp
    whispersubtitle.h whispersubtitle.cpp
    subtitlejob.h subtitlejob.cpp
    subtitleworker.h subtitleworker.cpp
    subtitlebatchworker.h subtitlebatchworker.cpp
    subtitlepostprocessor.h subtitlepostprocessor.cpp
    audiopreprocessor.h audiopreprocessor.cpp
    subtitleembedder.h subtitleembedder.cpp
    errorhandler.h errorhandler.cpp
    subtitleconverter.h subtitleconverter.cpp
    resources.qrc
)

# 根据Qt版本添加可执行文件
if(${QT_VERSION_MAJOR} GREATER_EQUAL 6)
    qt_add_executable(YiBoyingyin
        MANUAL_FINALIZATION
        ${PROJECT_SOURCES}
        translationmanager.h translationmanager.cpp   # Qt6额外文件
        localtranslator.h localtranslator.cpp
    )
else()
    if(ANDROID)
        add_library(YiBoyingyin SHARED ${PROJECT_SOURCES})
    else()
        add_executable(YiBoyingyin ${PROJECT_SOURCES})
    endif()
endif()

# 添加项目根目录到头文件搜索路径
include_directories(${PROJECT_SOURCE_DIR})

# ===================== 3) SDL2 / FFmpeg 头文件与库目录 =====================
target_include_directories(YiBoyingyin PRIVATE
    ${SDL_INCLUDE_DIR}
    ${FFMPEG_INCLUDE_DIR}
)

target_link_directories(YiBoyingyin PRIVATE
    ${SDL_LIB_DIR}
    ${FFMPEG_LIB_DIR}
)

# 防止SDL2重定义main，定义SDL_MAIN_HANDLED
target_compile_definitions(YiBoyingyin PRIVATE SDL_MAIN_HANDLED)

# ===================== 4) OpenMP 支持（多线程加速） =====================
if (MSVC)
  # MSVC使用/openmp选项
  target_compile_options(YiBoyingyin PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:/openmp>
    $<$<COMPILE_LANGUAGE:C>:/openmp>
  )
else()
  # GCC/Clang使用-fopenmp
  target_compile_options(YiBoyingyin PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-fopenmp>
    $<$<COMPILE_LANGUAGE:C>:-fopenmp>
  )
endif()

# 如果whisper目标存在，也为其添加OpenMP选项（whisper由add_subdirectory添加）
if (TARGET whisper)
  if (MSVC)
    target_compile_options(whisper PRIVATE
      $<$<COMPILE_LANGUAGE:CXX>:/openmp>
      $<$<COMPILE_LANGUAGE:C>:/openmp>
    )
  else()
    target_compile_options(whisper PRIVATE
      $<$<COMPILE_LANGUAGE:CXX>:-fopenmp>
      $<$<COMPILE_LANGUAGE:C>:-fopenmp>
    )
  endif()
endif()

# ===================== 5) whisper.cpp 集成（启用CUDA） =====================
# 禁用whisper示例和测试，只构建静态库
set(WHISPER_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER   OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static libraries" FORCE)

# Windows/Mingw环境下禁用部分功能
if(MINGW OR WIN32)
    set(WHISPER_SANITIZE_THREAD    OFF CACHE BOOL "" FORCE)
    set(WHISPER_SANITIZE_ADDRESS   OFF CACHE BOOL "" FORCE)
    set(WHISPER_SANITIZE_UNDEFINED OFF CACHE BOOL "" FORCE)
    set(WHISPER_COREML  OFF CACHE BOOL "" FORCE)
    set(WHISPER_OPENVINO OFF CACHE BOOL "" FORCE)
    set(WHISPER_CURL    OFF CACHE BOOL "" FORCE)
    set(WHISPER_SDL2    OFF CACHE BOOL "" FORCE)
endif()

# 启用GGML的CUDA后端（如果可用）
set(GGML_CUDA ON CACHE BOOL "Enable ggml CUDA backend" FORCE)
#set(GGML_CUDA OFF CACHE BOOL "Enable ggml CUDA backend" FORCE)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/whisper)

# 添加whisper头文件路径
target_include_directories(YiBoyingyin PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/whisper/include
    ${CMAKE_CURRENT_SOURCE_DIR}/whisper/ggml/include
)

# 链接所有库
target_link_libraries(YiBoyingyin PRIVATE
    whisper
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
    avfilter
    ${SDL_LIBS}
    ${FFMPEG_LIBS}
)

# ===================== 6) 复制运行时DLL（Windows） =====================
if(WIN32)
    # SDL2.dll位于lib/x64目录
    set(SDL_DLL_PATH ${SDL_LIB_DIR}/SDL2.dll)
    if(EXISTS ${SDL_DLL_PATH})
        add_custom_command(TARGET YiBoyingyin POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${SDL_DLL_PATH}
            $<TARGET_FILE_DIR:YiBoyingyin>
        )
    endif()

    # FFmpeg DLL位于ffmpeg/bin目录
    file(GLOB FFMPEG_DLLS ${CMAKE_CURRENT_SOURCE_DIR}/ffmpeg/bin/*.dll)
    if(FFMPEG_DLLS)
        add_custom_command(TARGET YiBoyingyin POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${FFMPEG_DLLS}
            $<TARGET_FILE_DIR:YiBoyingyin>
        )
    endif()
endif()

# ===================== 7) Qt 最终配置（macOS bundle 和安装） =====================
if(${QT_VERSION} VERSION_LESS 6.1.0)
  set(BUNDLE_ID_OPTION MACOSX_BUNDLE_GUI_IDENTIFIER com.example.YiBoyingyin)
endif()
set_target_properties(YiBoyingyin PROPERTIES
    ${BUNDLE_ID_OPTION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

# 安装规则
include(GNUInstallDirs)
install(TARGETS YiBoyingyin
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# Qt6需要手动调用qt_finalize_executable
if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(YiBoyingyin)
endif()
