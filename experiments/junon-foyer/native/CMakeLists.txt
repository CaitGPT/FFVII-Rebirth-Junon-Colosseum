cmake_minimum_required(VERSION 3.22)
project(JunonColosseumNative LANGUAGES CXX)
# The address map library (third_party/rebirth_addr, MIT), in its own namespace.
set(JC_ADDR_SOURCE third_party/rebirth_addr/rebirth_addr.cpp)
set_source_files_properties(${JC_ADDR_SOURCE} PROPERTIES COMPILE_DEFINITIONS NOMINMAX)
# The parts with no UE4SS on their own: -DJC_SITES_TESTS_ONLY=ON builds tests/sites_test.cpp and
# tests/infusion_sites_test.cpp, tests/memory_rows_test.cpp (run on exe files), tests/table_rows_test.cpp and tests/materia_carrier_test.cpp (run on Equipment tables).
option(JC_SITES_TESTS_ONLY "Build only the offline code search test" OFF)
if(JC_SITES_TESTS_ONLY)
    foreach(test sites_test infusion_sites_test memory_rows_test)
        add_executable(${test} tests/${test}.cpp ${JC_ADDR_SOURCE})
        target_compile_features(${test} PRIVATE cxx_std_17)
        target_compile_definitions(${test} PRIVATE REBIRTH_ADDR_NAMESPACE=jc_addr NOMINMAX)
        target_include_directories(${test} PRIVATE third_party/rebirth_addr)
    endforeach()
    # The materia carriers, run on Equipment tables from the game's files.
    add_executable(materia_carrier_test tests/materia_carrier_test.cpp)
    target_compile_features(materia_carrier_test PRIVATE cxx_std_17)
    target_compile_definitions(materia_carrier_test PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
    # Our rows added to tables from the game's files (tests/check_memory_rows.py runs it).
    add_executable(table_rows_test tests/table_rows_test.cpp)
    target_compile_features(table_rows_test PRIVATE cxx_std_17)
    target_compile_definitions(table_rows_test PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
    return()
endif()
add_library(JunonColosseumNative SHARED src/main.cpp ${JC_ADDR_SOURCE})
target_compile_features(JunonColosseumNative PRIVATE cxx_std_23)
set_property(TARGET JunonColosseumNative PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
target_compile_definitions(JunonColosseumNative PRIVATE UE_GAME UE_BUILD_SHIPPING PLATFORM_WINDOWS PLATFORM_MICROSOFT OVERRIDE_PLATFORM_HEADER_NAME=Windows UBT_COMPILED_PLATFORM=Win64 UNICODE _UNICODE)
file(GLOB dependency_includes LIST_DIRECTORIES true "${UE4SS_SOURCE}/deps/first/*/include")
list(FILTER dependency_includes EXCLUDE REGEX "/Unreal/include$")
target_compile_definitions(JunonColosseumNative PRIVATE REBIRTH_ADDR_NAMESPACE=jc_addr)
target_include_directories(JunonColosseumNative PRIVATE third_party/rebirth_addr
    "${UE4SS_SOURCE}/UE4SS/include" ${dependency_includes}
    "${IMGUI_SOURCE}" "${IMGUI_TEXT_EDIT_SOURCE}"
    "${UE4SS_SOURCE}/../../header-deps/zydis-v4.1.0/include"
    "${UE4SS_SOURCE}/../../header-deps/zydis-v4.1.0/dependencies/zycore/include"
    "${UEPSEUDO_SOURCE}/include" "${UEPSEUDO_SOURCE}/generated_include"
    "${UEPSEUDO_SOURCE}/include/Unreal" "${UEPSEUDO_SOURCE}/include/Unreal/Core")
target_link_libraries(JunonColosseumNative PRIVATE "${UE4SS_IMPORT_LIB}")
set_target_properties(JunonColosseumNative PROPERTIES OUTPUT_NAME main)
