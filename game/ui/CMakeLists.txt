# project name, and type
PROJECT(OpenApoc_GameUI CXX C)

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package (Threads REQUIRED)

set(CITY_MODEL_SOURCES
	tileview/cityarchitecture.cpp
	tileview/citydistricts.cpp
	tileview/citybuildings.cpp
	tileview/citymesh.cpp
	tileview/citymodel.cpp
	tileview/citymodules.cpp
	tileview/cityplant.cpp
	tileview/cityroads.cpp
	tileview/citysurface.cpp
	tileview/citytransit.cpp
	tileview/cityvegetation.cpp)

set (GAMEUI_SOURCE_FILES
	base/aliencontainmentscreen.cpp
	base/basescreen.cpp
	base/basestage.cpp
	base/buyandsellscreen.cpp
	base/recruitscreen.cpp
	base/researchscreen.cpp
	base/researchselect.cpp
	base/transactionscreen.cpp
	base/transferscreen.cpp
	base/vequipscreen.cpp

	battle/battlebriefing.cpp
	battle/battledebriefing.cpp
	battle/battleprestart.cpp
	battle/battleturnbasedconfirmbox.cpp

	city/basebuyscreen.cpp
	city/baseselectscreen.cpp
	city/bribescreen.cpp
	city/diplomatictreatyscreen.cpp
	city/buildingscreen.cpp
	city/alertscreen.cpp
	city/infiltrationscreen.cpp
	city/basedefensescreen.cpp
	city/scorescreen.cpp
	city/weeklyfundingscreen.cpp

	components/agentassignment.cpp
	components/basegraphics.cpp
	components/controlgenerator.cpp
	components/equipscreen.cpp
	components/locationscreen.cpp

	debugtools/debugmenu.cpp
	debugtools/formpreview.cpp
	debugtools/imagepreview.cpp

	general/aequipscreen.cpp
	general/aequipmentsheet.cpp
	general/agentsheet.cpp
	general/difficultymenu.cpp
	general/ingameoptions.cpp
	general/moreoptions.cpp
	general/cheatoptions.cpp
	general/loadingscreen.cpp
	general/mainmenu.cpp
	general/messagebox.cpp
	general/optionsmenu.cpp
	general/savemenu.cpp
	general/videoscreen.cpp
	general/messagelogscreen.cpp
	general/notificationscreen.cpp
	general/vehiclesheet.cpp
	general/transactioncontrol.cpp
	general/creditsmenu.cpp

	skirmish/skirmish.cpp
	skirmish/selectforces.cpp
	skirmish/mapselector.cpp

	tileview/battletileview.cpp
	tileview/battleview.cpp
	${CITY_MODEL_SOURCES}
	tileview/cityexplorer.cpp
	tileview/citytileview.cpp
	tileview/cityview.cpp
	tileview/tileplugin.cpp
	tileview/tileview.cpp

	ufopaedia/ufopaediacategoryview.cpp
	ufopaedia/ufopaediaview.cpp

	boot.cpp)
source_group(gamestate\\sources FILES ${GAMEUI_SOURCE_FILES})
set (GAMEUI_HEADER_FILES

	base/aliencontainmentscreen.h
	base/basescreen.h
	base/basestage.h
	base/buyandsellscreen.h
	base/recruitscreen.h
	base/researchscreen.h
	base/researchselect.h
	base/transactionscreen.h
	base/transferscreen.h
	base/vequipscreen.h

	battle/battlebriefing.h
	battle/battledebriefing.h
	battle/battleprestart.h
	battle/battleturnbasedconfirmbox.h

	city/basebuyscreen.h
	city/baseselectscreen.h
	city/bribescreen.h
	city/diplomatictreatyscreen.h
	city/buildingscreen.h
	city/alertscreen.h
	city/infiltrationscreen.h
	city/basedefensescreen.h
	city/scorescreen.h
	city/weeklyfundingscreen.h

	components/agentassignment.h
	components/basegraphics.h
	components/controlgenerator.h
	components/equipscreen.h
	components/locationscreen.h

	debugtools/debugmenu.h
	debugtools/formpreview.h
	debugtools/imagepreview.h

	general/aequipscreen.h
	general/aequipmentsheet.h
	general/agentsheet.h
	general/difficultymenu.h
	general/ingameoptions.h
	general/moreoptions.h
	general/cheatoptions.h
	general/loadingscreen.h
	general/mainmenu.h
	general/messagebox.h
	general/optionsmenu.h
	general/savemenu.h
	general/videoscreen.h
	general/messagelogscreen.h
	general/notificationscreen.h
	general/vehiclesheet.h
	general/transactioncontrol.h
	general/creditsmenu.h

	skirmish/skirmish.h
	skirmish/selectforces.h
	skirmish/mapselector.h

	tileview/battletileview.h
	tileview/battleview.h
	tileview/cityexplorer.h
	tileview/citymesh.h
	tileview/citymodel.h
	tileview/cityraster.h
	tileview/citytileview.h
	tileview/cityview.h
	tileview/tileview.h

	ufopaedia/ufopaediacategoryview.h
	ufopaedia/ufopaediaview.h

	boot.h)
