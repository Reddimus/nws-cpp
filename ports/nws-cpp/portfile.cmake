vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO Reddimus/nws-cpp
    REF "v${VERSION}"
    SHA512 0c4c6c4993108fed5e99e8e62088b3a9fa10d009ed6a1a2f81af75ca9dbc0d53519d7a14da4a04389a1f1b29723fef52a2facdd3ba5a538c3361f44133065a59
    HEAD_REF main
)

vcpkg_from_github(
    OUT_SOURCE_PATH glaze_path
    REPO stephenberry/glaze
    REF v9.1.0
    SHA512 220c4648ffe06959f3a524df632f972c92c5cf419edf5e71b17201b49bda339730cb3c33b8d07b042c4e7917c1d221d212e7ca640dc1f666acf8b4138a6e3f7d
)

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        "-DFETCHCONTENT_SOURCE_DIR_GLAZE=${glaze_path}"
        -DNWS_BUILD_TESTS=OFF
        -DNWS_BUILD_EXAMPLES=OFF
        -DNWS_BUILD_BENCHMARKS=OFF
        -DNWS_BUILD_FUZZERS=OFF
        -DNWS_BUILD_CLI=OFF
        -DNWS_ENABLE_LTO=OFF
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME nws CONFIG_PATH lib/cmake/nws)

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/share")

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
