#include "PluginProcessor.h"
#include "PluginEditor.h"

RaveMorphProcessor::RaveMorphProcessor()
	: AudioProcessor(BusesProperties()
		.withOutput("Output", juce::AudioChannelSet::stereo(), true)),
	apvts(*this, nullptr, "STATE", createLayout())
{
	pXfade = apvts.getRawParameterValue("xfade");
	pWide = apvts.getRawParameterValue("wide");
	pMix = apvts.getRawParameterValue("mix");
}

juce::AudioProcessorValueTreeState::ParameterLayout RaveMorphProcessor::createLayout()
{
	using namespace juce;
	AudioProcessorValueTreeState::ParameterLayout layout;

	layout.add(std::make_unique<AudioParameterFloat>(
		ParameterID{ "xfade", 1 }, "Morph A-B",
		NormalisableRange<float>(0.0f, 1.0f, 0.0001f), 0.0f));

	layout.add(std::make_unique<AudioParameterFloat>(
		ParameterID{ "wide", 1 }, "Width",
		NormalisableRange<float>(0.0f, 1.0f, 0.0001f), 0.0f));

	layout.add(std::make_unique<AudioParameterFloat>(
		ParameterID{ "mix", 1 }, "Dry/Wet",
		NormalisableRange<float>(0.0f, 1.0f, 0.0001f), 1.0f));

	return layout;
}

void RaveMorphProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	hostSampleRate = sampleRate;
	widener.prepare(sampleRate, samplesPerBlock);
	playPos = 0;
	readPos = 0.0;
	lastXfade = -1.0f;

	envInc = (float)(1.0 / (0.005 * sampleRate));
	gainEnv = 0.0f;
	activeNotes = 0;
}

bool RaveMorphProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
	return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

bool RaveMorphProcessor::loadAudioFileMono(const juce::File& file,
	std::vector<float>& outRaw,
	double& outSrcSr)
{
	juce::AudioFormatManager fm;
	fm.registerBasicFormats();
	std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(file));
	if (reader == nullptr)
		return false;

	const int srcLen = (int)reader->lengthInSamples;
	juce::AudioBuffer<float> tmp((int)reader->numChannels, srcLen);
	reader->read(&tmp, 0, srcLen, 0, true, true);

	outRaw.assign((size_t)srcLen, 0.0f);
	for (int ch = 0; ch < tmp.getNumChannels(); ++ch)
	{
		const float* r = tmp.getReadPointer(ch);
		for (int i = 0; i < srcLen; ++i)
			outRaw[(size_t)i] += r[i];
	}
	const float chDiv = 1.0f / juce::jmax(1, tmp.getNumChannels());
	for (auto& v : outRaw) v *= chDiv;

	outSrcSr = reader->sampleRate;
	return true;
}

std::vector<float> RaveMorphProcessor::resampleToModel(const std::vector<float>& in,
	double srcSr) const
{
	const double dstSr = rave.isAvailable() ? (double)rave.getModelSampleRate() : srcSr;
	if (in.empty() || std::abs(srcSr - dstSr) < 1.0)
		return in;

	const int dstLen = (int)(in.size() * dstSr / srcSr);
	std::vector<float> out((size_t)dstLen, 0.0f);
	for (int i = 0; i < dstLen; ++i)
	{
		double srcPos = i * srcSr / dstSr;
		int i0 = (int)srcPos;
		double frac = srcPos - i0;
		int i1 = juce::jmin(i0 + 1, (int)in.size() - 1);
		out[(size_t)i] = (float)(in[(size_t)i0] * (1.0 - frac) + in[(size_t)i1] * frac);
	}
	return out;
}

bool RaveMorphProcessor::loadModelByIndex(int index)
{
	if (index < 0 || index >= models.getNumModels())
		return false;

	auto f = models.getModel(index);
	const bool ok = rave.load(f);
	if (ok)
	{
		modelPath = f.getFullPathName();
		restretchAndEncode();
	}
	return ok;
}

void RaveMorphProcessor::loadSampleA(const juce::File& wav)
{
	if (loadAudioFileMono(wav, rawA, srcSrA))
	{
		samplePathA = wav.getFullPathName();
		detectedBpmA = TempoEngine::detectBpm(rawA, srcSrA);
		restretchAndEncode();
	}
}

void RaveMorphProcessor::loadSampleB(const juce::File& wav)
{
	if (loadAudioFileMono(wav, rawB, srcSrB))
	{
		samplePathB = wav.getFullPathName();
		detectedBpmB = TempoEngine::detectBpm(rawB, srcSrB);
		restretchAndEncode();
	}
}

void RaveMorphProcessor::restretchAndEncode()
{
	auto prep = [this](const std::vector<float>& raw, double srcSr,
		double detected, double manual) -> std::vector<float>
		{
			if (raw.empty()) return {};

			std::vector<float> work = raw;
			if (bpmSync)
			{
				const double srcBpm = (manual > 0.0) ? manual : detected;
				if (srcBpm > 0.0 && projectBpm > 0.0)
					work = TempoEngine::stretchToBpm(raw, srcSr, srcBpm, projectBpm);
			}

			auto out = resampleToModel(work, srcSr);

			float peak = 1e-9f;
			for (auto v : out) peak = std::max(peak, std::abs(v));
			const float g = 0.9f / peak;
			for (auto& v : out) v *= g;
			return out;
		};

	dryA = prep(rawA, srcSrA, detectedBpmA, manualBpmA);
	dryB = prep(rawB, srcSrB, detectedBpmB, manualBpmB);

	if (rave.isAvailable() && !dryA.empty() && !dryB.empty())
	{
		rave.setSources(dryA, dryB);
		rave.request(pXfade->load(), true);
	}
}

