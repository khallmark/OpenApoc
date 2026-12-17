option(BUILD_EXTRACTOR "Build the initial gamestate extractor tool" ON)
option(BUILD_IMAGEDUMP "Build a tool that dumps apoc images as png files" ON)
option(BUILD_GAMESTATESERIALIZEGEN "Build a that regenerates the gamestate
serialization code" ON)
option(BUILD_EDITOR "Build the gamestate editor tool" OFF)
option(BUILD_DUMPEVERYTHING "Tool that dumps all known images" OFF)
option(BUILD_SERIALIZATIONTOOL "Tool to work with serialized gamestate
archives" ON)


if(BUILD_EXTRACTOR)
		add_subdirectory(extractors)
endif()

if(BUILD_EDITOR)
		add_subdirectory(editor)
endif()

if (BUILD_IMAGEDUMP)
		add_subdirectory(imagedump)
endif()

if (BUILD_DUMPEVERYTHING)
		add_subdirectory(dump_everything)
endif()

if (BUILD_SERIALIZATIONTOOL)
		add_subdirectory(serialization_tool)
endif()

if (BUILD_LAUNCHER)
		add_subdirectory(launcher)
endif()

get_target_property(ui_definitions OpenApoc_GameUI COMPILE_DEFINITIONS)
if("GROUND_GLES" IN_LIST ui_definitions AND "CITY_FLIGHT" IN_LIST ui_definitions)
	find_package(ZLIB QUIET)
	find_package(PkgConfig QUIET)
	if(PkgConfig_FOUND)
		pkg_check_modules(RSVG QUIET IMPORTED_TARGET librsvg-2.0>=2.46)
	endif()
	if(ZLIB_FOUND AND RSVG_FOUND)
		add_executable(OpenApoc_Explorer EXCLUDE_FROM_ALL citypreview.cpp)
		target_include_directories(OpenApoc_Explorer PRIVATE "${CMAKE_BINARY_DIR}/game/ui")
		target_link_libraries(OpenApoc_Explorer PRIVATE OpenApoc_GameUI ZLIB::ZLIB PkgConfig::RSVG)
		set(CHARACTER_VIEWER_JS "" CACHE FILEPATH "Tactical roster viewer.js for the native explorer")
		if(CHARACTER_VIEWER_JS)
			find_package(OpenGL REQUIRED COMPONENTS EGL GLES3)
			find_package(PNG REQUIRED)
			pkg_check_modules(WEBP REQUIRED IMPORTED_TARGET libwebp)
			get_filename_component(roster "${CHARACTER_VIEWER_JS}" DIRECTORY)
			set(shaders "${CMAKE_CURRENT_BINARY_DIR}/charactershaders.h")
			add_custom_command(OUTPUT "${shaders}"
				COMMAND ${CITY_NODE} "${CMAKE_CURRENT_SOURCE_DIR}/character_shaders.mjs" "${roster}" "${shaders}"
				DEPENDS character_shaders.mjs "${CHARACTER_VIEWER_JS}" "${roster}/rig.js" VERBATIM)
			target_sources(OpenApoc_Explorer PRIVATE character.cpp characterstudy.cpp roster.cpp "${shaders}")
			target_compile_definitions(OpenApoc_Explorer PRIVATE CHARACTER_VIEWER)
			target_include_directories(OpenApoc_Explorer PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
			target_link_libraries(OpenApoc_Explorer PRIVATE PNG::PNG PkgConfig::WEBP OpenGL::GLES3 OpenGL::EGL)
			add_custom_target(check_character_pixels
				COMMAND ${CITY_NODE} "${CMAKE_CURRENT_SOURCE_DIR}/check_character_pixels.mjs" "${roster}" "$<TARGET_FILE:OpenApoc_Explorer>"
				DEPENDS OpenApoc_Explorer USES_TERMINAL VERBATIM)
		endif()
		set_target_properties(OpenApoc_Explorer PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
	endif()
endif()

# GameState serialization code generator isn't optional
add_subdirectory(code_generators)
