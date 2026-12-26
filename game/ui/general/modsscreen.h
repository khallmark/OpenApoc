#pragma once

#include "framework/mods.h"
#include "framework/stage.h"
#include "library/sp.h"
#include <vector>

namespace OpenApoc
{

class Form;

// Turns mods on and off and sets their order. Nothing changes until the player accepts.
class ModsScreen : public Stage
{
  private:
	sp<Form> form;
	std::vector<Mod> mods;
	// The mods that are on, in load order
	std::vector<UString> order;
	// The mod that draws the 3D view, or empty for the Classic view
	UString renderer;
	UString selected;
	bool leaving = false;

	UString modList() const;
	// Read the mod folders again and show them
	void refresh();
	void showDetails();
	void toggle(const UString &folder);
	void move(int step);
	void openFolder();
	void accept();

  public:
	ModsScreen();
	~ModsScreen() override;
	// Stage control
	void begin() override;
	void pause() override;
	void resume() override;
	void finish() override;
	void eventOccurred(Event *e) override;
	void update() override;
	void render() override;
	bool isTransition() override;
};
} // namespace OpenApoc
