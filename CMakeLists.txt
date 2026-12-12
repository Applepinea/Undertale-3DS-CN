cmake_minimum_required(VERSION 3.16)
project(Undertale-3DS-CN LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(ut3ds_patcher_core STATIC
    src/patcher_core.cpp
)
target_include_directories(ut3ds_patcher_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb
)

add_executable(ut3ds_cn_patcher
    src/cli_main.cpp
)
target_link_libraries(ut3ds_cn_patcher PRIVATE ut3ds_patcher_core)

if(WIN32)
    add_executable(Undertale3DS_CN_Preprocessor WIN32
        src/win_gui.cpp
        src/app.rc
    )
    target_link_libraries(Undertale3DS_CN_Preprocessor PRIVATE
        ut3ds_patcher_core
        comctl32
        comdlg32
        ole32
        shell32
        uuid
    )
    if(MINGW)
        target_link_options(Undertale3DS_CN_Preprocessor PRIVATE
            -static -static-libgcc -static-libstdc++ -municode
        )
        target_link_options(ut3ds_cn_patcher PRIVATE
            -static -static-libgcc -static-libstdc++
        )
    endif()
endif()
