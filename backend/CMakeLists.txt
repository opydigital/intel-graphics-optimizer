cmake_minimum_required(VERSION 3.16)
project(igo_backend C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_executable(igo_backend
    src/main.c
    src/igo_sysinfo.c
    src/igo_igcl.c
    src/igo_power.c
    src/igo_registry.c
    src/igo_backup.c
    src/igo_shader.c
    src/igo_process.c
)

target_include_directories(igo_backend PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_definitions(igo_backend PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    _WIN32_WINNT=0x0A00
)

if(MSVC)
    target_compile_options(igo_backend PRIVATE /W4 /O2 /D_CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(igo_backend PRIVATE -Wall -Wextra -O2)
endif()

target_link_libraries(igo_backend PRIVATE advapi32 powrprof shell32 ole32 winhttp)
