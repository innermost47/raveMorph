#pragma once

#include "JuceHeader.h"

#if RAVEMORPH_HAVE_TORCH
#include <torch/script.h>
#endif

#include <atomic>
#include <mutex>
#include <thread>
#include <vector>


class RaveEngine
{
public:
	RaveEngine() = default;

	~RaveEngine()
	{
		stopWorker();
	}

	bool isAvailable() const noexcept
	{
#if RAVEMORPH_HAVE_TORCH
		return modelLoaded.load();
#else
		return false;
#endif
	}

	int getModelSampleRate() const noexcept { return modelSampleRate.load(); }

	bool load(const juce::File& tsFile)
	{
#if RAVEMORPH_HAVE_TORCH
		try
		{
			auto loaded = torch::jit::load(tsFile.getFullPathName().toStdString());
			loaded.eval();

			int sr = 44100;
			try
			{
				auto attr = loaded.attr("sr");
				if (attr.isInt())
					sr = (int)attr.toInt();
			}
			catch (...) {}

			{
				std::lock_guard<std::mutex> lk(modelMutex);
				model = std::make_unique<torch::jit::script::Module>(std::move(loaded));
			}
			modelSampleRate.store(sr);
			modelLoaded.store(true);
			modelPath = tsFile.getFullPathName();
			return true;
		}
		catch (const std::exception& e)
		{
			juce::Logger::writeToLog(juce::String("RAVE load failed: ") + e.what());
			modelLoaded.store(false);
			return false;
		}
#else
		juce::ignoreUnused(tsFile);
		return false;
#endif
	}

	juce::String getModelPath() const { return modelPath; }

	void setSources(const std::vector<float>& a, const std::vector<float>& b)
	{
#if RAVEMORPH_HAVE_TORCH
		if (!modelLoaded.load())
			return;

		std::lock_guard<std::mutex> lk(modelMutex);
		try
		{
			torch::NoGradGuard ng;
			latentA = std::make_unique<torch::Tensor>(encode(a));
			latentB = std::make_unique<torch::Tensor>(encode(b));

			auto fA = latentA->size(-1);
			auto fB = latentB->size(-1);
			auto f = std::min(fA, fB);
			*latentA = latentA->narrow(-1, 0, f);
			*latentB = latentB->narrow(-1, 0, f);
			haveLatents.store(true);
		}
		catch (const std::exception& e)
		{
			juce::Logger::writeToLog(juce::String("RAVE encode failed: ") + e.what());
			haveLatents.store(false);
		}
#else
		juce::ignoreUnused(a, b);
#endif
	}

	bool hasSources() const noexcept { return haveLatents.load(); }

	void request(float t, bool slerp)
	{
		targetT.store(t);
		targetSlerp.store(slerp);
		dirty.store(true);
		startWorker();
	}

	int getMorphBuffer(std::vector<float>& dest)
	{
		std::lock_guard<std::mutex> lk(bufferMutex);
		if (morphBuffer.empty())
			return 0;
		dest = morphBuffer;
		return (int)dest.size();
	}

private:
#if RAVEMORPH_HAVE_TORCH
	torch::Tensor encode(const std::vector<float>& audio)
	{
		auto x = torch::from_blob((void*)audio.data(),
			{ 1, 1, (long)audio.size() },
			torch::kFloat32).clone();
		auto res = model->get_method("encode") ({ x }).toTensor();
		return res;
	}

	torch::Tensor lerp(const torch::Tensor& a, const torch::Tensor& b, float t)
	{
		return a * (1.0f - t) + b * t;
	}

	torch::Tensor slerp(const torch::Tensor& a, const torch::Tensor& b, float t)
	{
		auto af = a.flatten();
		auto bf = b.flatten();
		auto dot = torch::clamp(torch::dot(af, bf)
			/ (af.norm() * bf.norm() + 1e-9f), -1.0f, 1.0f);
		auto omega = torch::acos(dot);
		auto so = torch::sin(omega) + 1e-9f;
		auto wa = torch::sin((1.0f - t) * omega) / so;
		auto wb = torch::sin(t * omega) / so;
		return a * wa + b * wb;
	}

	std::vector<float> decode(float t, bool useSlerp)
	{
		torch::NoGradGuard ng;
		torch::Tensor z = useSlerp ? slerp(*latentA, *latentB, t)
			: lerp(*latentA, *latentB, t);
		auto out = model->get_method("decode") ({ z }).toTensor().reshape({ -1 });
		out = out.contiguous();

		std::vector<float> result(out.size(0));
		std::memcpy(result.data(), out.data_ptr<float>(),
			result.size() * sizeof(float));

		float peak = 1e-9f;
		for (auto v : result) peak = std::max(peak, std::abs(v));
		float g = 0.9f / peak;
		for (auto& v : result) v *= g;
		return result;
	}
#endif

	void startWorker()
	{
		bool expected = false;
		if (workerRunning.compare_exchange_strong(expected, true))
			worker = std::thread([this] { workerLoop(); });
	}

	void stopWorker()
	{
		stopFlag.store(true);
		if (worker.joinable())
			worker.join();
		workerRunning.store(false);
		stopFlag.store(false);
	}

	void workerLoop()
	{
#if RAVEMORPH_HAVE_TORCH
		while (!stopFlag.load())
		{
			if (!dirty.exchange(false))
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(5));
				continue;
			}
			if (!haveLatents.load())
				continue;

			float t = targetT.load();
			bool s = targetSlerp.load();

			std::vector<float> out;
			{
				std::lock_guard<std::mutex> lk(modelMutex);
				try { out = decode(t, s); }
				catch (...) { continue; }
			}
			if (!dirty.load())
			{
				std::lock_guard<std::mutex> lk(bufferMutex);
				morphBuffer = std::move(out);
			}
		}
#endif
		workerRunning.store(false);
	}

#if RAVEMORPH_HAVE_TORCH
	std::unique_ptr<torch::jit::script::Module> model;
	std::unique_ptr<torch::Tensor> latentA;
	std::unique_ptr<torch::Tensor> latentB;
#endif

	std::mutex modelMutex;
	std::mutex bufferMutex;
	std::vector<float> morphBuffer;

	std::atomic<bool> modelLoaded{ false };
	std::atomic<bool> haveLatents{ false };
	std::atomic<int>  modelSampleRate{ 44100 };

	std::atomic<float> targetT{ 0.0f };
	std::atomic<bool>  targetSlerp{ true };
	std::atomic<bool>  dirty{ false };

	std::thread worker;
	std::atomic<bool> workerRunning{ false };
	std::atomic<bool> stopFlag{ false };

	juce::String modelPath;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RaveEngine)
};