source_group(gamestate\\headers FILES ${GAMEUI_HEADER_FILES})

list(APPEND ALL_SOURCE_FILES ${GAMEUI_SOURCE_FILES})
list(APPEND ALL_HEADER_FILES ${GAMEUI_HEADER_FILES})

add_library(OpenApoc_GameUI STATIC ${GAMEUI_SOURCE_FILES}
		${GAMEUI_HEADER_FILES})

target_link_libraries(OpenApoc_GameUI PUBLIC OpenApoc_Library)
target_link_libraries(OpenApoc_GameUI PUBLIC OpenApoc_Framework)
target_link_libraries(OpenApoc_GameUI PUBLIC OpenApoc_GameState)
target_link_libraries(OpenApoc_GameUI PUBLIC OpenApoc_Forms)
set_source_files_properties(tileview/tileplugin.cpp PROPERTIES COMPILE_DEFINITIONS
	"TILE_PLUGIN_SUFFIX=\"${CMAKE_SHARED_MODULE_SUFFIX}\"")

if(NOT IOS)
	set(voxel_dir "${CMAKE_BINARY_DIR}/mods/voxel")
	add_library(OpenApoc_Voxel MODULE EXCLUDE_FROM_ALL tileview/voxel/plugin.cpp ${CITY_MODEL_SOURCES})
	target_link_libraries(OpenApoc_Voxel PRIVATE OpenApoc_Library Threads::Threads)
	# The loader looks beside modinfo.xml, including on multi-config generators.
	set_target_properties(OpenApoc_Voxel PROPERTIES OUTPUT_NAME tiles PREFIX ""
		LIBRARY_OUTPUT_DIRECTORY "$<1:${voxel_dir}>")
	configure_file(tileview/voxel/modinfo.xml "${voxel_dir}/modinfo.xml" COPYONLY)
	# Never archive the whole mod directory: a local install may contain private models.dat.
	add_custom_target(package_voxel_mod
		COMMAND "${CMAKE_COMMAND}" -E tar cf "${CMAKE_BINARY_DIR}/voxel.zip" --format=zip
			voxel/modinfo.xml "voxel/$<TARGET_FILE_NAME:OpenApoc_Voxel>"
		WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/mods"
		DEPENDS OpenApoc_Voxel VERBATIM)
endif()

