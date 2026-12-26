#pragma once

#include <algorithm>
#include <vector>

namespace OpenApoc
{
// Which level of detail to draw: choose() of models/tiers.js, with the same answers. 0 is the
// full model. `errors` lists the largest error of each simpler level in model units, `scale` is
// pixels per model unit and `last` the level it had before, or -1.
inline int chooseLevel(const std::vector<float> &errors, double scale, int last = -1)
{
	constexpr double VISIBLE = .75; // An error of this many pixels may show.
	// A simpler level must beat that by this much, so that a view at the limit does not flicker.
	constexpr double HOLD = 1.15;
	const auto simplest = [&](double limit)
	{
		int level = 0;
		for (size_t i = 0; i < errors.size(); i++)
			if (errors[i] * scale <= limit)
				level = int(i) + 1;
		return level;
	};
	const int best = simplest(VISIBLE);
	return last < 0 || best <= last ? best : std::max(last, simplest(VISIBLE / HOLD));
}
} // namespace OpenApoc
