#include "framework/data.h"
#include "framework/framework.h"
#include "game/state/battle/ai/brainmodel.h"
#include "tests/test_helpers.h"
#include <cmath>

using namespace OpenApoc;
using namespace OpenApoc::TestHelpers;

static std::vector<uint8_t> readData(const UString &path)
{
	auto file = fw().data->fs.open(path);
	if (!file)
	{
		return {};
	}
	std::vector<uint8_t> data(file.size());
	if (!file.read(reinterpret_cast<char *>(data.data()), data.size()))
	{
		return {};
	}
	return data;
}

static bool test_sparse_outcomes()
{
	// A single good observation has unit weight at its centre. Unseen outcomes also
	// have unit weight, including all three outcomes in the other context.
	BrainModel model;
	BrainExperience sample{103, 25, {}, 2};
	TEST_REQUIRE(model.rebuild({sample}), "Single observation rejected");
	for (int row : {0, 1})
	{
		const float value = model.value(103, row, sample.inputs);
		TEST_CHECK(value == 1.0f, "Sparse row {0} scored {1} instead of neutral", row, value);
	}
	return true;
}

static bool test_invalid_data()
{
	BrainModel model;
	auto brain = readData("xcom3/tacdata/brain0.dat");
	TEST_REQUIRE(model.loadBrainFile(brain), "Missing factory model");
	const float before = model.value(1, 0, {});
	brain.pop_back();
	TEST_CHECK(!model.loadBrainFile(brain), "Accepted truncated model");
	brain.push_back(0);
	brain[0x56dc + 4] = BRAIN_MAX_INPUTS + 1;
	TEST_CHECK(!model.loadBrainFile(brain), "Accepted oversized second net");
	auto log = readData("xcom3/tacdata/exper0.dat");
	TEST_REQUIRE(!log.empty(), "Missing factory experience");
	log.pop_back();
	TEST_CHECK(BrainModel::parseExperienceFile(log).empty(), "Accepted partial trailing record");
	TEST_CHECK(!model.rebuild({{1, 9, {}, 1}, {1, 9, {}, 6}}), "Accepted invalid outcome");
	TEST_CHECK(!model.rebuild({{1, 9, {}, 1}, {1, 10, {}, 0}}), "Accepted inconsistent inputs");
	TEST_CHECK(model.value(1, 0, {}) == before, "Invalid data replaced the loaded model");
	return true;
}

