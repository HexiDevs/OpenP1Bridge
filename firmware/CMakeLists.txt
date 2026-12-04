# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.22)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# "Trim" the build. Include the minimal set of components, main, and anything it depends on.
idf_build_set_property(MINIMAL_BUILD ON)
project(firmware)

# Assemble the single-file OTA image (app + LittleFS) after a normal build.
# Produces ${CMAKE_BINARY_DIR}/openp1bridge-ota.bin, which can be uploaded via
# the web UI (POST /api/ota) or `idf.py`-independent tooling.
idf_build_get_property(build_dir BUILD_DIR)
idf_build_get_property(project_name PROJECT_NAME)

add_custom_target(ota_image ALL
    COMMAND bash "${CMAKE_CURRENT_LIST_DIR}/scripts/make_ota_image.sh"
            "${build_dir}/${project_name}.bin"
            "${build_dir}/storage.bin"
            "${build_dir}/openp1bridge-ota.bin"
    # `app` is the ESP-IDF target that runs elf2image and produces
    # ${project_name}.bin. Without it, ota_image can run before the app binary
    # exists on a clean build.
    DEPENDS "${project_name}.elf" littlefs_storage_bin app
    WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}"
    COMMENT "Building combined OTA image (app + LittleFS)"
    VERBATIM
)
