set(BRASA_MODULES "all" CACHE STRING "Brasa modules to build, or all")
set(BRASA_DISABLED_MODULES "" CACHE STRING "Forbidden Brasa modules")

option(BRASA_BUILD_TESTS "Build tests for selected Brasa modules" OFF)
option(BRASA_BUILD_BENCHMARKS "Build benchmarks for selected Brasa modules" OFF)
option(BRASA_BUILD_EXAMPLES "Build examples for selected Brasa modules" OFF)
option(BRASA_INSTALL "Install selected Brasa modules and production dependencies" ${PROJECT_IS_TOP_LEVEL})
