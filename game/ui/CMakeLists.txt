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
# The City's GLB models, for every target that builds CITY_MODEL_SOURCES.
set(CITY_MODELS "${CMAKE_SOURCE_DIR}/tools/city-explorer/models/city-wall.glb"
	"${CMAKE_SOURCE_DIR}/tools/city-explorer/models/city-port.glb"
	"${CMAKE_SOURCE_DIR}/tools/city-explorer/models/city-bridges.glb"
	"${CMAKE_SOURCE_DIR}/tools/city-explorer/models/city-streets.glb"
	"${CMAKE_SOURCE_DIR}/tools/city-explorer/models/city-lanes.glb"
	"${CMAKE_SOURCE_DIR}/tools/city-explorer/models/city-hills.glb"
	"${CMAKE_SOURCE_DIR}/tools/city-explorer/models/city-arches.glb"
	"${CMAKE_SOURCE_DIR}/tools/city-explorer/models/city-sheds.glb"
	"${CMAKE_SOURCE_DIR}/tools/city-explorer/models/city-oddments.glb"
	"${CMAKE_SOURCE_DIR}/tools/city-explorer/models/city-supports.glb"
	"${CMAKE_SOURCE_DIR}/tools/city-explorer/models/city-flyovers.glb"
	"${CMAKE_SOURCE_DIR}/tools/city-explorer/models/city-fixtures.glb"
	"${CMAKE_SOURCE_DIR}/tools/city-explorer/models/city-rubble.glb")
foreach(model IN LISTS CITY_MODELS)
	if(NOT EXISTS "${model}")
		message(FATAL_ERROR "City model ${model} is missing. The game cannot draw its city without it.")
	endif()
endforeach()
set(city_models_dir "${CMAKE_CURRENT_BINARY_DIR}/citymodels")
set(city_models_script "${CMAKE_SOURCE_DIR}/cmake/CityModels.cmake")
list(JOIN CITY_MODELS "," city_models)
add_custom_command(OUTPUT "${city_models_dir}/citymodels.h"
	COMMAND "${CMAKE_COMMAND}" "-DOUTPUT=${city_models_dir}/citymodels.h" "-DMODELS=${city_models}"
		-P "${city_models_script}"
	DEPENDS "${city_models_script}" ${CITY_MODELS} VERBATIM)
add_custom_target(city_models DEPENDS "${city_models_dir}/citymodels.h")
set_source_files_properties(tileview/citymodel.cpp PROPERTIES
	INCLUDE_DIRECTORIES "${city_models_dir}" OBJECT_DEPENDS "${city_models_dir}/citymodels.h")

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
	general/startingbasescreen.cpp
	general/videoscreen.cpp
	general/messagelogscreen.cpp
	general/notificationscreen.cpp
	general/vehiclesheet.cpp
	general/transactioncontrol.cpp
	general/creditsmenu.cpp

	skirmish/skirmish.cpp
	skirmish/selectforces.cpp
	skirmish/mapselector.cpp

	tileview/battleplugin.cpp
	tileview/battletileview.cpp
	tileview/battleview.cpp
	${CITY_MODEL_SOURCES}
	tileview/cityexplorer.cpp
	tileview/cityfade.cpp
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
	general/startingbasescreen.h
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
	tileview/cityfade.h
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

add_dependencies(OpenApoc_GameUI city_models)
target_link_libraries(OpenApoc_GameUI PUBLIC OpenApoc_Library)
target_link_libraries(OpenApoc_GameUI PUBLIC OpenApoc_Framework)
target_link_libraries(OpenApoc_GameUI PUBLIC OpenApoc_GameState)
target_link_libraries(OpenApoc_GameUI PUBLIC OpenApoc_Forms)
set_source_files_properties(tileview/tileplugin.cpp PROPERTIES COMPILE_DEFINITIONS
	"TILE_PLUGIN_SUFFIX=\"${CMAKE_SHARED_MODULE_SUFFIX}\"")

