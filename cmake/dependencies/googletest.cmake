function(brasa_fetch_googletest)
    set(FETCHCONTENT_TRY_FIND_PACKAGE_MODE NEVER)
    set(BUILD_GMOCK OFF)
    set(INSTALL_GTEST OFF)

    if(NOT CMAKE_MSVC_RUNTIME_LIBRARY OR CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "DLL")
        set(gtest_force_shared_crt ON)
    else()
        set(gtest_force_shared_crt OFF)
    endif()

    FetchContent_Declare(googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG 52eb8108c5bdec04579160ae17225d66034bd723
        SYSTEM
    )
    FetchContent_MakeAvailable(googletest)
endfunction()

brasa_declare_external(googletest
    TARGET GTest::gtest_main
    PACKAGE GTest
    VERSION 1.17.0
    CONFIGURE_FUNCTION brasa_fetch_googletest
)