void RaveMorphProcessor::processBlock(juce::AudioBuffer<float>& buffer,
	juce::MidiBuffer& midiMessages)
{
	juce::ScopedNoDenormals noDenormals;
	const int numSamples = buffer.getNumSamples();
	buffer.clear();

	if (auto* ph = getPlayHead())
	{
		if (auto pos = ph->getPosition())
		{
			if (auto bpm = pos->getBpm())
			{
				if (bpmSync && std::abs(*bpm - projectBpm) > 0.5)
				{
					projectBpm = *bpm;
					restretchAndEncode();
				}
				else
				{
					projectBpm = *bpm;
				}
			}
		}
	}

	const float xf = pXfade->load();
	if (std::abs(xf - lastXfade) > 0.001f)
	{
		rave.request(xf, true);
		lastXfade = xf;
	}

	const int n = rave.getMorphBuffer(morphBuffer);

	auto* L = buffer.getWritePointer(0);
	auto* R = buffer.getWritePointer(1);

	const double modelSr = (double)rave.getModelSampleRate();
	const double ratio = modelSr / hostSampleRate;
	const float  mix = pMix->load();

	const int dnA = (int)dryA.size();
	const int dnB = (int)dryB.size();

	auto midiIt = midiMessages.cbegin();
	const auto midiEnd = midiMessages.cend();

	for (int i = 0; i < numSamples; ++i)
	{
		bool retrigger = false;

		while (midiIt != midiEnd && (*midiIt).samplePosition <= i)
		{
			const auto msg = (*midiIt).getMessage();
			if (msg.isNoteOn())
			{
				++activeNotes;
				retrigger = true;
			}
			else if (msg.isNoteOff())
			{
				activeNotes = juce::jmax(0, activeNotes - 1);
			}
			else if (msg.isAllNotesOff() || msg.isAllSoundOff())
			{
				activeNotes = 0;
			}
			++midiIt;
		}

		if (retrigger)
			readPos = 0.0;

		const float target = (activeNotes > 0) ? 1.0f : 0.0f;
		if (gainEnv < target)      gainEnv = juce::jmin(target, gainEnv + envInc);
		else if (gainEnv > target) gainEnv = juce::jmax(target, gainEnv - envInc);

		float wet = 0.0f;
		if (n > 0)
		{
			if (readPos >= (double)n) readPos -= (double)n;
			const int i0 = (int)readPos;
			const int i1 = (i0 + 1) % n;
			const float frac = (float)(readPos - (double)i0);
			wet = morphBuffer[(size_t)i0] * (1.0f - frac) + morphBuffer[(size_t)i1] * frac;
		}

		float dry = 0.0f;
		if (dnA > 0 || dnB > 0)
		{
			const int pos = (int)readPos;
			const float a = (dnA > 0) ? dryA[(size_t)(pos % dnA)] : 0.0f;
			const float b = (dnB > 0) ? dryB[(size_t)(pos % dnB)] : 0.0f;
			dry = a * (1.0f - xf) + b * xf;
		}

		const float s = (dry * (1.0f - mix) + wet * mix) * gainEnv;
		L[i] = s;
		R[i] = s;

		if (activeNotes > 0 && n > 0)
			readPos += ratio;
	}

	widener.process(L, R, numSamples, pWide->load());

	for (int i = 0; i < numSamples; ++i)
	{
		L[i] = juce::jlimit(-1.0f, 1.0f, L[i]);
		R[i] = juce::jlimit(-1.0f, 1.0f, R[i]);
	}
}

juce::AudioProcessorEditor* RaveMorphProcessor::createEditor()
{
	return new RaveMorphEditor(*this);
}

void RaveMorphProcessor::getStateInformation(juce::MemoryBlock& destData)
{
	auto state = apvts.copyState();
	state.setProperty("modelPath", modelPath, nullptr);
	state.setProperty("samplePathA", samplePathA, nullptr);
	state.setProperty("samplePathB", samplePathB, nullptr);
	state.setProperty("manualBpmA", manualBpmA, nullptr);
	state.setProperty("manualBpmB", manualBpmB, nullptr);
	state.setProperty("bpmSync", bpmSync, nullptr);

	std::unique_ptr<juce::XmlElement> xml(state.createXml());
	copyXmlToBinary(*xml, destData);
}

void RaveMorphProcessor::setStateInformation(const void* data, int sizeInBytes)
{
	std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
	if (xml == nullptr) return;

	auto tree = juce::ValueTree::fromXml(*xml);
	if (!tree.isValid()) return;

	apvts.replaceState(tree);

	modelPath = tree.getProperty("modelPath", "").toString();
	samplePathA = tree.getProperty("samplePathA", "").toString();
	samplePathB = tree.getProperty("samplePathB", "").toString();
	manualBpmA = (double)tree.getProperty("manualBpmA", 0.0);
	manualBpmB = (double)tree.getProperty("manualBpmB", 0.0);
	bpmSync = (bool)tree.getProperty("bpmSync", false);

	if (modelPath.isNotEmpty())
	{
		juce::File mf(modelPath);
		if (mf.existsAsFile()) rave.load(mf);
	}
	if (samplePathA.isNotEmpty())
	{
		juce::File a(samplePathA);
		if (a.existsAsFile() && loadAudioFileMono(a, rawA, srcSrA))
			detectedBpmA = TempoEngine::detectBpm(rawA, srcSrA);
	}
	if (samplePathB.isNotEmpty())
	{
		juce::File b(samplePathB);
		if (b.existsAsFile() && loadAudioFileMono(b, rawB, srcSrB))
			detectedBpmB = TempoEngine::detectBpm(rawB, srcSrB);
	}
	restretchAndEncode();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
	return new RaveMorphProcessor();
}