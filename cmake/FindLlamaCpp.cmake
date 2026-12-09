# Locate llama.cpp (headers + shared libraries).
#
# Hints:
#   LLAMA_CPP_ROOT  installation prefix (default: ~/.local, /usr/local)
#
# Dex only needs the `llama` target; it links the shared library with an
# rpath so the model can be loaded at runtime without LD_LIBRARY_PATH.

find_path(LlamaCpp_INCLUDE_DIR
    NAMES llama.h
    HINTS
        ${LLAMA_CPP_ROOT}
        ENV LLAMA_CPP_ROOT
    PATH_SUFFIXES include
    PATHS "$ENV{HOME}/.local/include" /usr/local/include /usr/include
)

find_library(LlamaCpp_LIBRARY
    NAMES llama
    HINTS
        ${LLAMA_CPP_ROOT}
        ENV LLAMA_CPP_ROOT
    PATH_SUFFIXES lib lib64
    PATHS "$ENV{HOME}/.local/lib" /usr/local/lib /usr/lib /usr/lib64
)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(LlamaCpp
    REQUIRED_VARS LlamaCpp_INCLUDE_DIR LlamaCpp_LIBRARY
    VERSION_VAR LlamaCpp_VERSION
)

if(LlamaCpp_FOUND AND NOT TARGET LlamaCpp::LlamaCpp)
    add_library(LlamaCpp::LlamaCpp UNKNOWN IMPORTED)
    set_target_properties(LlamaCpp::LlamaCpp PROPERTIES
        IMPORTED_LOCATION "${LlamaCpp_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${LlamaCpp_INCLUDE_DIR}"
    )

    get_filename_component(_llama_lib_dir "${LlamaCpp_LIBRARY}" DIRECTORY)
    set_property(TARGET LlamaCpp::LlamaCpp APPEND PROPERTY
        INTERFACE_LINK_OPTIONS "-Wl,-rpath,${_llama_lib_dir}")

    # libllama loads the ggml libraries itself, and its own RUNPATH often
    # points at the directory it was built in. Our rpath does not apply to
    # another library's dependencies, so link the ggml libraries directly
    # (kept even though Dex uses none of their symbols): they are then loaded
    # from the rpath above before libllama asks for them.
    set(_ggml_libs "")
    foreach(_ggml ggml ggml-base ggml-cpu)
        find_library(LlamaCpp_${_ggml}_LIBRARY NAMES ${_ggml}
            HINTS "${_llama_lib_dir}" NO_DEFAULT_PATH)
        if(LlamaCpp_${_ggml}_LIBRARY)
            list(APPEND _ggml_libs "${LlamaCpp_${_ggml}_LIBRARY}")
        endif()
        mark_as_advanced(LlamaCpp_${_ggml}_LIBRARY)
    endforeach()
    if(_ggml_libs)
        set_property(TARGET LlamaCpp::LlamaCpp APPEND PROPERTY
            INTERFACE_LINK_LIBRARIES
                "-Wl,--push-state,--no-as-needed" ${_ggml_libs} "-Wl,--pop-state")
    endif()
    unset(_ggml_libs)
    unset(_llama_lib_dir)
endif()

mark_as_advanced(LlamaCpp_INCLUDE_DIR LlamaCpp_LIBRARY)
