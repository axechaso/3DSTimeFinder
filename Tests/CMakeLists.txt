add_subdirectory(Search)

add_executable(ProfileTests ProfileTests.cpp)
target_compile_features(ProfileTests PRIVATE cxx_std_20)
target_include_directories(ProfileTests PRIVATE "${PROJECT_SOURCE_DIR}/Source" "${PROJECT_SOURCE_DIR}/Externals")
target_link_libraries(ProfileTests PRIVATE 3DSTimeFinderCore)
if (MSVC)
    target_compile_options(ProfileTests PRIVATE /utf-8)
endif ()

add_test(NAME ProfileTests COMMAND ProfileTests)
