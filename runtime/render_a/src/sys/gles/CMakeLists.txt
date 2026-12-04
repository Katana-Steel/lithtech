project(LIB_D3D9GLES)

if(EMSCRIPTEN)
	# Emscripten has the GLES3 headers and the WebGL 2 implementation; the d3d9.h header comes
	# from the dxvk-native headers (see web/scripts/container-build.sh).
	find_file(D3D9_HEADER d3d9.h PATHS ${DXVK_INCLUDE_DIRS} NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
	set(PLATFORM_SRC d3d9_gles_platform_web.cpp)
else()
	find_package(SDL2 REQUIRED)
	set(PLATFORM_SRC d3d9_gles_platform_sdl.cpp)
endif()

set(GEN_DIR ${CMAKE_CURRENT_BINARY_DIR}/gen)
set(GEN_HEADER ${GEN_DIR}/d3d9_unsupported.h)
add_custom_command(OUTPUT ${GEN_HEADER}
	COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/gen-d3d9-unsupported.mjs ${D3D9_HEADER} ${GEN_HEADER}
	DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/gen-d3d9-unsupported.mjs ${CMAKE_CURRENT_SOURCE_DIR}/d3d9-header.mjs ${D3D9_HEADER}
	COMMENT "Generating the D3D9 unsupported-method base classes")

add_library(${PROJECT_NAME} STATIC
	${GEN_HEADER}
	d3d9_gles.cpp
	d3d9_gles_device.cpp
	d3d9_gles_ffp.cpp
	d3d9_gles_ps.cpp
	d3d9_gles_resources.cpp
	${PLATFORM_SRC})

target_include_directories(${PROJECT_NAME} PRIVATE ${GEN_DIR} ${DXVK_INCLUDE_DIRS} ${GLES3_INCLUDE_DIR} ${SDL2_INCLUDE_DIRS})
target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Werror)
target_link_libraries(${PROJECT_NAME} PUBLIC ${ANGLE_GLESV2_LIBRARY})

if(NOT EMSCRIPTEN)
	# Pixel test of the subset: d3dgl_pixel_test draws known textures and checks the back buffer.
	add_executable(d3dgl_pixel_test test/d3dgl_pixel_test.cpp)
	target_include_directories(d3dgl_pixel_test PRIVATE ${DXVK_INCLUDE_DIRS} ${GLES3_INCLUDE_DIR} ${SDL2_INCLUDE_DIRS})
	target_compile_options(d3dgl_pixel_test PRIVATE -Wall -Werror)
	target_link_libraries(d3dgl_pixel_test PRIVATE ${PROJECT_NAME} ${SDL2_LIBRARIES})
	if(APPLE)
		set_target_properties(d3dgl_pixel_test PROPERTIES BUILD_RPATH "@executable_path")
	endif()
endif()
