#pragma once

#include "JuceHeader.h"
#include <vector>
#include <cmath>

class Widener
{
public:
	void prepare(double sampleRate, int /*maxBlock*/)
	{
		sr = sampleRate;
		const int maxDelay = (int)(0.03 * sr) + 4;
		size = maxDelay + 8;
		bufL.assign(size, 0.0f);
		bufR.assign(size, 0.0f);
		wL = wR = 0;
		phase = 0.0;
		base = (float)(0.012 * sr);
	}

	void reset()
	{
		std::fill(bufL.begin(), bufL.end(), 0.0f);
		std::fill(bufR.begin(), bufR.end(), 0.0f);
		wL = wR = 0;
		phase = 0.0;
	}

	void process(float* L, float* R, int n, float amount)
	{
		if (amount < 0.001f || size == 0)
			return;

		const double inc = 2.0 * juce::MathConstants<double>::pi * rate / sr;
		const float depth = amount * 0.004f * (float)sr;
		const float mix = amount * 0.5f;

		for (int i = 0; i < n; ++i)
		{
			bufL[(size_t)wL] = L[i];
			bufR[(size_t)wR] = R[i];

			const float modL = base + depth * (float)std::sin(phase);
			const float modR = base + depth * (float)std::sin(phase + juce::MathConstants<double>::pi);

			const float wetL = tap(bufL, wL, modL);
			const float wetR = tap(bufR, wR, modR);

			L[i] = (1.0f - mix) * L[i] + mix * wetL;
			R[i] = (1.0f - mix) * R[i] + mix * wetR;

			wL = (wL + 1) % size;
			wR = (wR + 1) % size;
			phase += inc;
		}
		phase = std::fmod(phase, 2.0 * juce::MathConstants<double>::pi);
	}

private:
	float tap(const std::vector<float>& buf, int w, float delaySamples) const
	{
		float rd = (float)w - delaySamples;
		while (rd < 0) rd += (float)size;
		int i0 = (int)std::floor(rd);
		float frac = rd - (float)i0;
		int i1 = (i0 + 1) % size;
		i0 = i0 % size;
		return buf[(size_t)i0] * (1.0f - frac) + buf[(size_t)i1] * frac;
	}

	double sr = 44100.0;
	int size = 0;
	std::vector<float> bufL, bufR;
	int wL = 0, wR = 0;
	double phase = 0.0;
	double rate = 0.15;
	float base = 0.0f;
};