#include "PluginEditor.h"

RaveMorphEditor::RaveMorphEditor(RaveMorphProcessor& p)
	: AudioProcessorEditor(&p), proc(p)
{
	auto styleLabel = [this](juce::Label& l, juce::Justification j = juce::Justification::centredLeft)
		{
			l.setJustificationType(j);
			l.setColour(juce::Label::textColourId, juce::Colour(0xffb0b0b0));
			l.setFont(juce::Font(12.0f));
			addAndMakeVisible(l);
		};

	addAndMakeVisible(modelCombo);
	modelCombo.setTextWhenNothingSelected("Select RAVE model");
	modelCombo.onChange = [this]
		{
			const int idx = modelCombo.getSelectedItemIndex();
			if (idx >= 0) proc.loadModelByIndex(idx);
			updateLabels();
		};

	addAndMakeVisible(rescanBtn);
	rescanBtn.onClick = [this]
		{
			proc.getModelBrowser().rescan();
			refreshModelCombo();
		};

	styleLabel(modelHint);
	modelHint.setFont(juce::Font(10.0f));
	modelHint.setColour(juce::Label::textColourId, juce::Colour(0xff909090));

	addAndMakeVisible(loadABtn);
	addAndMakeVisible(loadBBtn);
	styleLabel(aLabel);
	styleLabel(bLabel);

	loadABtn.onClick = [this]
		{
			chooser = std::make_unique<juce::FileChooser>("Sound A", juce::File(),
				"*.wav;*.aiff;*.flac");
			chooser->launchAsync(juce::FileBrowserComponent::openMode
				| juce::FileBrowserComponent::canSelectFiles,
				[this](const juce::FileChooser& fc)
				{
					auto f = fc.getResult();
					if (f.existsAsFile()) proc.loadSampleA(f);
					updateLabels();
				});
		};
	loadBBtn.onClick = [this]
		{
			chooser = std::make_unique<juce::FileChooser>("Sound B", juce::File(),
				"*.wav;*.aiff;*.flac");
			chooser->launchAsync(juce::FileBrowserComponent::openMode
				| juce::FileBrowserComponent::canSelectFiles,
				[this](const juce::FileChooser& fc)
				{
					auto f = fc.getResult();
					if (f.existsAsFile()) proc.loadSampleB(f);
					updateLabels();
				});
		};

	addAndMakeVisible(bpmSyncToggle);
	bpmSyncToggle.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffb0b0b0));
	bpmSyncToggle.setToggleState(proc.isBpmSyncEnabled(), juce::dontSendNotification);
	bpmSyncToggle.onClick = [this]
		{
			proc.setBpmSyncEnabled(bpmSyncToggle.getToggleState());
			updateLabels();
		};

	auto setupBpmField = [this, &styleLabel](juce::Label& f)
		{
			styleLabel(f, juce::Justification::centred);
			f.setEditable(true);
			f.setColour(juce::Label::backgroundColourId, juce::Colour(0xff2a2a30));
			f.setColour(juce::Label::textColourId, juce::Colour(0xffd0d0d0));
		};
	setupBpmField(bpmAField);
	setupBpmField(bpmBField);
	bpmAField.onTextChange = [this]
		{
			proc.setManualBpmA(bpmAField.getText().getDoubleValue());
		};
	bpmBField.onTextChange = [this]
		{
			proc.setManualBpmB(bpmBField.getText().getDoubleValue());
		};
	styleLabel(bpmInfo);
	bpmInfo.setFont(juce::Font(10.0f));

	auto setupSlider = [this](juce::Slider& s)
		{
			s.setSliderStyle(juce::Slider::LinearHorizontal);
			s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 54, 18);
			s.setColour(juce::Slider::trackColourId, juce::Colour(0xff5a5a6a));
			s.setColour(juce::Slider::thumbColourId, juce::Colour(0xff9a8cff));
			addAndMakeVisible(s);
		};
	setupSlider(xfadeSlider);
	setupSlider(wideSlider);
	setupSlider(mixSlider);
	styleLabel(xfadeLabel);
	styleLabel(wideLabel);
	styleLabel(mixLabel);

	xfadeAttach = std::make_unique<Attach>(proc.apvts, "xfade", xfadeSlider);
	wideAttach = std::make_unique<Attach>(proc.apvts, "wide", wideSlider);
	mixAttach = std::make_unique<Attach>(proc.apvts, "mix", mixSlider);

	styleLabel(statusLabel, juce::Justification::centred);

	auto& mb = proc.getModelBrowser();
	juce::String hint = "Models folder: " + mb.getModelsDir().getFullPathName();
	if (mb.wasJustCreated() || mb.isEmpty())
		hint += "\n-> Put your RAVE .ts models here, then press Rescan.";
	modelHint.setText(hint, juce::dontSendNotification);

	refreshModelCombo();
	updateLabels();
	startTimerHz(4);
	setSize(460, 440);
}

