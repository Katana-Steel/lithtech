# Runs at the end of the top-level CMakeLists.txt, when all targets exist.
# The engine is a MAIN_MODULE=2: it exports only the symbols that the side modules import.
set(WEB_SIDE_MODULES TRON_ClientShellDLL TRON_ObjectDLL NOLF2_ClientFXDLL)
set(WEB_MAIN_EXPORTS "${CMAKE_BINARY_DIR}/web/main-exports.json")
set(_side_files)
foreach(_t IN LISTS WEB_SIDE_MODULES)
  list(APPEND _side_files "$<TARGET_FILE:${_t}>")
endforeach()
# The FFmpeg side module of the movies is linked to the engine; the engine must export its imports too.
if(LT_VIDEO_FFMPEG)
  list(APPEND _side_files ${FFMPEG_BINK_LIBRARIES})
endif()
add_custom_command(OUTPUT "${WEB_MAIN_EXPORTS}"
  COMMAND ${NODE_EXECUTABLE} "${LITHTECH_WEB_DIR}/../scripts/side-imports.mjs" --exports "${WEB_MAIN_EXPORTS}" ${_side_files}
  DEPENDS ${WEB_SIDE_MODULES} ${FFMPEG_BINK_LIBRARIES} "${LITHTECH_WEB_DIR}/../scripts/side-imports.mjs"
  COMMENT "Listing the symbols that the side modules import")
add_custom_target(web_main_exports DEPENDS "${WEB_MAIN_EXPORTS}")
add_dependencies(EXE_Lithtech web_main_exports)
set_property(TARGET EXE_Lithtech APPEND PROPERTY LINK_DEPENDS "${WEB_MAIN_EXPORTS}")
target_link_options(EXE_Lithtech PRIVATE "SHELL:-sEXPORTED_FUNCTIONS=@${WEB_MAIN_EXPORTS}")
# An ES module, so that Node and a module Worker can import it.
set_target_properties(EXE_Lithtech PROPERTIES SUFFIX ".mjs")

# CRes is compiled into the engine. Its static constructor fills the string table, so link the whole
# archive. CShell gets the strings with dlsym(<engine handle>, "LoadString").
target_link_libraries(EXE_Lithtech "$<LINK_LIBRARY:WHOLE_ARCHIVE,TRON_ClientRes>")

# Web-only engine code: input from the page, and the OpenAL subset that plays on the page.
target_sources(EXE_Lithtech PRIVATE "${LITHTECH_WEB_DIR}/../engine/web_input.cpp" "${LITHTECH_WEB_DIR}/../engine/web_al.cpp"
  "${LITHTECH_WEB_DIR}/../engine/web_reload.cpp")
# Side module reset after the engine closes a module (dlclose does nothing in Emscripten).
# DLL_Server also compiles the library loader, but only the engine links the reset.
target_compile_definitions(EXE_Lithtech PRIVATE LT_WEB_MODULE_RESET)
target_link_options(EXE_Lithtech PRIVATE "--js-library=${LITHTECH_WEB_DIR}/../engine/web_reload.js")
set_property(TARGET EXE_Lithtech APPEND PROPERTY LINK_DEPENDS "${LITHTECH_WEB_DIR}/../engine/web_reload.js")
target_include_directories(EXE_Lithtech PRIVATE "${LITHTECH_WEB_DIR}/../engine")
