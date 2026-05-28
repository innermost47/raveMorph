#pragma once

#include "JuceHeader.h"
#include "PluginProcessor.h"

class RaveMorphEditor : public juce::AudioProcessorEditor,
	private juce::Timer
{
public:
	explicit RaveMorphEditor(RaveMorphProcessor&);
	~RaveMorphEditor() override;

	void paint(juce::Graphics&) override;
	void resized() override;

private:
	void timerCallback() override;
	void updateLabels();
	void refreshModelCombo();

	RaveMorphProcessor& proc;

	juce::ComboBox   modelCombo;
	juce::TextButton rescanBtn{ "Rescan" };
	juce::Label      modelHint;

	juce::TextButton loadABtn{ "Load Sound A" };
	juce::TextButton loadBBtn{ "Load Sound B" };
	juce::Label      aLabel, bLabel;

	juce::ToggleButton bpmSyncToggle{ "Sync to project BPM" };
	juce::Label   bpmAField{ {}, "" };
	juce::Label   bpmBField{ {}, "" };
	juce::Label   bpmInfo;

	juce::Slider xfadeSlider, wideSlider, mixSlider;
	juce::Label  xfadeLabel{ {}, "Morph A-B" };
	juce::Label  wideLabel{ {}, "Width" };
	juce::Label  mixLabel{ {}, "Dry/Wet" };

	juce::Label  statusLabel;

	using Attach = juce::AudioProcessorValueTreeState::SliderAttachment;
	std::unique_ptr<Attach> xfadeAttach, wideAttach, mixAttach;

	std::unique_ptr<juce::FileChooser> chooser;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RaveMorphEditor)
};