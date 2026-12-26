#include "framework/options.h"
#include "framework/logger.h"
#include "library/strings_format.h"
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

namespace
{
using namespace OpenApoc;
void dumpOption(const ConfigOptionInt &opt)
{
	LogInfo("OPTION \"{0}.{1}\" = {2}", opt.getSection(), opt.getName(), opt.get());
}
void dumpOption(const ConfigOptionBool &opt)
{
	LogInfo("OPTION \"{0}.{1}\" = {2}", opt.getSection(), opt.getName(),
	        opt.get() ? "true" : "false");
}
void dumpOption(const ConfigOptionFloat &opt)
{
	LogInfo("OPTION \"{0}.{1}\" = {2}", opt.getSection(), opt.getName(), opt.get());
}
void dumpOption(const ConfigOptionString &opt)
{
	LogInfo("OPTION \"{0}.{1}\" = \"{2}\"", opt.getSection(), opt.getName(), opt.get());
}

} // anonymous namespace

namespace OpenApoc::Options
{
void dumpOptionsToLog()
{
	dumpOption(dataPathOption);
	dumpOption(cdPathOption);
	dumpOption(threadPoolSizeOption);
	dumpOption(renderersOption);
	dumpOption(glProfileOption);
	dumpOption(audioBackendsOption);
	dumpOption(audioGlobalGainOption);
	dumpOption(audioSampleGainOption);
	dumpOption(audioMusicGainOption);
	dumpOption(audioConcurrentSampleCount);
	dumpOption(screenWidthOption);
	dumpOption(screenHeightOption);
	dumpOption(screenModeOption);
	dumpOption(screenDisplayNumberOption);
	dumpOption(screenTileOption);
	dumpOption(screenScaleXOption);
	dumpOption(screenScaleYOption);
	dumpOption(screenAutoScale);
	dumpOption(screenUiScaleOption);
	dumpOption(languageOption);
	dumpOption(mouseCaptureOption);

	dumpOption(targetFPS);
	dumpOption(simSpeed);
	dumpOption(renderFPS);
	dumpOption(scrollSpeed);
	dumpOption(frameLimit);
	dumpOption(swapInterval);
	dumpOption(profileFrames);

	dumpOption(autoScrollOption);
	dumpOption(actionMusicOption);
	dumpOption(autoExecuteOption);
	dumpOption(toolTipDelay);

	dumpOption(optionPauseOnUfoSpotted);
	dumpOption(optionPauseOnVehicleLightDamage);
	dumpOption(optionPauseOnVehicleModerateDamage);
	dumpOption(optionPauseOnVehicleHeavyDamage);
	dumpOption(optionPauseOnVehicleDestroyed);
	dumpOption(optionPauseOnVehicleEscaping);
	dumpOption(optionPauseOnVehicleNoAmmo);
	dumpOption(optionPauseOnVehicleLowFuel);
	dumpOption(optionPauseOnAgentDiedCity);
	dumpOption(optionPauseOnAgentArrived);
	dumpOption(optionPauseOnCargoArrived);
	dumpOption(optionPauseOnTransferArrived);
	dumpOption(optionPauseOnRecoveryArrived);
	dumpOption(optionPauseOnVehicleRepaired);
	dumpOption(optionPauseOnVehicleRearmed);
	dumpOption(optionPauseOnNotEnoughAmmo);
	dumpOption(optionPauseOnVehicleRefuelled);
	dumpOption(optionPauseOnNotEnoughFuel);
	dumpOption(optionPauseOnUnauthorizedVehicle);
	dumpOption(optionPauseOnBaseDestroyed);
	dumpOption(optionPauseOnHostileSpotted);
	dumpOption(optionPauseOnHostileDied);
	dumpOption(optionPauseOnUnknownDied);
	dumpOption(optionPauseOnAgentDiedBattle);
	dumpOption(optionPauseOnAgentBrainsucked);
	dumpOption(optionPauseOnAgentCriticallyWounded);
	dumpOption(optionPauseOnAgentBadlyInjured);
	dumpOption(optionPauseOnAgentInjured);
	dumpOption(optionPauseOnAgentUnderFire);
	dumpOption(optionPauseOnAgentUnconscious);
	dumpOption(optionPauseOnAgentLeftCombat);
	dumpOption(optionPauseOnAgentFrozen);
	dumpOption(optionPauseOnAgentBerserk);
	dumpOption(optionPauseOnAgentPanicked);
	dumpOption(optionPauseOnAgentPanicOver);
	dumpOption(optionPauseOnAgentPsiAttacked);
	dumpOption(optionPauseOnAgentPsiControlled);
	dumpOption(optionPauseOnAgentPsiOver);

	dumpOption(optionDebugCommandsVisible);
	dumpOption(optionDebugTileDump);
	dumpOption(optionUFODamageModel);
	dumpOption(optionInstantExplosionDamage);
	dumpOption(optionGravliftSounds);
	dumpOption(optionNoScrollSounds);
	dumpOption(chooseStartingBaseLocation);
	dumpOption(customStartingBaseLayout);
	dumpOption(optionNoInstantThrows);
	dumpOption(optionFerryChecksRelationshipWhenBuying);
	dumpOption(optionAllowManualCityTeleporters);
	dumpOption(optionAllowManualCargoFerry);
	dumpOption(optionAllowSoldierTaxiUse);
	dumpOption(optionAllowUnloadingClips);
	dumpOption(optionPayloadExplosion);
	dumpOption(optionDisplayUnitPaths);
	dumpOption(optionAdditionalUnitIcons);
	dumpOption(optionAllowForceFiringParallel);
	dumpOption(optionAllowAttackingOwnedVehicles);
	dumpOption(optionCallExistingFerry);
	dumpOption(optionAlternateVehicleShieldSound);
	dumpOption(optionEnableAgentTemplates);
	dumpOption(optionStoreDroppedEquipment);
	dumpOption(optionFallingGroundVehicles);

	dumpOption(optionEnforceCargoLimits);
	dumpOption(optionAllowNearbyVehicleLootPickup);
	dumpOption(optionAllowBuildingLootDeposit);
	dumpOption(optionArmoredRoads);
	dumpOption(optionVanillaCityControls);
	dumpOption(optionOriginalCollapse);
	dumpOption(optionCollapseRaidedBuilding);
	dumpOption(optionScrambleOnUnintentionalHit);
	dumpOption(optionMarketRight);
	dumpOption(optionDGCrashingVehicles);
	dumpOption(optionFuelCrashingVehicles);
	dumpOption(optionSkipTurbo);
	dumpOption(optionRunAndKneel);
	dumpOption(optionSeedRng);
	dumpOption(optionRngSeed);
	dumpOption(optionAlienBehaviour);
	dumpOption(optionAlienCoverBias);
	dumpOption(optionAlienGrenadeBias);
	dumpOption(optionAutoReload);
	dumpOption(optionLeftClickIcon);
	dumpOption(optionBattlescapeVertScroll);
	dumpOption(optionSingleSquadSelect);
	dumpOption(optionMaxTileRepair);
	dumpOption(optionSceneryRepairCostFactor);
	dumpOption(optionLoadSameAmmo);
	dumpOption(optionShowCurrentDimensionVehicles);
	dumpOption(optionShowNonXCOMVehiclesPrefix);
	dumpOption(isoOnlyFollow);
	dumpOption(formatAsCurrency);

	dumpOption(optionStunHostileAction);
	dumpOption(optionRaidHostileAction);
	dumpOption(optionInvulnerableRoads);

	dumpOption(optionInfiniteAmmoCheat);
	dumpOption(optionDamageInflictedMultiplierCheat);
	dumpOption(optionDamageReceivedMultiplierCheat);
	dumpOption(optionHostilesMultiplierCheat);
	dumpOption(optionStatGrowthMultiplierCheat);

	dumpOption(optionEnableTouchEvents);

	dumpOption(imageCacheSize);
	dumpOption(imageSetCacheSize);
	dumpOption(voxelCacheSize);
	dumpOption(fontStringCacheSize);
	dumpOption(paletteCacheSize);

	dumpOption(fileLogLevelOption);

	dumpOption(backtraceLogLevelOption);
	dumpOption(dialogLogLevelOption);

	dumpOption(defaultTooltipFont);

	dumpOption(saveDirOption);
	dumpOption(packSaveOption);

	dumpOption(skipIntroOption);
	dumpOption(loadGameOption);
	dumpOption(harnessEnable);
	dumpOption(harnessPort);
	dumpOption(harnessWarpCursor);

	dumpOption(modList);
	dumpOption(modPath);

	dumpOption(asyncLoading);
}

#ifndef DATA_DIRECTORY
#define DATA_DIRECTORY "./data"
#endif

#ifndef RENDERERS
#ifdef _WIN32
#pragma message("WARNING: Using default renderer list")
#else
#warning RENDERERS not set - using default list
#endif
#define RENDERERS "GLES_3_0:GL_2_0"
#endif

ConfigOptionString dataPathOption("Framework", "Data", tr("The path containing OpenApoc data"),
                                  "./data");
ConfigOptionString cdPathOption("Framework", "CD", tr("The path to the XCom:Apocalypse CD"),
                                "./data/cd.iso");
ConfigOptionInt threadPoolSizeOption(
    "Framework", "ThreadPoolSize",
    tr("The number of threads to spawn for the threadpool (0 = queried num_cores)"), 0);
ConfigOptionString
    renderersOption("Framework", "Renderers",
                    tr("':' separated list of renderer backends (in preference order)"), RENDERERS);
// "core" is what makes GLES_3_0 reachable on macOS: Apple only exposes GL 3.2/4.1 through a core
// profile, and without one the driver hands back a legacy 2.1 context that has neither ES3 nor
// GL_ARB_ES3_compatibility. It is not the default because a core profile removes client-side
// vertex arrays and the fixed-function shading language, which GL_2_0 depends on.
ConfigOptionString glProfileOption("Framework", "GLProfile",
                                   tr("OpenGL context profile to request (\"default\" or "
                                      "\"core\"). \"core\" is required for GLES_3_0 on macOS "
                                      "and is incompatible with GL_2_0"),
                                   "default");
ConfigOptionString
    audioBackendsOption("Framework", "AudioBackends",
                        tr("':' separated list of audio backends (in preference order)"),
                        "SDLRaw:null");
ConfigOptionInt audioGlobalGainOption("Framework.Audio", "GlobalGain",
                                      tr("Global audio gain (0-20)"), 20);
ConfigOptionInt audioSampleGainOption("Framework.Audio", "SampleGain",
                                      tr("Sample audio gain (0-20)"), 20);
ConfigOptionInt audioMusicGainOption("Framework.Audio", "MusicGain", tr("Music audio gain (0-20)"),
                                     20);
ConfigOptionInt
    audioConcurrentSampleCount("Framework.Audio", "ConcurrentSamples",
                               tr("The number of concurrent samples to play at one time"), 10);
ConfigOptionInt screenWidthOption("Framework.Screen", "Width",
                                  tr("Initial screen width in pixels (0 = desktop width)"), 1280);
ConfigOptionInt screenHeightOption("Framework.Screen", "Height",
                                   tr("Initial screen height in pixels (0 = desktop height)"), 720);
ConfigOptionString screenModeOption("Framework.Screen", "Mode",
                                    tr("Mode: {windowed,fullscreen,borderless}"), "windowed");
ConfigOptionString screenTileOption(
    "Framework.Screen", "Tile",
    tr("Windowed only: \"CxR:slot\" places a borderless window in cell `slot` of a C-by-R grid "
       "over the display, row-major from the top left (\"2x2:3\" = bottom right). Empty = off."),
    "");
ConfigOptionInt screenDisplayNumberOption("Framework.Screen", "Display",
                                          tr("Display number in multi-monitor setup (0..n)"), 0);
ConfigOptionInt screenScaleXOption("Framework.Screen", "ScaleX",
                                   tr("Scale screen in X direction by (percent)"), 100);
ConfigOptionInt screenScaleYOption("Framework.Screen", "ScaleY",
                                   tr("Scale screen in Y direction by (percent)"), 100);
ConfigOptionBool screenAutoScale(
    "Framework.Screen", "AutoScale",
    tr("Scale the whole game (world + UI) to ~1280-wide. Prefer UiScale to keep UI size and expand "
       "the map."),
    false);
ConfigOptionInt screenUiScaleOption(
    "Framework.Screen", "UiScale",
    tr("Integer UI scale (1-4). 0 = auto from window width. Does not scale city/battle tiles."), 0);
ConfigOptionString languageOption("Framework", "Language",
                                  tr("The language used ingame (empty for system default)"), "");

ConfigOptionBool mouseCaptureOption("Framework", "MouseCapture",
                                    tr("Enable mouse capture for the window"), false);

ConfigOptionInt targetFPS("Framework", "TargetFPS",
                          tr("Simulation steps per second, overriding SimSpeed (0 = the original "
                             "game's pace times SimSpeed)"),
                          0);
ConfigOptionFloat simSpeed("Framework", "SimSpeed",
                           tr("Simulation speed as a multiple of the original game's pace"), 1.0f);
ConfigOptionInt renderFPS("Framework", "RenderFPS",
                          tr("Frames drawn per second, independent of game speed (0 = the "
                             "display's refresh rate)"),
                          0);
ConfigOptionInt frameLimit("Framework", "FrameLimit",
                           tr("Quit after this many frames - 0 = unlimited"), 0);
ConfigOptionInt scrollSpeed("Framework", "ScrollSpeed",
                            tr("Map scrolling speed, in screen pixels per second"), 600);
ConfigOptionInt swapInterval("Framework", "SwapInterval",
                             tr("Swap interval (0 = tear, 1 = wait for vsync"), 0);
ConfigOptionInt profileFrames("Framework", "ProfileFrames",
                              tr("Log average update/render times every N frames - 0 = off"), 0);

ConfigOptionBool autoScrollOption("Options.Misc", "AutoScroll", tr("Enable scrolling with mouse"),
                                  true);
ConfigOptionBool actionMusicOption("Options.Misc", "ActionMusic",
                                   tr("Music changes according to action in battle"), true);
ConfigOptionBool
    autoExecuteOption("Options.Misc", "AutoExecute",
                      tr("Execute remaining orders when player presses end turn button"), false);
ConfigOptionInt toolTipDelay("Options.Misc", "ToolTipDelay",
                             tr("Delay in milliseconds before showing tooltips (<= 0 to disable)"),
                             500);

ConfigOptionBool optionPauseOnUfoSpotted("Notifications.City", "UfoSpotted", tr("UFO spotted"),
                                         true);
ConfigOptionBool optionPauseOnVehicleLightDamage("Notifications.City", "VehicleLightDamage",
                                                 tr("Vehicle lightly damaged"), true);
ConfigOptionBool optionPauseOnVehicleModerateDamage("Notifications.City", "VehicleModerateDamage",
                                                    tr("Vehicle moderately damaged"), true);
ConfigOptionBool optionPauseOnVehicleHeavyDamage("Notifications.City", "VehicleHeavyDamage",
                                                 tr("Vehicle heavily damaged"), true);
ConfigOptionBool optionPauseOnVehicleDestroyed("Notifications.City", "VehicleDestroyed",
                                               tr("Vehicle destroyed"), true);
ConfigOptionBool optionPauseOnVehicleEscaping("Notifications.City", "VehicleEscaping",
                                              tr("Vehicle damaged and returning to base"), true);
ConfigOptionBool optionPauseOnVehicleNoAmmo("Notifications.City", "VehicleNoAmmo",
                                            tr("Weapon out of ammo"), true);
ConfigOptionBool optionPauseOnVehicleLowFuel("Notifications.City", "VehicleLowFuel",
                                             tr("Vehicle low on fuel"), true);
ConfigOptionBool optionPauseOnAgentDiedCity("Notifications.City", "AgentDiedCity",
                                            tr("Agent has died"), true);
ConfigOptionBool optionPauseOnAgentArrived("Notifications.City", "AgentArrived",
                                           tr("Agent arrived at base"), true);
ConfigOptionBool optionPauseOnCargoArrived("Notifications.City", "CargoArrived",
                                           tr("Cargo has arrived at base"), true);
ConfigOptionBool optionPauseOnTransferArrived("Notifications.City", "TransferArrived",
                                              tr("Transfer arrived at base"), true);
ConfigOptionBool optionPauseOnRecoveryArrived("Notifications.City", "RecoveryArrived",
                                              tr("Crash recovery arrived at base"), true);
ConfigOptionBool optionPauseOnVehicleRepaired("Notifications.City", "VehicleRepaired",
                                              tr("Vehicle repaired"), true);
ConfigOptionBool optionPauseOnVehicleRearmed("Notifications.City", "VehicleRearmed",
                                             tr("Vehicle rearmed"), true);
ConfigOptionBool optionPauseOnNotEnoughAmmo("Notifications.City", "NotEnoughAmmo",
                                            tr("Not enough ammo to rearm vehicle"), true);
ConfigOptionBool optionPauseOnVehicleRefuelled("Notifications.City", "VehicleRefuelled",
                                               tr("Vehicle refuelled"), true);
ConfigOptionBool optionPauseOnNotEnoughFuel("Notifications.City", "NotEnoughFuel",
                                            tr("Not enough fuel to refuel vehicle"), true);
ConfigOptionBool optionPauseOnUnauthorizedVehicle("Notifications.City", "UnauthorizedVehicle",
                                                  tr("Unauthorized vehicle detected"), true);
ConfigOptionBool optionPauseOnBaseDestroyed("Notifications.City", "BaseDestroyed",
                                            tr("X-COM base destroyed by hostile forces."), true);
ConfigOptionBool optionPauseOnHostileSpotted("Notifications.Battle", "HostileSpotted",
                                             tr("Hostile unit spotted"), true);
ConfigOptionBool optionPauseOnHostileDied("Notifications.Battle", "HostileDied",
                                          tr("Hostile unit has died"), true);
ConfigOptionBool optionPauseOnUnknownDied("Notifications.Battle", "UnknownDied",
                                          tr("Unknown Unit has died"), true);
ConfigOptionBool optionPauseOnAgentDiedBattle("Notifications.Battle", "AgentDiedBattle",
                                              tr("Unit has died"), true);
ConfigOptionBool optionPauseOnAgentBrainsucked("Notifications.Battle", "AgentBrainsucked",
                                               tr("Unit Brainsucked"), true);
ConfigOptionBool optionPauseOnAgentCriticallyWounded("Notifications.Battle",
                                                     "AgentCriticallyWounded",
                                                     tr("Unit critically wounded"), true);
ConfigOptionBool optionPauseOnAgentBadlyInjured("Notifications.Battle", "AgentBadlyInjured",
                                                tr("Unit badly injured"), true);
ConfigOptionBool optionPauseOnAgentInjured("Notifications.Battle", "AgentInjured",
                                           tr("Unit injured"), true);
ConfigOptionBool optionPauseOnAgentUnderFire("Notifications.Battle", "AgentUnderFire",
                                             tr("Unit under fire"), true);
ConfigOptionBool optionPauseOnAgentUnconscious("Notifications.Battle", "AgentUnconscious",
                                               tr("Unit has lost consciousness"), true);
ConfigOptionBool optionPauseOnAgentLeftCombat("Notifications.Battle", "AgentLeftCombat",
                                              tr("Unit has left combat zone"), true);
ConfigOptionBool optionPauseOnAgentFrozen("Notifications.Battle", "AgentFrozen",
                                          tr("Unit has frozen"), true);
ConfigOptionBool optionPauseOnAgentBerserk("Notifications.Battle", "AgentBerserk",
                                           tr("Unit has gone beserk"), true);
ConfigOptionBool optionPauseOnAgentPanicked("Notifications.Battle", "AgentPanicked",
                                            tr("Unit has panicked"), true);
ConfigOptionBool optionPauseOnAgentPanicOver("Notifications.Battle", "AgentPanicOver",
                                             tr("Unit has stopped panicking"), true);
ConfigOptionBool optionPauseOnAgentPsiAttacked("Notifications.Battle", "AgentPsiAttacked",
                                               tr("Psionic attack on unit"), true);
ConfigOptionBool optionPauseOnAgentPsiControlled("Notifications.Battle", "AgentPsiControlled",
                                                 tr("Unit under Psionic control"), true);
ConfigOptionBool optionPauseOnAgentPsiOver("Notifications.Battle", "AgentPsiOver",
                                           tr("Unit freed from Psionic control"), true);
ConfigOptionBool optionDebugCommandsVisible("OpenApoc.NewFeature", "DebugCommandsVisible",
                                            tr("Show the debug commands on screen"), true);
ConfigOptionBool optionUiAnimations("OpenApoc.NewFeature", "UiAnimations",
                                    tr("Subtle UI animations"), true);
// OFF by default, unlike DebugCommandsVisible. This one is not a UI affordance: it dumps every
// owned object on the clicked tile plus the unit's full equipment, missions and visible-unit
// lists, on EVERY Ctrl-click -- which is also the ordinary multi-select gesture. It used to be
// `if (true)` in battleview.cpp and segfaulted the engine twice in thirteen automated battles.
ConfigOptionBool optionDebugTileDump("OpenApoc.NewFeature", "DebugTileDump",
                                     tr("Dump tile and unit details on Ctrl-click (developers)"),
                                     false);
ConfigOptionBool optionUFODamageModel("OpenApoc.NewFeature", "UFODamageModel",
                                      tr("X-Com 1 Damage model (0-200%)"), false);
ConfigOptionBool optionInstantExplosionDamage("OpenApoc.NewFeature", "InstantExplosionDamage",
                                              tr("Explosions damage instantly"), true);
ConfigOptionBool optionGravliftSounds("OpenApoc.NewFeature", "GravliftSounds",
                                      tr("Gravlift sounds"), true);
ConfigOptionBool chooseStartingBaseLocation("OpenApoc.NewFeature", "ChooseStartingBaseLocation",
                                            "Choose Starting Base Location", false);
ConfigOptionBool customStartingBaseLayout("OpenApoc.NewFeature", "CustomStartingBaseLayout",
                                          "Custom Starting Base Layout", false);
ConfigOptionBool optionNoScrollSounds("OpenApoc.NewFeature", "NoScrollSounds",
                                      tr("Disable scrolling sounds"), false);
ConfigOptionBool optionNoInstantThrows("OpenApoc.NewFeature", "NoInstantThrows",
                                       tr("Throwing requires proper facing and pose"), true);
ConfigOptionBool optionGravliftLineOfFire("OpenApoc.NewFeature", "GravliftLineOfFire",
                                          tr("Gravlift floors don't block line of fire/sight"),
                                          true);
ConfigOptionBool optionFerryChecksRelationshipWhenBuying(
    "OpenApoc.NewFeature", "FerryChecksRelationshipWhenBuying",
    tr("Transtellar checks relationship when buying items"), true);
ConfigOptionBool optionAllowManualCityTeleporters("OpenApoc.NewFeature",
                                                  "AllowManualCityTeleporters",
                                                  tr("Allow manual use of teleporters in city"),
                                                  true);
ConfigOptionBool
    optionAllowManualCargoFerry("OpenApoc.NewFeature", "AllowManualCargoFerry",
                                tr("Allow manual ferrying of cargo and non-combatants"), true);
ConfigOptionBool optionAllowSoldierTaxiUse("OpenApoc.NewFeature", "AllowSoldierTaxiUse",
                                           tr("Allow soldiers to call taxi"), true);
ConfigOptionBool optionAllowUnloadingClips("OpenApoc.NewFeature", "AdvancedInventoryControls",
                                           tr("Allow unloading clips and quick equip"), true);
ConfigOptionBool optionPayloadExplosion("OpenApoc.NewFeature", "PayloadExplosion",
                                        tr("Ammunition explodes when blown up"), true);
ConfigOptionBool optionDisplayUnitPaths("OpenApoc.NewFeature", "DisplayUnitPaths",
                                        tr("Display unit paths in battle"), true);
ConfigOptionBool optionAdditionalUnitIcons("OpenApoc.NewFeature", "AdditionalUnitIcons",
                                           tr("Display additional unit icons (fatal, psi)"), true);
ConfigOptionBool optionAllowForceFiringParallel("OpenApoc.NewFeature", "AllowForceFiringParallel",
                                                tr("Allow force-firing parallel to the ground"),
                                                true);
ConfigOptionBool optionAllowAttackingOwnedVehicles("OpenApoc.NewFeature",
                                                   "AllowAttackingOwnedVehicles",
                                                   tr("Allow attacking owned vehicles"), true);
ConfigOptionBool optionCallExistingFerry("OpenApoc.NewFeature", "CallExistingFerry",
                                         tr("Call existing transport instead of spawning them"),
                                         true);
ConfigOptionBool
    optionAlternateVehicleShieldSound("OpenApoc.NewFeature", "AlternateVehicleShieldSound",
                                      tr("Hitting vehicle shield produces alternate sound"), true);
ConfigOptionBool optionEnableAgentTemplates("OpenApoc.NewFeature", "EnableAgentTemplates",
                                            tr("Enable agent equipment templates"), true);
ConfigOptionBool
    optionStoreDroppedEquipment("OpenApoc.NewFeature", "StoreDroppedEquipment",
                                tr("Attempt to recover agent equipment dropped in city"), true);
ConfigOptionBool optionFallingGroundVehicles(
    "OpenApoc.NewFeature", "CrashingGroundVehicles",
    tr("Unsupported ground vehicles crash (Weapons and Modules may be lost in crash)"), true);

ConfigOptionBool optionEnforceCargoLimits("OpenApoc.NewFeature", "EnforceCargoLimits",
                                          tr("Enforce vehicle cargo limits"), false);
ConfigOptionBool optionAllowNearbyVehicleLootPickup("OpenApoc.NewFeature",
                                                    "AllowNearbyVehicleLootPickup",
                                                    tr("Allow nearby vehicles to pick up loot"),
                                                    true);
ConfigOptionBool optionAllowBuildingLootDeposit("OpenApoc.NewFeature", "AllowBuildingLootDeposit",
                                                tr("Allow loot to be stashed in the building"),
                                                true);
ConfigOptionBool optionArmoredRoads("OpenApoc.NewFeature", "ArmoredRoads", tr("Armored roads"),
                                    true);
ConfigOptionBool optionVanillaCityControls("OpenApoc.NewFeature", "OpenApocCityControls",
                                           tr("Improved city control scheme"), true);
ConfigOptionBool optionOriginalCollapse("OpenApoc.NewFeature", "OriginalCollapse",
                                        tr("Structures collapse by the original game's rules"),
                                        true);
ConfigOptionBool optionCollapseRaidedBuilding("OpenApoc.NewFeature", "CollapseRaidedBuilding",
                                              tr("Successful raid collapses building"), false);
ConfigOptionBool
    optionScrambleOnUnintentionalHit("OpenApoc.NewFeature", "ScrambleOnUnintentionalHit",
                                     tr("Any hit on hostile building provokes retaliation"), false);
ConfigOptionBool optionMarketRight("OpenApoc.NewFeature", "MarketOnRight",
                                   tr("Put market stock on the right side"), true);
ConfigOptionBool optionDGCrashingVehicles(
    "OpenApoc.NewFeature", "CrashingDimensionGate",
    tr("Uncapable vehicles crash when entering gates (Weapons and Modules may be lost in crash)"),
    true);
ConfigOptionBool optionFuelCrashingVehicles(
    "OpenApoc.NewFeature", "CrashingOutOfFuel",
    tr("Vehicles crash when out of fuel (Weapons and Modules may be lost in crash)"), true);
ConfigOptionBool optionSkipTurbo("OpenApoc.NewFeature", "SkipTurboMovement",
                                 tr("Skip turbo movement calculations"), false);
ConfigOptionBool optionRunAndKneel("OpenApoc.NewFeature", "RunAndKneel",
                                   tr("All units run and kneel by default"), true);
ConfigOptionBool optionSeedRng("OpenApoc.NewFeature", "SeedRng", tr("Seed RNG on game start"),
                               true);

// An explicit seed, so a run is both reproducible AND variable at will. SeedRng gives only two
// behaviours -- reseed from wall-clock, or leave the default -- which means runs are either
// unrepeatable or all identical, and neither is what comparing two AIs across the same campaign
// needs. Zero keeps the old behaviour exactly; any non-zero value is used verbatim and logged.
ConfigOptionInt optionRngSeed("OpenApoc.NewFeature", "RngSeed",
                              tr("Explicit RNG seed (0 = use SeedRng behaviour)"), 0);

// Alien AI tunables. The engine's behaviour set is fixed and faithful (ai.txt: Default, Vanilla,
// Normal, Cautious, Aggressive, plus the morale states) - these do NOT add new behaviours, they
// select and weight the ones the original already has, so the alien side can be varied for
// adversarial training without diverging from recovered logic.
//
// Empty / -1 means "leave the engine's own choice alone", which is the shipped default, so a
// player who never sets these gets exactly the original behaviour.
ConfigOptionString optionAlienBehaviour("OpenApoc.AlienAI", "Behaviour",
                                        tr("Force alien behaviour mode (aggressive/normal/"
                                           "cautious, empty = engine default)"),
                                        "");
ConfigOptionInt optionAlienCoverBias("OpenApoc.AlienAI", "CoverBiasPercent",
                                     tr("Alien take-cover chance scaling, percent "
                                        "(-1 = engine default)"),
                                     -1);
ConfigOptionInt optionAlienGrenadeBias(
    "OpenApoc.AlienAI", "GrenadeBiasPercent",
    "Scale how readily the aliens choose a grenade over another attack. -1 leaves the original "
    "weighting alone; 0 means never, 200 means twice as eager.",
    -1);
// Opponent doctrine for the adversarial training arena. -1 leaves every unit on whatever the
// game itself chose, which is the shipped behaviour and the default. 0/1/2 pin non-player units
// to Aggressive/Normal/Evasive at battle start.
//
// This is an ARENA control, not a player one: a human cannot set the aliens' doctrine, and
// nothing in the normal game path reads it. It exists so a learner can field a chosen opponent
// doctrine and measure the result, which is what makes both sides adapting to each other
// observable rather than asserted.
ConfigOptionInt optionOpponentBehaviorMode("OpenApoc.NewFeature", "OpponentBehaviorMode",
                                           tr("Pin non-player unit doctrine (-1 = game's own)"),
                                           -1);
ConfigOptionBool optionAutoReload("OpenApoc.NewFeature", "AutoReload",
                                  tr("Automatically reload weapons when empty"), true);
ConfigOptionBool optionLeftClickIcon("OpenApoc.NewFeature", "LeftClickIconEquip",
                                     tr("Left clicking icon opens equip menu"), false);
ConfigOptionBool optionBattlescapeVertScroll("OpenApoc.NewFeature", "BattlescapeVertScroll",
                                             tr("Mousewheel changes vertical level in battlescape"),
                                             true);
ConfigOptionBool optionSingleSquadSelect("OpenApoc.NewFeature", "SingleSquadSelect",
                                         tr("Select squad with single click"), true);
ConfigOptionInt
    optionMaxTileRepair("OpenApoc.Mod", "MaxTileRepair",
                        tr("Construction Vehicles will repair a maximum of X Tiles per night"), 5);
ConfigOptionFloat
    optionSceneryRepairCostFactor("OpenApoc.Mod", "SceneryRepairCostFactor",
                                  tr("Determines the percentage of the original Price ORGs have to "
                                     "pay for a Scenery Tile to be repaired"),
                                  10.0f);
ConfigOptionBool optionLoadSameAmmo("OpenApoc.NewFeature", "LoadSameAmmo",
                                    tr("Weapons autoreload only same ammo type"), true);
ConfigOptionBool optionShowCurrentDimensionVehicles(
    "OpenApoc.NewFeature", "ShowCurrentDimensionVehicles",
    tr("Show vehicles in current dimension (or entering / leaving)"), true);
ConfigOptionBool optionShowNonXCOMVehiclesPrefix("OpenApoc.NewFeature", "ShowNonXCOMVehiclesPrefix",
                                                 tr("Add prefix to non-X-COM vehicles"), true);
ConfigOptionBool isoOnlyFollow("OpenApoc.NewFeature", "IsoOnlyFollow",
                               tr("Don't follow vehicles in strategy view"), false);
ConfigOptionBool formatAsCurrency("OpenApoc.NewFeature", "formatAsCurrency",
                                  tr("Use currency formatting"), true);
ConfigOptionBool optionStunHostileAction("OpenApoc.Mod", "StunHostileAction",
                                         tr("Stunning hurts relationships"), false);
ConfigOptionBool optionRaidHostileAction("OpenApoc.Mod", "RaidHostileAction",
                                         tr("Initiating raid hurts relationships"), false);
ConfigOptionBool optionInvulnerableRoads("OpenApoc.Mod", "InvulnerableRoads",
                                         tr("(MOD) Invulnerable roads"), false);

ConfigOptionBool optionInfiniteAmmoCheat("OpenApoc.Cheat", "InfiniteAmmo",
                                         tr("Infinite ammo for X-Com agents and vehicles"), false);
ConfigOptionFloat
    optionDamageInflictedMultiplierCheat("OpenApoc.Cheat", "DamageInflictedMultiplier",
                                         tr("Multiplier for damage inflicted by X-com"), 1.0);
ConfigOptionFloat optionDamageReceivedMultiplierCheat("OpenApoc.Cheat", "DamageReceivedMultiplier",
                                                      tr("Multiplier for damage received by X-com"),
                                                      1.0);
ConfigOptionFloat optionHostilesMultiplierCheat("OpenApoc.Cheat", "HostilesMultiplier",
                                                tr("Multiplier for number of hostiles"), 1.0f);
ConfigOptionFloat optionStatGrowthMultiplierCheat("OpenApoc.Cheat", "StatGrowthMultiplier",
                                                  tr("Multiplier for agent stat growth"), 1.0f);

ConfigOptionBool optionEnableTouchEvents("Framework", "EnableTouchEvents",
                                         tr("Enable touch events"),
#if defined(ANDROID) || (defined(__APPLE__) && TARGET_OS_IPHONE)
                                         true
#else
                                         false
#endif
);

ConfigOptionInt imageCacheSize("Framework.Data", "ImageCacheSize",
                               tr("Number of Images to keep in data cache"), 100);
ConfigOptionInt imageSetCacheSize("Framework.Data", "ImageSetCacheSize",
                                  tr("Number of ImageSets to keep in data cache"), 10);
ConfigOptionInt voxelCacheSize("Framework.Data", "VoxelCacheSize",
                               tr("Number of VoxelMaps to keep in data cache"), 1);
ConfigOptionInt fontStringCacheSize("Framework.Data", "FontStringCacheSize",
                                    tr("Number of rendered font stings to keep in data cache"),
                                    100);
ConfigOptionInt paletteCacheSize("Framework.Data", "PaletteCacheSize",
                                 tr("Number of Palettes to keep in data cache"), 10);

ConfigOptionInt fileLogLevelOption(
    "Logger", "FileLevel",
    tr("Loglevel to output to file (0 = nothing, 1 = error, 2 = warning, 3 = info, 4 = debug)"), 3);

ConfigOptionInt
    backtraceLogLevelOption("Logger", "BacktraceLevel",
                            tr("Loglevel to print a backtrace to file log (0 = nothing, 1 "
                               "= error, 2 = warning, 3 = info, 4 = debug)"),
                            1);

ConfigOptionInt dialogLogLevelOption(
    "Logger", "dialogLevel",
    tr("Loglevel to pop up a dialog(0 = nothing, 1 = error, 2 = warning, 3 = info, 4 = debug) "),
    1);

ConfigOptionString defaultTooltipFont("Forms", "TooltipFont", tr("The default tooltip font"),
                                      "smallset");

ConfigOptionString saveDirOption("Game.Save", "Directory", tr("Directory containing saved games"),
                                 "./saves");
ConfigOptionBool packSaveOption("Game.Save", "Pack", tr("Pack saved games into a zip"), true);

ConfigOptionBool skipIntroOption("Game", "SkipIntro", tr("Skip intro video"), false);
ConfigOptionString loadGameOption("Game", "Load", tr("Path to save game to load at startup"), "");

ConfigOptionBool harnessEnable("Framework.Harness", "Enable",
                               "Listen on 127.0.0.1 for click/key/screenshot commands", false);
ConfigOptionInt harnessPort("Framework.Harness", "Port", "Harness TCP port (localhost only)",
                            17321);
ConfigOptionBool harnessWarpCursor("Framework.Harness", "WarpCursor",
                                   "Move the OS cursor to follow injected harness input. Off by "
                                   "default so automated runs do not hijack the physical mouse.",
                                   false);

ConfigOptionString modList("Game", "Mods",
                           tr("A colon-separated list of mods to load (relative to mod directory)"),
                           "base");
ConfigOptionString modPath("Game", "ModPath", tr("Directory containing mods"), "./data/mods");
ConfigOptionBool asyncLoading("Game", "ASyncLoading",
                              tr("Load in background while displaying animated loading screen"),
                              true);

} // namespace OpenApoc::Options
