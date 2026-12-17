#include "game/state/battle/ai/brainmodel.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <numeric>

namespace OpenApoc
{

namespace
{
// BRAIN.DAT layout: 25 nets; each net is id, input count, class count (int32) and 6 class blocks
constexpr size_t NET_SIZE = 0x56DC;
constexpr size_t CLASS_SIZE = 0xE78;
constexpr size_t CLASS_PENALTY = 0x4B0;
constexpr size_t CLASS_MATRIX = 0x4B4;
// EXPERIEN.DAT layout: 114-byte records
constexpr size_t EXPERIENCE_SIZE = 114;
// Weight decay per record of age in the full log, including other actions.
constexpr double DECAY = 0.0004;

int32_t readInt(const std::vector<uint8_t> &data, size_t offset)
{
	int32_t v;
	std::memcpy(&v, data.data() + offset, sizeof(v));
	return v;
}

float readFloat(const std::vector<uint8_t> &data, size_t offset)
{
	float v;
	std::memcpy(&v, data.data() + offset, sizeof(v));
	return v;
}

// TACP (CD non-4, file 0xFBABD): keep the integer input precise until truncation.
// Large spread values can otherwise round from the last bin to the upper penalty.
int binOf(float min, float range, int x)
{
	const double b = (static_cast<double>(x) - min) / range * BRAIN_BINS;
	return static_cast<int>(std::clamp(b, -1.0, static_cast<double>(BRAIN_BINS)));
}

// erfc(t) x exp(t^2), Chebyshev fit from Numerical Recipes (t >= 0)
double erfcScaled(double t)
{
	const double r = 1.0 / (1.0 + 0.5 * t);
	const double p =
	    -1.26551223 +
	    r * (1.00002368 +
	         r * (0.37409196 +
	              r * (0.09678418 +
	                   r * (-0.18628806 +
	                        r * (0.27886807 +
	                             r * (-1.13520398 +
	                                  r * (1.48851587 + r * (-0.82215223 + r * 0.17087277))))))));
	return r * std::exp(p);
}

// Gauss-Jordan inversion. A singular matrix cannot be used as its own inverse.
bool invert(std::array<float, BRAIN_MAX_INPUTS * BRAIN_MAX_INPUTS> &m)
{
	constexpr int n = BRAIN_MAX_INPUTS;
	std::array<std::array<double, 2 * n>, n> a;
	for (int i = 0; i < n; i++)
	{
		for (int j = 0; j < n; j++)
		{
			a[i][j] = m[i * n + j];
			a[i][n + j] = i == j ? 1.0 : 0.0;
		}
	}
	for (int c = 0; c < n; c++)
	{
		int pivot = c;
		for (int r = c + 1; r < n; r++)
		{
			if (std::fabs(a[r][c]) > std::fabs(a[pivot][c]))
			{
				pivot = r;
			}
		}
		if (std::fabs(a[pivot][c]) < 1e-12)
		{
			return false;
		}
		std::swap(a[c], a[pivot]);
		const double k = a[c][c];
		for (auto &x : a[c])
		{
			x /= k;
		}
		for (int r = 0; r < n; r++)
		{
			if (r == c || a[r][c] == 0.0)
			{
				continue;
			}
			const double f = a[r][c];
			for (int j = 0; j < 2 * n; j++)
			{
				a[r][j] -= f * a[c][j];
			}
		}
	}
	for (int i = 0; i < n; i++)
	{
		for (int j = 0; j < n; j++)
		{
			m[i * n + j] = static_cast<float>(a[i][n + j]);
		}
	}
	return true;
}

float probit(float p)
{
	if (p < 1e-6f || p > 0.999999f)
	{
		return p < 0.5f ? -5.0f : 5.0f;
	}
	float z = 0.0f;
	for (int iteration = 0; iteration < 100; iteration++)
	{
		const double t = std::fabs(z * 0.707106781);
		const float a = static_cast<float>(erfcScaled(t));
		const double e = std::exp(t * t);
		const double residual = z < 0 ? e * -2.0 * p + a : (1.0 - p) * e * 2.0 - a;
		const double step = residual * -1.25331414;
		z = static_cast<float>(z + step);
		if (std::fabs(step) <= 0.01)
		{
			break;
		}
	}
	return z;
}

void normalizeBins(std::array<float, BRAIN_BINS> &bins)
{
	// TACP rounds once after summing, but rounds the cumulative count at each bin.
	const float total = static_cast<float>(std::accumulate(bins.begin(), bins.end(), 0.0));
	auto first = std::find_if(bins.begin(), bins.end(), [](float v) { return v > 0; });
	auto last = std::find_if(bins.rbegin(), bins.rend(), [](float v) { return v > 0; }).base();
	float cumulative = 0;
	for (auto it = first; it != last; ++it)
	{
		const float count = *it;
		*it = probit(static_cast<float>((count * 0.5 + cumulative) / total));
		cumulative += count;
	}
	std::fill(bins.begin(), first, *first);
	std::fill(last, bins.end(), *(last - 1));
}
} // namespace

// CD non-4 TACP.EXE 0xFBFFF: even an unseen outcome contributes exp(0) = 1.
BrainModel::ClassBlock::ClassBlock()
{
	min.fill(-0.5f);
	range.fill(1.0f);
	for (int i = 0; i < BRAIN_MAX_INPUTS; i++)
	{
		matrix[i * BRAIN_MAX_INPUTS + i] = 1.0f;
	}
}

float BrainModel::ClassBlock::score(int i, int x) const
{
	const int b = binOf(min[i], range[i], x);
	if (b < 0)
	{
		return -penalty;
	}
	if (b >= BRAIN_BINS)
	{
		return penalty;
	}
	return bins[i][b];
}

const BrainModel::Net *BrainModel::findNet(int id) const
{
	for (auto &n : nets)
	{
		if (n.id == id)
		{
			return &n;
		}
	}
	return nullptr;
}

bool BrainModel::loadBrainFile(const std::vector<uint8_t> &data)
{
	if (data.size() != NET_SIZE * BRAIN_MAX_NETS)
	{
		return false;
	}
	BrainModel loaded;
	loaded.nets.reserve(BRAIN_MAX_NETS);
	for (int k = 0; k < BRAIN_MAX_NETS; k++)
	{
		const size_t base = k * NET_SIZE;
		const int id = readInt(data, base);
		if (id == 0)
		{
			continue;
		}
		const int inputs = readInt(data, base + 4);
		const int classes = readInt(data, base + 8);
		if (id < 0 || loaded.findNet(id) || inputs <= 0 || inputs > BRAIN_MAX_INPUTS ||
		    classes < 0 || classes > BRAIN_MAX_CLASSES)
		{
			return false;
		}
		auto &net = loaded.nets.emplace_back();
		net.id = id;
		net.inputCount = inputs;
		// The header records the highest observed class + 1, not the number scored.
		for (int c = 0; c < BRAIN_MAX_CLASSES; c++)
		{
			auto &cl = net.classes[c];
			const size_t cb = base + 12 + c * CLASS_SIZE;
			for (size_t offset = cb; offset < cb + CLASS_SIZE; offset += sizeof(float))
			{
				if (!std::isfinite(readFloat(data, offset)))
				{
					return false;
				}
			}
			for (int i = 0; i < inputs; i++)
			{
				cl.min[i] = readFloat(data, cb + i * 0x30);
				cl.range[i] = readFloat(data, cb + i * 0x30 + 4);
				if (cl.range[i] <= 0)
				{
					return false;
				}
				for (int b = 0; b < BRAIN_BINS; b++)
				{
					cl.bins[i][b] = readFloat(data, cb + i * 0x30 + 8 + b * 4);
				}
			}
			cl.penalty = readFloat(data, cb + CLASS_PENALTY);
			for (int i = 0; i < BRAIN_MAX_INPUTS * BRAIN_MAX_INPUTS; i++)
			{
				cl.matrix[i] = readFloat(data, cb + CLASS_MATRIX + i * 4);
			}
		}
	}
	if (loaded.nets.empty())
	{
		return false;
	}
	nets.swap(loaded.nets);
	return true;
}

std::vector<BrainExperience> BrainModel::parseExperienceFile(const std::vector<uint8_t> &data)
{
	std::vector<BrainExperience> out;
	if (data.size() % EXPERIENCE_SIZE != 0)
	{
		return {};
	}
	out.reserve(data.size() / EXPERIENCE_SIZE);
	for (size_t base = 0; base < data.size(); base += EXPERIENCE_SIZE)
	{
		if (data[base] != 2) // Only graded records belong in the disk log.
		{
			return {};
		}
		BrainExperience e;
		e.net = readInt(data, base + 2);
		e.inputCount = readInt(data, base + 6);
		for (int i = 0; i < BRAIN_MAX_INPUTS; i++)
		{
			e.inputs[i] = readInt(data, base + 10 + i * 4);
		}
		e.outcomeClass = readInt(data, base + 110);
		out.push_back(e);
	}
	return out;
}

bool BrainModel::rebuild(const std::vector<BrainExperience> &records)
{
	if (records.empty() || records.size() > 10000)
	{
		return false;
	}
	std::vector<Net> fitted;
	fitted.reserve(BRAIN_MAX_NETS);
	std::map<int, size_t> index;
	std::array<std::array<int, BRAIN_MAX_CLASSES>, BRAIN_MAX_NETS> counts = {};
	std::array<std::array<int, BRAIN_MAX_CLASSES>, BRAIN_MAX_NETS> seen = {};
	std::array<std::array<float, BRAIN_MAX_CLASSES>, BRAIN_MAX_NETS> totalWeight = {};

	// Nets in order of first appearance; class counts; initial ranges
	for (const auto &r : records)
	{
		if (r.net <= 0 || r.inputCount <= 0 || r.inputCount > BRAIN_MAX_INPUTS ||
		    r.outcomeClass < 0 || r.outcomeClass >= BRAIN_MAX_CLASSES)
		{
			return false;
		}
		const auto [it, inserted] = index.emplace(r.net, fitted.size());
		const size_t k = it->second;
		if (inserted)
		{
			if (k >= BRAIN_MAX_NETS)
			{
				return false;
			}
			auto &net = fitted.emplace_back();
			net.id = r.net;
			net.inputCount = r.inputCount;
		}
		else if (fitted[k].inputCount != r.inputCount)
		{
			return false;
		}
		if (counts[k][r.outcomeClass]++ == 0)
		{
			auto &cl = fitted[k].classes[r.outcomeClass];
			cl.min.fill(1e10f);
			cl.range.fill(-2e10f);
		}
	}

	// Retail estimates each range from at most 100 evenly spaced observations.
	for (const auto &r : records)
	{
		const auto k = index.at(r.net);
		auto &net = fitted[k];
		const int c = r.outcomeClass;
		const int step = std::max(1, counts[k][c] / 100);
		const int idx = seen[k][c]++;
		if (idx >= step * 100 || idx % step != 0)
		{
			continue;
		}
		auto &cl = net.classes[c];
		for (int i = 0; i < net.inputCount; i++)
		{
			const double hi =
			    std::max(static_cast<double>(cl.min[i]) + cl.range[i], r.inputs[i] + 0.5);
			const double lo = std::min(static_cast<double>(cl.min[i]), r.inputs[i] - 0.5);
			cl.min[i] = static_cast<float>(lo);
			cl.range[i] = static_cast<float>(hi - lo);
		}
	}

	// Histograms, weighted by age
	const int total = static_cast<int>(records.size());
	for (int n = 0; n < total; n++)
	{
		const auto &r = records[n];
		const auto k = index.at(r.net);
		auto &net = fitted[k];
		auto &cl = net.classes[r.outcomeClass];
		const float w = static_cast<float>(std::exp(-(total - 1 - n) * DECAY));
		for (int i = 0; i < net.inputCount; i++)
		{
			const int b = std::clamp(binOf(cl.min[i], cl.range[i], r.inputs[i]), 0, BRAIN_BINS - 1);
			cl.bins[i][b] += w;
		}
		totalWeight[k][r.outcomeClass] += w;
	}

	// Bins to normal scores; penalty from the record count
	for (size_t k = 0; k < fitted.size(); k++)
	{
		auto &net = fitted[k];
		for (int c = 0; c < BRAIN_MAX_CLASSES; c++)
		{
			if (counts[k][c] <= 0)
			{
				continue;
			}
			auto &cl = net.classes[c];
			for (int i = 0; i < net.inputCount; i++)
			{
				normalizeBins(cl.bins[i]);
			}
			cl.penalty = -probit(0.5f / std::min(counts[k][c], 100));
		}
	}

	// Correlation of the normal scores, weighted by age (twice the decay)
	for (int n = 0; n < total; n++)
	{
		const auto &r = records[n];
		auto &net = fitted[index.at(r.net)];
		auto &cl = net.classes[r.outcomeClass];
		const float w = static_cast<float>(std::exp((total - 1 - n) * -2.0 * DECAY));
		std::array<float, BRAIN_MAX_INPUTS> v = {};
		for (int i = 0; i < net.inputCount; i++)
		{
			v[i] = cl.score(i, r.inputs[i]);
		}
		for (int i = 0; i < net.inputCount; i++)
		{
			for (int j = 0; j < net.inputCount; j++)
			{
				if (i != j)
				{
					auto &m = cl.matrix[i * BRAIN_MAX_INPUTS + j];
					m += static_cast<double>(w) * v[i] * v[j];
				}
			}
		}
	}

	// Normalise and invert
	for (size_t k = 0; k < fitted.size(); k++)
	{
		auto &net = fitted[k];
		for (int c = 0; c < BRAIN_MAX_CLASSES; c++)
		{
			if (counts[k][c] <= 0)
			{
				continue;
			}
			auto &cl = net.classes[c];
			for (int i = 0; i < net.inputCount; i++)
			{
				for (int j = 0; j < net.inputCount; j++)
				{
					if (i != j)
					{
						auto &m = cl.matrix[i * BRAIN_MAX_INPUTS + j];
						m /= totalWeight[k][c];
					}
				}
			}
			if (!invert(cl.matrix))
			{
				return false;
			}
		}
	}
	nets.swap(fitted);
	return true;
}

float BrainModel::value(int netId, int row, const std::array<int, BRAIN_MAX_INPUTS> &inputs) const
{
	auto net = findNet(netId);
	if (row < 0 || row > 1)
	{
		return 0.0f;
	}
	if (!net)
	{
		return 1.0f;
	}
	std::array<float, 3> logWeights;
	for (int outcome = 0; outcome < 3; outcome++)
	{
		const auto &cl = net->classes[row * 3 + outcome];
		std::array<float, BRAIN_MAX_INPUTS> v = {};
		for (int i = 0; i < net->inputCount; i++)
		{
			v[i] = cl.score(i, inputs[i]);
		}
		float q = 0.0f;
		for (int i = 0; i < net->inputCount; i++)
		{
			for (int j = 0; j < net->inputCount; j++)
			{
				q += static_cast<double>(v[i]) * cl.matrix[i * BRAIN_MAX_INPUTS + j] * v[j];
			}
		}
		logWeights[outcome] = -0.5f * q;
	}
	// The common normalization across contexts cancels. Shift before exponentiation
	// so extreme factory matrices cannot turn a row into infinity / infinity.
	const float peak = *std::max_element(logWeights.begin(), logWeights.end());
	for (auto &w : logWeights)
	{
		w = std::exp(w - peak);
	}
	return (logWeights[1] + 2 * logWeights[2]) / (logWeights[0] + logWeights[1] + logWeights[2]);
}

} // namespace OpenApoc
