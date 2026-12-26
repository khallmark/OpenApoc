#include "game/ui/general/modsscreen.h"
#include "forms/checkbox.h"
#include "forms/form.h"
#include "forms/label.h"
#include "forms/listbox.h"
#include "forms/textbutton.h"
#include "forms/ui.h"
#include "framework/event.h"
#include "framework/filesystem.h"
#include "framework/framework.h"
#include "framework/jukebox.h"
#include "framework/keycodes.h"
#include "framework/options.h"
#include "game/ui/general/mainmenu.h"
#include "game/ui/general/messagebox.h"
#include "game/ui/tileview/tileplugin.h"
#include "library/strings_format.h"
#include <SDL.h>
#include <algorithm>

namespace OpenApoc
{
namespace
{
UString join(const std::vector<UString> &parts, const UString &separator)
{
	UString text;
	for (const auto &part : parts)
	{
		text += (text.empty() ? "" : separator) + part;
	}
	return text;
}
} // namespace

ModsScreen::ModsScreen() : Stage(), form(ui().getForm("mods")), renderer(TilePlugin::chosen())
{
	for (const auto &mod : enabledMods())
	{
		// Without the player's choice a renderer that is on does nothing
		if (!TilePlugin::provides(mod.path) || mod.folder == renderer)
		{
			order.push_back(mod.folder);
		}
	}
	if (std::find(order.begin(), order.end(), renderer) == order.end())
	{
		renderer.clear();
	}
	refresh();
}

ModsScreen::~ModsScreen() = default;

UString ModsScreen::modList() const { return join(order, ":"); }

void ModsScreen::refresh()
{
	mods = findMods(modList());
	auto list = form->findControlTyped<ListBox>("MOD_LIST");
	auto row = form->findControl("MOD_ROW");
	list->clear();
	if (std::none_of(mods.begin(), mods.end(),
	                 [this](const Mod &mod) { return mod.folder == selected; }))
	{
		selected = mods.empty() ? "" : mods.front().folder;
	}
	for (size_t i = 0; i < mods.size(); i++)
	{
		const auto &mod = mods[i];
		auto item = row->copyTo(list);
		item->setVisible(true);
		item->setData(mksp<UString>(mod.folder));
		auto on = item->findControlTyped<CheckBox>("MOD_ON");
		on->setChecked(mod.enabled);
		on->setVisible(!mod.isBase());
		auto name = item->findControlTyped<Label>("MOD_NAME");
		name->setText(mod.title());
		if (!modProblems(mods, i).empty())
		{
			name->Tint = {255, 170, 60, 255};
		}
		else if (!mod.enabled)
		{
			name->Tint = {150, 150, 150, 255};
		}
		if (mod.folder == selected)
		{
			list->setSelected(item);
		}
	}
	showDetails();
}

void ModsScreen::showDetails()
{
	const auto set = [this](const UString &id, const UString &text)
	{ form->findControlTyped<Label>(id)->setText(text); };
	const auto found = std::find_if(mods.begin(), mods.end(),
	                                [this](const Mod &mod) { return mod.folder == selected; });
	if (found == mods.end())
	{
		return;
	}
	const auto &info = found->info;
	set("TEXT_NAME", found->title());
	UString about = info.getVersion().empty() ? "" : format(tr("Version {0}"), info.getVersion());
	if (!info.getAuthor().empty())
	{
		about += (about.empty() ? "" : ", ") + format(tr("by {0}"), info.getAuthor());
	}
	set("TEXT_ABOUT", about);
	set("TEXT_DESCRIPTION", info.getDescription());

	const auto problems = modProblems(mods, found - mods.begin());
	UString notes = join(problems, "\n");
	if (problems.empty())
	{
		if (found->isBase())
		{
			notes = tr("The game itself. It is always on and loads first.");
		}
		else if (TilePlugin::provides(found->path))
		{
			notes = tr("Tick this to play in 3D. Without it the game uses the Classic view. It "
			           "changes when the next city or battle opens.");
		}
		else if (!info.getStatePath().empty())
		{
			notes = tr("New rules apply to new games. A saved game keeps the rules it began with.");
		}
	}
	auto label = form->findControlTyped<Label>("TEXT_NOTES");
	label->Tint = problems.empty() ? Colour{150, 200, 255, 255} : Colour{255, 170, 60, 255};
	label->setText(notes);

	const auto place = std::find(order.begin(), order.end(), selected) - order.begin();
	const bool movable = found->enabled && !found->isBase();
	const auto first = !order.empty() && order.front() == "base" ? 1 : 0;
	form->findControl("BUTTON_EARLIER")->setVisible(movable && place > first);
	form->findControl("BUTTON_LATER")
	    ->setVisible(movable && place + 1 < static_cast<int>(order.size()));
}

void ModsScreen::toggle(const UString &folder)
{
	const auto mod = std::find_if(mods.begin(), mods.end(),
	                              [&](const Mod &other) { return other.folder == folder; });
	if (mod == mods.end() || mod->isBase())
	{
		return;
	}
	selected = folder;
	const bool draws = TilePlugin::provides(mod->path);
	const auto drop = [this](const UString &name)
	{ order.erase(std::remove(order.begin(), order.end(), name), order.end()); };
	drop(folder);
	if (draws)
	{
		// Only one can draw the game
		drop(renderer);
		renderer = mod->enabled ? "" : folder;
	}
	if (!mod->enabled)
	{
		order.push_back(folder);
	}
	refresh();
}

void ModsScreen::move(int step)
{
	auto place = std::find(order.begin(), order.end(), selected);
	if (place != order.end())
	{
		std::iter_swap(place, place + step);
		refresh();
	}
}

void ModsScreen::openFolder()
{
	std::error_code error;
	const auto path = fs::absolute(playerModDir(), error);
	fs::create_directories(path, error);
	auto address = path.generic_string();
	// A drive letter needs one more slash
	address = (address.rfind("/", 0) == 0 ? "file://" : "file:///") + address;
	if (SDL_OpenURL(address.c_str()) != 0)
	{
		reportProblem(format(tr("The folder for your mods is {0}"), path.string()));
		showProblems();
	}
}

void ModsScreen::accept()
{
	leaving = true;
	if (modList() == Options::modList.get() && renderer == TilePlugin::chosen())
	{
		fw().stageQueueCommand({StageCmd::Command::POP});
		return;
	}
	Options::modList.set(modList());
	TilePlugin::choose(renderer);
	// The mods hold music, forms and pictures that are in use
	fw().jukebox->stop();
	fw().setupModDataPaths();
	fw().jukebox->loadPlaylists();
	UI::unload();
	// This screen has shown these problems
	takeProblems();
	// Find out now rather than when the city opens
	if (!renderer.empty() && !TilePlugin::load())
	{
		TilePlugin::choose("");
		order.erase(std::remove(order.begin(), order.end(), renderer), order.end());
		Options::modList.set(modList());
	}
	fw().stageQueueCommand({StageCmd::Command::REPLACEALL, mksp<MainMenu>()});
	showProblems();
}

void ModsScreen::begin() {}

void ModsScreen::pause() {}

void ModsScreen::resume() {}

void ModsScreen::finish() {}

void ModsScreen::eventOccurred(Event *e)
{
	if (leaving)
	{
		return;
	}
	form->eventOccured(e);

	if (e->type() == EVENT_KEY_DOWN && e->keyboard().KeyCode == SDLK_ESCAPE)
	{
		leaving = true;
		fw().stageQueueCommand({StageCmd::Command::POP});
		return;
	}
	if (e->type() == EVENT_WINDOW_ACTIVATE)
	{
		// The player may come back from adding a mod
		refresh();
		return;
	}
	if (e->type() != EVENT_FORM_INTERACTION)
	{
		return;
	}
	const auto control = e->forms().RaisedBy;
	const auto name = control->Name;
	if (e->forms().EventFlag == FormEventType::MouseClick)
	{
		if (name == "MOD_ON")
		{
			toggle(*control->getParent()->getData<UString>());
		}
		else if (name == "MOD_ROW")
		{
			selected = *control->getData<UString>();
			refresh();
		}
	}
	if (e->forms().EventFlag != FormEventType::ButtonClick)
	{
		return;
	}
	if (name == "BUTTON_EARLIER")
	{
		move(-1);
	}
	else if (name == "BUTTON_LATER")
	{
		move(1);
	}
	else if (name == "BUTTON_FOLDER")
	{
		openFolder();
	}
	else if (name == "BUTTON_CANCEL")
	{
		leaving = true;
		fw().stageQueueCommand({StageCmd::Command::POP});
	}
	else if (name == "BUTTON_ACCEPT")
	{
		accept();
	}
}

void ModsScreen::update() { form->update(); }

void ModsScreen::render() { form->render(); }

bool ModsScreen::isTransition() { return false; }

} // namespace OpenApoc