if(NOT IOS)
	set(voxel_dir "${CMAKE_BINARY_DIR}/mods/voxel")
	add_library(OpenApoc_Voxel MODULE EXCLUDE_FROM_ALL tileview/voxel/plugin.cpp ${CITY_MODEL_SOURCES})
	add_dependencies(OpenApoc_Voxel city_models)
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
# CPU path available without EGL or Node, including the Metal build.
find_file(CITY_RENDERER_JS renderer.js PATHS "${CMAKE_SOURCE_DIR}/tools/city-explorer" NO_DEFAULT_PATH)
if(CITY_RENDERER_JS)
	find_package(OpenGL QUIET COMPONENTS EGL GLES3)
	if(APPLE AND NOT IOS)
		# macOS has neither library. ANGLE provides both over Metal: tools/fetch_angle.sh.
		set(ANGLE_DIR "${CMAKE_BINARY_DIR}/angle" CACHE PATH "ANGLE's include and lib folders")
		foreach(name EGL GLESv2)
			find_library(ANGLE_${name} ${name} PATHS "${ANGLE_DIR}/lib" NO_DEFAULT_PATH)
		endforeach()
		if(ANGLE_EGL AND ANGLE_GLESv2)
			add_library(OpenGL::EGL SHARED IMPORTED GLOBAL)
			add_library(OpenGL::GLES3 SHARED IMPORTED GLOBAL)
			set_target_properties(OpenGL::EGL PROPERTIES IMPORTED_LOCATION "${ANGLE_EGL}")
			set_target_properties(OpenGL::GLES3 PROPERTIES IMPORTED_LOCATION "${ANGLE_GLESv2}")
			target_include_directories(OpenGL::EGL INTERFACE "${ANGLE_DIR}/include")
			target_include_directories(OpenGL::GLES3 INTERFACE "${ANGLE_DIR}/include")
		endif()
	endif()
	find_program(CITY_NODE node)
	if(CITY_NODE AND TARGET OpenGL::EGL AND TARGET OpenGL::GLES3)
		get_filename_component(city_dir "${CITY_RENDERER_JS}" DIRECTORY)
		set(shader_baker "${CMAKE_SOURCE_DIR}/tools/bake_viewer_shaders.mjs")
		set(shader_inputs "${shader_baker}" "${CMAKE_SOURCE_DIR}/tools/bake_ground_fx.mjs"
			"${city_dir}/scene-light.js" "${city_dir}/surface-light.js" "${city_dir}/fields.js"
			"${city_dir}/wasteland.js"
			"${city_dir}/ground/casino.js" "${city_dir}/ground/burning.js")
		file(GLOB materials CONFIGURE_DEPENDS "${city_dir}/materials/*.js")
		list(APPEND shader_inputs ${materials})
		if(EXISTS "${city_dir}/study.js")
			list(APPEND shader_inputs "${city_dir}/study.js")
		endif()
		set(city_shaders "${CMAKE_CURRENT_BINARY_DIR}/cityshaders.h")
		add_custom_command(OUTPUT "${city_shaders}"
			COMMAND ${CITY_NODE} "${shader_baker}" "${CITY_RENDERER_JS}" "${city_shaders}" city
			DEPENDS "${CITY_RENDERER_JS}" ${shader_inputs} VERBATIM)
		# The Mac game links Apple's OpenGL, which exports the same names as ANGLE. Only the
		# modules use ANGLE there, and the game keeps its CPU inspection camera.
		if(NOT APPLE)
			target_sources(OpenApoc_GameUI PRIVATE tileview/citygl.cpp tileview/citybaked.cpp "${city_shaders}")
		endif()
		if(TARGET OpenApoc_Voxel)
			find_package(SDL2 REQUIRED)
			set(layers "${CMAKE_CURRENT_BINARY_DIR}/voxel/cityshaders.h")
			file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/voxel")
			add_custom_command(OUTPUT "${layers}"
				COMMAND ${CITY_NODE} "${shader_baker}" "${CITY_RENDERER_JS}" "${layers}" layers
				DEPENDS "${CITY_RENDERER_JS}" ${shader_inputs} VERBATIM)
			target_sources(OpenApoc_Voxel PRIVATE tileview/citygl.cpp "${layers}")
			target_include_directories(OpenApoc_Voxel PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/voxel" "${CMAKE_CURRENT_BINARY_DIR}")
			target_compile_definitions(OpenApoc_Voxel PRIVATE CITY_GLES)
			target_link_libraries(OpenApoc_Voxel PRIVATE OpenGL::GLES3 OpenGL::EGL SDL2::SDL2)
		endif()
		if(TARGET OpenApoc_Voxel AND EXISTS "${city_dir}/models/live.js")
			# The live city in 3D. It needs EGL, so it is built only with the GLES pass.
			set(live3d_dir "${CMAKE_BINARY_DIR}/mods/live3d")
			set(model_shaders "${CMAKE_CURRENT_BINARY_DIR}/live3d/modelshaders.h")
			set(live_shaders "${CMAKE_CURRENT_BINARY_DIR}/live3d/cityshaders.h")
			file(GLOB alien_inputs CONFIGURE_DEPENDS "${city_dir}/alien/*.mjs")
			list(APPEND shader_inputs ${alien_inputs} "${city_dir}/murk.js"
				"${city_dir}/reflections.js")
			file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/live3d")
			add_custom_command(OUTPUT "${live_shaders}"
				COMMAND ${CITY_NODE} "${shader_baker}" "${CITY_RENDERER_JS}" "${live_shaders}" live
				DEPENDS "${CITY_RENDERER_JS}" ${shader_inputs} VERBATIM)
			add_custom_command(OUTPUT "${model_shaders}"
				COMMAND ${CITY_NODE} "${shader_baker}" "${CITY_RENDERER_JS}" "${model_shaders}" models
				DEPENDS "${CITY_RENDERER_JS}" "${city_dir}/models/live.js" "${city_dir}/reflections.js"
					"${city_dir}/portals.js" "${city_dir}/curtain.js"
					${shader_inputs} VERBATIM)
			add_library(OpenApoc_Live3d MODULE EXCLUDE_FROM_ALL tileview/live3d/plugin.cpp
				tileview/live3d/air.cpp tileview/live3d/alien.cpp tileview/live3d/fleet.cpp
				tileview/live3d/gates.cpp tileview/live3d/toronto.cpp
				tileview/citybaked.cpp tileview/citygl.cpp
				tileview/citylight.cpp ${CITY_MODEL_SOURCES} "${live_shaders}" "${model_shaders}")
			add_dependencies(OpenApoc_Live3d city_models)
			target_include_directories(OpenApoc_Live3d PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/live3d"
				"${CMAKE_CURRENT_BINARY_DIR}")
			target_compile_definitions(OpenApoc_Live3d PRIVATE CITY_GLES)
			target_link_libraries(OpenApoc_Live3d PRIVATE OpenApoc_Library OpenApoc_Miniz
				Threads::Threads OpenGL::GLES3 OpenGL::EGL SDL2::SDL2)
			set_target_properties(OpenApoc_Live3d PROPERTIES OUTPUT_NAME tiles PREFIX ""
				LIBRARY_OUTPUT_DIRECTORY "$<1:${live3d_dir}>")
			configure_file(tileview/live3d/modinfo.xml "${live3d_dir}/modinfo.xml" COPYONLY)
			# The viewer's scene of the Alien Dimension. The game has no copy of its own.
			configure_file("${city_dir}/scenes/city-alien.bin" "${live3d_dir}/city-alien.bin" COPYONLY)
			# Old Toronto around the city, from tools/bake_toronto.py.
			configure_file("${city_dir}/scenes/toronto.bin" "${live3d_dir}/toronto.bin" COPYONLY)
			# The live battle, from the ground viewer's renderer.
			file(GLOB ground_inputs CONFIGURE_DEPENDS "${city_dir}/ground/*.js")
			set(battle_baker "${CMAKE_SOURCE_DIR}/tools/bake_battle_shaders.mjs")
			set(battle_out "${CMAKE_CURRENT_BINARY_DIR}/live3d")
			add_custom_command(OUTPUT "${battle_out}/groundshaders.h" "${battle_out}/groundart.h"
				COMMAND ${CITY_NODE} "${shader_baker}" "${city_dir}/ground/renderer.js"
					"${battle_out}/groundshaders.h" ground "${battle_out}/groundart.h"
				DEPENDS ${shader_inputs} ${ground_inputs} VERBATIM)
			add_custom_command(OUTPUT "${battle_out}/unitshaders.h"
				COMMAND ${CITY_NODE} "${battle_baker}" "${city_dir}" "${battle_out}/unitshaders.h"
				DEPENDS "${battle_baker}" ${shader_inputs} ${ground_inputs}
					"${city_dir}/models/live.js" VERBATIM)
			file(GLOB_RECURSE stamp_inputs CONFIGURE_DEPENDS "${city_dir}/ground/props/*.js"
				"${city_dir}/materials/*.js" "${city_dir}/models/glb/*.glb")
			add_custom_command(OUTPUT "${battle_out}/battlestamps.h"
				COMMAND ${CITY_NODE} "${city_dir}/ground/stamps.mjs" header
					"${battle_out}/battlestamps.h"
				DEPENDS "${city_dir}/ground/stamps.mjs" "${city_dir}/ground/live.mjs"
					"${city_dir}/ground/assemble.py" "${city_dir}/models/checklist.json"
					"${CMAKE_SOURCE_DIR}/tools/bake_battle3d.py"
					"${CMAKE_SOURCE_DIR}/tools/bake_battle_models.py"
					${ground_inputs} ${stamp_inputs} VERBATIM)
			target_sources(OpenApoc_Live3d PRIVATE tileview/live3d/battle.cpp
				tileview/live3d/battletiles.cpp tileview/live3d/people.cpp tileview/groundgl.cpp
				tileview/groundmesh.cpp tileview/groundfx.cpp tileview/groundlighting.cpp
				tileview/groundmotion.cpp "${battle_out}/groundshaders.h"
				"${battle_out}/groundart.h" "${battle_out}/unitshaders.h"
				"${battle_out}/battlestamps.h")
			set_source_files_properties(tileview/groundgl.cpp PROPERTIES COMPILE_DEFINITIONS GROUND_FX)
		endif()
		if(NOT APPLE AND EXISTS "${city_dir}/models/legacy-craft.glb")
			set(fleet "${CMAKE_CURRENT_BINARY_DIR}/cityfleet.h")
			set(controls "${CMAKE_CURRENT_BINARY_DIR}/citycontrols.h")
			set(baker "${CMAKE_SOURCE_DIR}/tools/bake_city_fleet.mjs")
			add_custom_command(OUTPUT "${fleet}" "${controls}"
				COMMAND ${CITY_NODE} "${baker}" "${city_dir}" "${fleet}" "${controls}"
				DEPENDS "${baker}" "${CITY_RENDERER_JS}" "${city_dir}/scene-light.js"
					"${city_dir}/models/legacy-craft.glb" "${city_dir}/models/old-craft.js"
					"${city_dir}/models/validate.mjs" "${city_dir}/models/spec.json"
					"${city_dir}/flight.js" "${city_dir}/explore.template" VERBATIM)
			target_sources(OpenApoc_GameUI PRIVATE tileview/cityflight.cpp "${fleet}" "${controls}")
			target_compile_definitions(OpenApoc_GameUI PUBLIC CITY_FLIGHT)
		endif()
		set(ground_js "${city_dir}/ground/renderer.js")
		if(NOT APPLE AND EXISTS "${ground_js}")
			set(ground_shaders "${CMAKE_CURRENT_BINARY_DIR}/groundshaders.h")
			set(fx_art)
			if(EXISTS "${city_dir}/ground/effects.js")
				set(fx_art "${CMAKE_CURRENT_BINARY_DIR}/groundart.h")
				list(APPEND shader_inputs "${city_dir}/ground/effects.js" "${city_dir}/ground/arms.js"
					"${city_dir}/ground/battle.js" "${city_dir}/ground/looks.js" "${city_dir}/ground/lamps.js")
				target_sources(OpenApoc_GameUI PRIVATE tileview/groundfx.cpp "${fx_art}")
				target_compile_definitions(OpenApoc_GameUI INTERFACE GROUND_FX)
				set_source_files_properties(tileview/groundgl.cpp PROPERTIES COMPILE_DEFINITIONS GROUND_FX)
			endif()
			add_custom_command(OUTPUT "${ground_shaders}" ${fx_art}
				COMMAND ${CITY_NODE} "${shader_baker}" "${ground_js}" "${ground_shaders}" ground ${fx_art}
				DEPENDS "${ground_js}" ${shader_inputs} VERBATIM)
			target_sources(OpenApoc_GameUI PRIVATE tileview/groundgl.cpp tileview/groundmesh.cpp
				tileview/groundmotion.cpp tileview/groundlighting.cpp "${ground_shaders}")
			target_compile_definitions(OpenApoc_GameUI PUBLIC GROUND_GLES)
		endif()
		if(NOT APPLE)
			target_include_directories(OpenApoc_GameUI PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
			target_link_libraries(OpenApoc_GameUI PRIVATE OpenGL::GLES3 OpenGL::EGL)
			target_compile_definitions(OpenApoc_GameUI PUBLIC CITY_GLES)
		endif()
	endif()
endif()

# version.h is used in the main menu, and that's generated in the bin dir
target_include_directories(OpenApoc_GameUI PRIVATE ${CMAKE_BINARY_DIR})

if (USE_PCH)
	target_precompile_headers(OpenApoc_GameUI PUBLIC gameui_pch.h)
endif()
