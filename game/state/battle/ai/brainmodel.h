#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace OpenApoc
{

// Adapted from OpenApoc/OpenApoc#1740 (99c171ac). See docs/original-game/subsystems/battle-ai.md.
//
// A net per action scores a situation (up to 25 integer inputs) with one class block per
// outcome class (class = 3 x row + outcome, outcome 0 bad, 1 even, 2 good). Each block holds,
// per input, a range and 10 bins of normal scores, an out-of-range penalty and an inverted
// correlation matrix.

static constexpr int BRAIN_MAX_INPUTS = 25;
static constexpr int BRAIN_MAX_CLASSES = 6;
static constexpr int BRAIN_BINS = 10;
static constexpr int BRAIN_MAX_NETS = 25;

// One graded decision: what a net saw, and how the order turned out
class BrainExperience
{
  public:
	int net = 0;
	int inputCount = 0;
	std::array<int, BRAIN_MAX_INPUTS> inputs = {};
	int outcomeClass = 0;
};

class BrainModel
{
  public:
	bool loadBrainFile(const std::vector<uint8_t> &data);
	static std::vector<BrainExperience> parseExperienceFile(const std::vector<uint8_t> &data);
	// Records are ordered oldest first. A failed refit leaves the previous model intact.
	bool rebuild(const std::vector<BrainExperience> &records);
	// Expected outcome: 0 bad, 1 even, 2 good. Each context has its own three outcomes.
	float value(int netId, int row, const std::array<int, BRAIN_MAX_INPUTS> &inputs) const;

  private:
	class ClassBlock
	{
	  public:
		ClassBlock();
		std::array<float, BRAIN_MAX_INPUTS> min = {};
		std::array<float, BRAIN_MAX_INPUTS> range = {};
		std::array<std::array<float, BRAIN_BINS>, BRAIN_MAX_INPUTS> bins = {};
		float penalty = 0.0f;
		std::array<float, BRAIN_MAX_INPUTS * BRAIN_MAX_INPUTS> matrix = {};

		// Normal score of input i for value x (penalty outside the range)
		float score(int i, int x) const;
	};
	class Net
	{
	  public:
		int id = 0;
		int inputCount = 0;
		std::array<ClassBlock, BRAIN_MAX_CLASSES> classes;
	};

	std::vector<Net> nets;
	const Net *findNet(int id) const;
};

} // namespace OpenApoc