static bool test_retail_scores()
{
	BrainModel model;
	TEST_REQUIRE(model.loadBrainFile(readData("xcom3/tacdata/brain0.dat")),
	             "Missing factory model");
	auto records = BrainModel::parseExperienceFile(readData("xcom3/tacdata/exper0.dat"));
	TEST_REQUIRE(records.size() == 7884 && records[11].net == 1, "Unexpected CD experience log");

	// Retail normalization loses this row to overflow. Keep a usable expected value.
	for (int row : {0, 1})
	{
		const float score = model.value(109, row, records[143].inputs);
		TEST_CHECK(score >= 0 && score <= 2, "Invalid factory score {0} in row {1}", score, row);
	}

	// Independent TACP.EXE probes, not scores from this implementation. Each squad
	// uses its first sample; all unit actions see the same situation. See battle-ai.md.
	struct Probe
	{
		int id;
		size_t record;
		float factory[2];
		float refit[2];
	};
	const Probe probes[] = {
	    {1, 11, {0.30722128f, 1.53438168f}, {1.21079829f, 1}},
	    {2, 443, {1.21106510f, 1}, {0.47472166f, 1}},
	    {3, 72, {1.00004004f, 2}, {0.01286330f, 1}},
	    {4, 494, {1.72277493f, 1.49992056f}, {0.22903230f, 1}},
	    {5, 233, {0.39419256f, 1.99984934f}, {0.51106404f, 1}},
	    {6, 481, {1.00000226f, 2}, {0.56522527f, 1}},
	    {7, 14, {1.00003070f, 1.86364510f}, {0.28062461f, 1}},
	    {8, 79, {0.11507422f, 1.99878520f}, {1.04540176f, 1}},
	    {9, 765, {0.48539169f, 1}, {0.19987616f, 1}},
	    {10, 3703, {0.07813235f, 1.89327419f}, {0.02930103f, 1}},
	    {11, 78, {0.25986565f, 1}, {0.63200353f, 1}},
	    {101, 0, {1.99999224f, 8.33959e-8f}, {0.56168454f, 0.00370871f}},
	    {102, 0, {0.00052176f, 1.68927803f}, {0.00028429f, 0.32046730f}},
	    {103, 0, {1.99284984f, 3.52479e-8f}, {0.01839690f, 0.03005749f}},
	    {104, 0, {1.99968588f, 1.99999939f}, {0.00021078f, 0.66382426f}},
	    {105, 0, {1.99961523f, 2}, {0.85977345f, 0.10928857f}},
	    {106, 0, {1.91332280f, 2}, {0.02219883f, 1.29238349f}},
	    {107, 0, {1.00000605f, 0.00258145f}, {0.96558902f, 0.64414872f}},
	    {108, 0, {0.64801462f, 1.00030989f}, {0.10451647f, 0.32593137f}},
	    {109, 0, {2.08310e-13f, 0}, {0.04201904f, 0.30374307f}},
	    {110, 0, {1.01190981f, 0}, {0.61735396f, 0.64924806f}},
	    {111, 0, {2, 0.32635945f}, {0.16100205f, 0.03613431f}},
	    {112, 0, {0.00329793f, 1.30611886f}, {0.92908423f, 1.13611309f}},
	};
	for (bool refit : {false, true})
	{
		if (refit)
		{
			// Trigger the first refit without adding any unit outcomes.
			records.push_back(records[11]);
			TEST_REQUIRE(model.rebuild(records), "Failed to refit CD experience");
		}
		for (const auto &probe : probes)
		{
			for (int row : {0, 1})
			{
				const float expected = refit ? probe.refit[row] : probe.factory[row];
				const float score = model.value(probe.id, row, records[probe.record].inputs);
				TEST_CHECK(std::abs(score - expected) < 0.00001f,
				           "Refit {0}, action {1}, row {2}: {3}, expected {4}", refit, probe.id,
				           row, score, expected);
			}
		}
	}
	return true;
}

static bool test_grade_changes_ranking()
{
	auto records = BrainModel::parseExperienceFile(readData("xcom3/tacdata/exper0.dat"));
	TEST_REQUIRE(records.size() == 7884 && records[1128].net == 110,
	             "Unexpected CD experience log");
	// Same action, inputs and record age. Change only the new grade in context 1.
	records.push_back(records[1128]);
	BrainModel model;
	for (int grade : {3, 5})
	{
		records.back().outcomeClass = grade;
		TEST_REQUIRE(model.rebuild(records), "Failed to refit with grade {0}", grade);
		const auto &inputs = records.back().inputs;
		const float expected = grade == 3 ? 0.67933824f : 1.41738909f;
		TEST_CHECK(std::abs(model.value(110, 1, inputs) - expected) < 0.00001f,
		           "Incorrect refit for grade {0}", grade);
		const int winner = grade == 3 ? 106 : 110;
		const float best = model.value(winner, 1, inputs);
		for (int id = 101; id <= 112; id++)
		{
			TEST_CHECK(id == winner || model.value(id, 1, inputs) < best,
			           "Grade {0}: expected {1} to outrank {2}", grade, winner, id);
		}
	}
	return true;
}

int main(int argc, char **argv)
{
	if (config().parseOptions(argc, argv))
	{
		return EXIT_FAILURE;
	}
	applyDeterministicTestConfig();
	Framework fw("OpenApoc", false);
	return runTestSuite({{"sparse_outcomes", test_sparse_outcomes},
	                     {"invalid_data", test_invalid_data},
	                     {"retail_scores", test_retail_scores},
	                     {"grade_changes_ranking", test_grade_changes_ranking}});
}