# Build the optional city pass from the WebGL viewer's shader source. Keep the
# CPU path available on platforms without EGL, including the Metal build.
find_file(CITY_RENDERER_JS renderer.js PATHS "${CMAKE_SOURCE_DIR}/tools/city-explorer" NO_DEFAULT_PATH)
if(CITY_RENDERER_JS)
	find_package(OpenGL QUIET COMPONENTS EGL GLES3)
	if(TARGET OpenGL::EGL AND TARGET OpenGL::GLES3)
		find_program(CITY_NODE node REQUIRED)
		get_filename_component(city_dir "${CITY_RENDERER_JS}" DIRECTORY)
		set(shader_baker "${CMAKE_SOURCE_DIR}/tools/bake_viewer_shaders.mjs")
		set(shader_inputs "${shader_baker}" "${CMAKE_SOURCE_DIR}/tools/bake_ground_fx.mjs")
		if(EXISTS "${city_dir}/study.js")
			list(APPEND shader_inputs "${city_dir}/study.js")
		endif()
		set(city_shaders "${CMAKE_CURRENT_BINARY_DIR}/cityshaders.h")
		add_custom_command(OUTPUT "${city_shaders}"
			COMMAND ${CITY_NODE} "${shader_baker}" "${CITY_RENDERER_JS}" "${city_shaders}" city
			DEPENDS "${CITY_RENDERER_JS}" ${shader_inputs} VERBATIM)
		target_sources(OpenApoc_GameUI PRIVATE tileview/citygl.cpp tileview/citybaked.cpp "${city_shaders}")
		if(TARGET OpenApoc_Voxel)
			find_package(SDL2 REQUIRED)
			set(layers "${CMAKE_CURRENT_BINARY_DIR}/voxel/cityshaders.h")
			add_custom_command(OUTPUT "${layers}"
				COMMAND ${CITY_NODE} "${shader_baker}" "${CITY_RENDERER_JS}" "${layers}" layers
				DEPENDS "${CITY_RENDERER_JS}" ${shader_inputs} VERBATIM)
			target_sources(OpenApoc_Voxel PRIVATE tileview/citygl.cpp "${layers}")
			target_include_directories(OpenApoc_Voxel PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/voxel" "${CMAKE_CURRENT_BINARY_DIR}")
			target_compile_definitions(OpenApoc_Voxel PRIVATE CITY_GLES)
			target_link_libraries(OpenApoc_Voxel PRIVATE OpenGL::GLES3 OpenGL::EGL SDL2::SDL2)
		endif()
		if(EXISTS "${city_dir}/craft.js")
			set(fleet "${CMAKE_CURRENT_BINARY_DIR}/cityfleet.h")
			set(controls "${CMAKE_CURRENT_BINARY_DIR}/citycontrols.h")
			set(baker "${CMAKE_SOURCE_DIR}/tools/bake_city_fleet.mjs")
			add_custom_command(OUTPUT "${fleet}" "${controls}"
				COMMAND ${CITY_NODE} "${baker}" "${city_dir}" "${fleet}" "${controls}"
				DEPENDS "${baker}" "${CITY_RENDERER_JS}" "${city_dir}/craft.js"
					"${city_dir}/flight.js" "${city_dir}/explore.template" VERBATIM)
			target_sources(OpenApoc_GameUI PRIVATE tileview/cityflight.cpp "${fleet}" "${controls}")
			target_compile_definitions(OpenApoc_GameUI PUBLIC CITY_FLIGHT)
		endif()
		set(ground_js "${city_dir}/ground/renderer.js")
		if(EXISTS "${ground_js}")
			set(ground_shaders "${CMAKE_CURRENT_BINARY_DIR}/groundshaders.h")
			set(fx_art)
			if(EXISTS "${city_dir}/ground/effects.js")
				set(fx_art "${CMAKE_CURRENT_BINARY_DIR}/groundart.h")
				list(APPEND shader_inputs "${city_dir}/ground/effects.js" "${city_dir}/ground/arms.js"
					"${city_dir}/ground/battle.js")
				target_sources(OpenApoc_GameUI PRIVATE tileview/groundfx.cpp "${fx_art}")
				target_compile_definitions(OpenApoc_GameUI INTERFACE GROUND_FX)
				set_source_files_properties(tileview/groundgl.cpp PROPERTIES COMPILE_DEFINITIONS GROUND_FX)
			endif()
			add_custom_command(OUTPUT "${ground_shaders}" ${fx_art}
				COMMAND ${CITY_NODE} "${shader_baker}" "${ground_js}" "${ground_shaders}" ground ${fx_art}
				DEPENDS "${ground_js}" ${shader_inputs} VERBATIM)
			target_sources(OpenApoc_GameUI PRIVATE tileview/groundgl.cpp tileview/groundmesh.cpp
				tileview/groundmotion.cpp "${ground_shaders}")
			target_compile_definitions(OpenApoc_GameUI PUBLIC GROUND_GLES)
		endif()
		target_include_directories(OpenApoc_GameUI PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
		target_link_libraries(OpenApoc_GameUI PRIVATE OpenGL::GLES3 OpenGL::EGL)
		target_compile_definitions(OpenApoc_GameUI PUBLIC CITY_GLES)
	endif()
endif()

# version.h is used in the main menu, and that's generated in the bin dir
target_include_directories(OpenApoc_GameUI PRIVATE ${CMAKE_BINARY_DIR})

if (USE_PCH)
	target_precompile_headers(OpenApoc_GameUI PUBLIC gameui_pch.h)
endif()
