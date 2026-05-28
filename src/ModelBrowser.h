#pragma once
#include "JuceHeader.h"

class ModelBrowser
{
public:
	ModelBrowser()
	{
		modelsDir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
			.getChildFile("RaveMorph")
			.getChildFile("Models");

		if (!modelsDir.exists())
		{
			modelsDir.createDirectory();
			justCreated = true;
		}
		rescan();
	}

	void rescan()
	{
		files.clear();
		if (modelsDir.isDirectory())
		{
			for (const auto& f : modelsDir.findChildFiles(juce::File::findFiles, false, "*.ts"))
				files.add(f);
		}
	}

	int getNumModels() const { return files.size(); }
	juce::File getModel(int i) const { return files[i]; }
	juce::StringArray getModelNames() const
	{
		juce::StringArray names;
		for (const auto& f : files)
			names.add(f.getFileNameWithoutExtension());
		return names;
	}

	int indexOfPath(const juce::String& fullPath) const
	{
		for (int i = 0; i < files.size(); ++i)
			if (files[i].getFullPathName() == fullPath)
				return i;
		return -1;
	}

	juce::File getModelsDir() const { return modelsDir; }
	bool wasJustCreated() const { return justCreated; }
	bool isEmpty() const { return files.isEmpty(); }

private:
	juce::File modelsDir;
	juce::Array<juce::File> files;
	bool justCreated = false;
};