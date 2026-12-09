# Compiler options applied ONLY to our own targets (never to third-party code).
#
# Target CPU minimum: Xeon E5-1650 v1 (Sandy Bridge) -> AVX, but NO AVX2 / FMA / F16C.

if(TE_ENABLE_ASAN)
    # /RTC* runtime checks and incremental linking are incompatible with ASan.
    foreach(var CMAKE_C_FLAGS_DEBUG CMAKE_CXX_FLAGS_DEBUG)
        string(REGEX REPLACE "/RTC[1csu]+" "" ${var} "${${var}}")
    endforeach()
    add_compile_options(/fsanitize=address)
    add_link_options(/INCREMENTAL:NO)
endif()

# "release" builds use RelWithDebInfo (optimized + symbols); give it full inlining.
foreach(var CMAKE_C_FLAGS_RELWITHDEBINFO CMAKE_CXX_FLAGS_RELWITHDEBINFO)
    string(REPLACE "/Ob1" "/Ob2" ${var} "${${var}}")
endforeach()

function(te_set_compile_options target)
    target_compile_options(${target} PRIVATE
        /W4             # high warning level
        /WX             # warnings are errors (our code only)
        /permissive-    # standards conformance
        /utf-8          # source and execution charset
        /Zc:__cplusplus # correct __cplusplus value
        /Zc:preprocessor
        /MP             # parallel compilation
        /arch:AVX       # see header comment: no AVX2/FMA
        $<$<NOT:$<CONFIG:Debug>>:/Oi /Gy>
    )
    # Whole-program optimization (/GL + /LTCG), handled correctly by CMake also for static libs.
    set_target_properties(${target} PROPERTIES
        INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO ON
        INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    get_target_property(_type ${target} TYPE)
    if(_type STREQUAL "EXECUTABLE")
        target_link_options(${target} PRIVATE $<$<NOT:$<CONFIG:Debug>>:/OPT:REF /OPT:ICF>)
    endif()
    target_compile_definitions(${target} PRIVATE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _CRT_SECURE_NO_WARNINGS
        $<$<OR:$<CONFIG:Debug>,$<BOOL:${TE_FORCE_ASSERTS}>>:TE_ENABLE_ASSERTS=1>
    )
endfunction()

# Copies the ASan runtime DLL next to an executable so it starts outside VS.
function(te_copy_asan_runtime target)
    if(TE_ENABLE_ASAN)
        get_filename_component(_cl_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_cl_dir}/clang_rt.asan_dynamic-x86_64.dll"
                "$<TARGET_FILE_DIR:${target}>")
    endif()
endfunction()
