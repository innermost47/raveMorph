#pragma once

#include "JuceHeader.h"
#include "RaveEngine.h"
#include "Widener.h"
#include "ModelBrowser.h"
#include "TempoEngine.h"
#include <vector>

class RaveMorphProcessor : public juce::AudioProcessor
{
public:
	RaveMorphProcessor();
	~RaveMorphProcessor() override = default;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
	void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

	juce::AudioProcessorEditor* createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "RaveMorph"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return false; }
	bool isMidiEffect() const override { return false; }
	double getTailLengthSeconds() const override { return 0.0; }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return {}; }
	void changeProgramName(int, const juce::String&) override {}

	void getStateInformation(juce::MemoryBlock& destData) override;
	void setStateInformation(const void* data, int sizeInBytes) override;

	bool loadModelByIndex(int index);
	void loadSampleA(const juce::File& wav);
	void loadSampleB(const juce::File& wav);

	void setManualBpmA(double bpm) { manualBpmA = bpm; restretchAndEncode(); }
	void setManualBpmB(double bpm) { manualBpmB = bpm; restretchAndEncode(); }
	void setBpmSyncEnabled(bool on) { bpmSync = on; restretchAndEncode(); }

	double getDetectedBpmA() const { return detectedBpmA; }
	double getDetectedBpmB() const { return detectedBpmB; }
	double getProjectBpm()   const { return projectBpm; }
	bool   isBpmSyncEnabled() const { return bpmSync; }

	juce::String getModelPath()   const { return modelPath; }
	juce::String getSampleAPath() const { return samplePathA; }
	juce::String getSampleBPath() const { return samplePathB; }
	bool         isRaveReady()    const { return rave.isAvailable() && rave.hasSources(); }

	ModelBrowser& getModelBrowser() { return models; }

	juce::AudioProcessorValueTreeState apvts;

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

	bool loadAudioFileMono(const juce::File& file, std::vector<float>& outRaw, double& outSrcSr);
	void restretchAndEncode();
	std::vector<float> resampleToModel(const std::vector<float>& in, double srcSr) const;

	RaveEngine   rave;
	Widener      widener;
	ModelBrowser models;

	std::atomic<float>* pXfade{ nullptr };
	std::atomic<float>* pWide{ nullptr };
	std::atomic<float>* pMix{ nullptr };

	juce::String modelPath, samplePathA, samplePathB;

	std::vector<float> rawA, rawB;
	double srcSrA = 0.0, srcSrB = 0.0;

	std::vector<float> dryA, dryB;

	double detectedBpmA = 0.0, detectedBpmB = 0.0;
	double manualBpmA = 0.0, manualBpmB = 0.0;
	double projectBpm = 120.0;
	bool   bpmSync = false;

	std::vector<float> morphBuffer;
	int  playPos = 0;
	float lastXfade = -1.0f;
	double readPos = 0.0;

	int   activeNotes = 0;
	float gainEnv = 0.0f;
	float envInc = 0.0f;

	double hostSampleRate = 44100.0;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RaveMorphProcessor)
};