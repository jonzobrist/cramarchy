find_program(SWIFTC swiftc REQUIRED)
set(core_dir "${CMAKE_CURRENT_LIST_DIR}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${core_dir}/sources.txt")
file(STRINGS "${core_dir}/sources.txt" core_files)
list(TRANSFORM core_files PREPEND "${core_dir}/../third_party/cra/Packages/CraCore/Sources/CraCore/")
list(TRANSFORM core_files APPEND ".swift")
# Linux Foundation provides the geometry types used by these two layouts.
foreach(layout IN ITEMS FavoritesLayout SidebarDensity)
    set(source "${core_dir}/../third_party/cra/Packages/CraCore/Sources/CraCore/${layout}.swift")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
    file(READ "${source}" swift)
    string(REPLACE "import CoreGraphics" "import Foundation" swift "${swift}")
    set(generated "${CMAKE_CURRENT_BINARY_DIR}/${layout}.swift")
    file(CONFIGURE OUTPUT "${generated}" CONTENT "@swift@" @ONLY)
    list(REMOVE_ITEM core_files "${source}")
    list(APPEND core_files "${generated}")
endforeach()
set(sidebar_model "${core_dir}/../third_party/cra/Packages/CraCore/Sources/CraCore/SidebarModel.swift")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${sidebar_model}" "${core_dir}/search-engine.sh")
execute_process(COMMAND sh "${core_dir}/search-engine.sh" "${sidebar_model}"
    OUTPUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/SearchEngine.swift" COMMAND_ERROR_IS_FATAL ANY)
list(APPEND core_files "${core_dir}/Bridge.swift" "${CMAKE_CURRENT_BINARY_DIR}/SearchEngine.swift")
set(core_lib "${CMAKE_CURRENT_BINARY_DIR}/libCramarchyCore.so")
# Swift 6.1 static archives carry legacy non-loadable ARM metadata that
# recent GNU binutils cannot parse. Keep the executable sections unchanged.
if(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
    find_program(LLVM_OBJCOPY llvm-objcopy REQUIRED)
    set(fix_attributes COMMAND "${LLVM_OBJCOPY}" --remove-section=.ARM.attributes "${core_lib}")
endif()
add_custom_command(OUTPUT "${core_lib}"
    COMMAND "${SWIFTC}" -swift-version 5 -O -use-ld=lld -static-stdlib -emit-library
            -module-name CraCore -module-cache-path "${CMAKE_CURRENT_BINARY_DIR}/swift-cache"
            -Xlinker -soname -Xlinker libCramarchyCore.so
            ${core_files} -o "${core_lib}"
    ${fix_attributes}
    DEPENDS ${core_files} "${core_dir}/sources.txt" "${core_dir}/core.cmake"
    VERBATIM)
add_custom_target(build_core DEPENDS "${core_lib}")
add_library(CramarchyCore SHARED IMPORTED)
set_target_properties(CramarchyCore PROPERTIES IMPORTED_LOCATION "${core_lib}")
add_dependencies(CramarchyCore build_core)
install(FILES "${core_lib}" DESTINATION "${CMAKE_INSTALL_LIBDIR}/cramarchy")
install(FILES "${core_dir}/LICENSE.swift-runtime" DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/cramarchy")
