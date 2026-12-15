add_library(spc_analysis STATIC AnalysisKernels.cpp)
target_include_directories(spc_analysis PRIVATE ../../../native)
# Keep the ISA boundary intact even with whole-program optimization enabled
# on the player. Standalone model tests also build on non-Windows hosts.
if(MSVC AND CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
    target_compile_definitions(spc_analysis PRIVATE SPC_HAVE_AVX2=1)
    target_sources(spc_analysis PRIVATE AnalysisAvx2.cpp)
    set_source_files_properties(AnalysisAvx2.cpp PROPERTIES COMPILE_OPTIONS "/arch:AVX2;/GL-")
    target_compile_options(spc_analysis PRIVATE /W4 /utf-8 /fp:precise /guard:cf)
endif()
