#pragma once

#include "library/sp.h"
#include "scene.h"
#include <string>

namespace OpenApoc
{
// The live city: builds its mesh on a worker and draws it with everything that moves.
class CityView
{
	struct State;
	up<State> state;

  public:
	// Where the models and the scenes around the city are.
	explicit CityView(const std::string &directory);
	~CityView();
	// False until the city is built, or for good when there is a problem.
	bool draw(SceneFrame &frame, SceneImage &image);
	const std::string &problem() const;
};
} // namespace OpenApoc
