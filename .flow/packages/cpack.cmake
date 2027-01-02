# The install rules of external/libgit2 have no component. Nothing is installed
# by them, but CPack still knows about the "Unspecified" component and makes an
# empty package of it.
list(REMOVE_ITEM CPACK_COMPONENTS_ALL Unspecified)

if (CPACK_GENERATOR STREQUAL "WIX")
    include(${CMAKE_CURRENT_LIST_DIR}/wix/cpack.cmake)
endif()
