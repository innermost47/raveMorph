#pragma once

#include "JuceHeader.h"
#include <vector>
#include "MiniBpm.h"
#include "signalsmith-stretch.h"

class TempoEngine
{
public:
	static double detectBpm(const std::vector<float>& mono, double sr)
	{
		if (mono.empty())
			return 0.0;

		breakfastquay::MiniBPM est((float)sr);
		est.setBPMRange(60.0, 200.0);

		std::vector<float> tmp(mono);
		double bpm = est.estimateTempoOfSamples(tmp.data(), (int)tmp.size());
		return bpm;
	}

	static std::vector<float> stretchToBpm(const std::vector<float>& in,
		double sr,
		double srcBpm,
		double dstBpm)
	{
		if (in.empty() || srcBpm <= 0.0 || dstBpm <= 0.0)
			return in;

		const double timeRatio = srcBpm / dstBpm;
		if (std::abs(timeRatio - 1.0) < 1e-3)
			return in;

		const int inLen = (int)in.size();
		const int outLen = juce::jmax(1, (int)std::llround(inLen * timeRatio));

		signalsmith::stretch::SignalsmithStretch<float> stretch;
		stretch.presetDefault(1, (float)sr);

		std::vector<const float*> inPtr{ in.data() };
		std::vector<float> outData((size_t)outLen, 0.0f);
		std::vector<float*> outPtr{ outData.data() };

		stretch.process(inPtr.data(), inLen,
			outPtr.data(), outLen);

		const int tail = stretch.outputLatency() + stretch.inputLatency();
		if (tail > 0)
		{
			std::vector<float> zeros((size_t)tail, 0.0f);
			std::vector<const float*> zPtr{ zeros.data() };
			std::vector<float> flush((size_t)tail, 0.0f);
			std::vector<float*> fPtr{ flush.data() };
			stretch.process(zPtr.data(), tail, fPtr.data(), tail);
		}

		float peak = 1e-9f;
		for (auto v : outData) peak = std::max(peak, std::abs(v));
		if (peak > 0.9f)
		{
			const float g = 0.9f / peak;
			for (auto& v : outData) v *= g;
		}
		return outData;
	}
};