RaveMorphEditor::~RaveMorphEditor() { stopTimer(); }

void RaveMorphEditor::refreshModelCombo()
{
	modelCombo.clear(juce::dontSendNotification);
	auto names = proc.getModelBrowser().getModelNames();
	for (int i = 0; i < names.size(); ++i)
		modelCombo.addItem(names[i], i + 1);

	const int idx = proc.getModelBrowser().indexOfPath(proc.getModelPath());
	if (idx >= 0) modelCombo.setSelectedItemIndex(idx, juce::dontSendNotification);
}

void RaveMorphEditor::updateLabels()
{
	auto nameOrDash = [](const juce::String& path) -> juce::String
		{
			return path.isEmpty() ? "-" : juce::File(path).getFileName();
		};
	aLabel.setText("A: " + nameOrDash(proc.getSampleAPath()), juce::dontSendNotification);
	bLabel.setText("B: " + nameOrDash(proc.getSampleBPath()), juce::dontSendNotification);

	auto fmt = [](double v) { return v > 0.0 ? juce::String(v, 1) : juce::String("?"); };
	bpmInfo.setText("Detected  A:" + fmt(proc.getDetectedBpmA())
		+ "  B:" + fmt(proc.getDetectedBpmB())
		+ "   Project:" + fmt(proc.getProjectBpm()),
		juce::dontSendNotification);

	const bool sync = proc.isBpmSyncEnabled();
	bpmAField.setEnabled(sync);
	bpmBField.setEnabled(sync);
}

void RaveMorphEditor::timerCallback()
{
	statusLabel.setText(proc.isRaveReady() ? "RAVE ready" : "Select model + A + B",
		juce::dontSendNotification);
	statusLabel.setColour(juce::Label::textColourId,
		proc.isRaveReady() ? juce::Colour(0xff80c080)
		: juce::Colour(0xff808080));
	updateLabels();
}

void RaveMorphEditor::paint(juce::Graphics& g)
{
	g.fillAll(juce::Colour(0xff1a1a1f));
	g.setColour(juce::Colour(0xff9a8cff));
	g.setFont(juce::Font(16.0f, juce::Font::bold));
	g.drawText("RAVE MORPH", getLocalBounds().removeFromTop(26),
		juce::Justification::centred);
}

void RaveMorphEditor::resized()
{
	auto r = getLocalBounds().reduced(12);
	r.removeFromTop(22);
	auto row = [&r](int h) { return r.removeFromTop(h).reduced(0, 2); };

	{
		auto rr = row(26);
		rescanBtn.setBounds(rr.removeFromRight(70));
		rr.removeFromRight(6);
		modelCombo.setBounds(rr);
	}
	modelHint.setBounds(row(28));
	r.removeFromTop(4);

	loadABtn.setBounds(row(24)); aLabel.setBounds(row(15));
	loadBBtn.setBounds(row(24)); bLabel.setBounds(row(15));
	r.removeFromTop(6);

	bpmSyncToggle.setBounds(row(22));
	{
		auto rr = row(22);
		auto half = rr.getWidth() / 2;
		auto la = rr.removeFromLeft(half);
		la.removeFromLeft(28); bpmAField.setBounds(la.removeFromLeft(60));
		rr.removeFromLeft(28); bpmBField.setBounds(rr.removeFromLeft(60));
	}
	bpmInfo.setBounds(row(16));
	r.removeFromTop(6);

	auto sliderRow = [&](juce::Label& lab, juce::Slider& s)
		{
			auto rr = row(24);
			lab.setBounds(rr.removeFromLeft(84));
			s.setBounds(rr);
		};
	sliderRow(xfadeLabel, xfadeSlider);
	sliderRow(wideLabel, wideSlider);
	sliderRow(mixLabel, mixSlider);

	r.removeFromTop(4);
	statusLabel.setBounds(row(18));
}