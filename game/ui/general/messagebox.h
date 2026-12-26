#pragma once

#include "framework/stage.h"
#include "library/sp.h"
#include "library/strings.h"
#include <chrono>
#include <functional>
#include <map>

namespace OpenApoc
{

class Form;

class MessageBox : public Stage
{
  private:
	sp<Form> form;
	std::chrono::steady_clock::time_point fadeStart;
	std::function<void()> callbackYes;
	std::function<void()> callbackNo;
	std::function<void()> callbackCancel;

  public:
	enum class ButtonOptions
	{
		Ok,
		YesNo,
		YesNoCancel
	};

	MessageBox(const UString &title, const UString &text, ButtonOptions buttons,
	           std::function<void()> callbackYes = std::function<void()>(),
	           std::function<void()> callbackNo = std::function<void()>(),
	           std::function<void()> callbackCancel = std::function<void()>(),
	           std::map<UString, UString> customLabelDict = {
	               {"yes", ""}, {"no", ""}, {"cancel", ""}});
	~MessageBox() override;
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

// Tell the player about the problems reported since the last call, if any
void showProblems();
}; // namespace OpenApoc
