#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <vector>
#include "DSPUtils.h"

class AutoMasterProcessor : public juce::AudioProcessor
{
public:
    enum ParamIndex
    {
        PInGain, PHarshFreq, PDeHarsh, PDeAir, PLp, PWarmth, PWidth, PBassMono,
        PTransient, PSat, PGlue, PMakeup, PTarget, PCeiling, PBypass, PCount
    };

    static constexpr const char* kIds[PCount] = {
        "inGain", "harshFreq", "deHarsh", "deAir", "lpFreq", "warmth", "width", "bassMono",
        "transient", "saturation", "glue", "makeup", "target", "ceiling", "bypass"
    };

    AutoMasterProcessor();
    ~AutoMasterProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "DeAI Master"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- Analisis otomatis (dipanggil dari thread UI) ----
    void requestAnalysis() { analysisCmd.store (1); }
    void requestStop()     { analysisCmd.store (2); }
    int   getAnalysisState() const    { return analysisState.load (std::memory_order_acquire); } // 0 idle, 1 running, 2 siap
    float getAnalysisProgress() const { return analysisProgress.load(); }
    int   getAnalysisMsg() const      { return analysisMsg.load(); } // 0 none, 1 diterapkan, 2 sinyal terlalu pendek
    void  applyAnalysisResults();

    // ---- Meter (dibaca UI) ----
    std::atomic<float> meterPeakDb { -100.f }, meterLufs { -100.f }, meterLimGr { 0.f };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

private:
    void setParam (int idx, float value);

    // dynamic EQ band
    struct DynBand
    {
        dsputil::Biquad det, filt;
        double env = 0, gDb = 0, freq = 4000, q = 1.2, refDb = -14, maxCut = 6;
    };
    void updateDynBand (DynBand& b, double amount);

    // lookahead brickwall limiter
    struct Limiter
    {
        int N = 96, pos = 0;
        std::vector<float> dl, dr, gRing, mRing;
        double sumM = 0, rGain = 1, relCoef = 0.001;

        void prepare (double sr)
        {
            N = std::max (8, (int) (0.002 * sr));
            dl.assign ((size_t) N, 0.f); dr.assign ((size_t) N, 0.f);
            gRing.assign ((size_t) N, 1.f); mRing.assign ((size_t) N, 1.f);
            pos = 0; sumM = (double) N; rGain = 1.0;
            relCoef = 1.0 - std::exp (-1.0 / (sr * 0.08));
        }

        inline float process (float& l, float& r, float ceilLin)
        {
            const float peak = std::max (std::abs (l), std::abs (r));
            const float need = peak > ceilLin ? ceilLin / peak : 1.0f;
            rGain = std::min ((double) need, rGain + (1.0 - rGain) * relCoef);
            gRing[(size_t) pos] = (float) rGain;

            float mn = 1.0f;
            for (int k = 0; k < N; ++k) mn = std::min (mn, gRing[(size_t) k]);

            sumM += (double) mn - (double) mRing[(size_t) pos];
            mRing[(size_t) pos] = mn;
            const float G = (float) (sumM / (double) N);

            dl[(size_t) pos] = l; dr[(size_t) pos] = r;
            const int rd = (pos + 1) % N;            // sampel tertua = delay N-1
            l = dl[(size_t) rd] * G;
            r = dr[(size_t) rd] * G;
            pos = rd;
            return G;
        }
    };

    // analisis
    void startAnalysisInternal();
    void analyseInput (const float* L, const float* R, int n);
    void analysePost (const float* L, const float* R, int n);
    void analysisCommit (int n);
    void finishAnalysis();

    std::atomic<float>* prm[PCount] {};
    double sr = 44100.0;
    int maxBlock = 512;

    dsputil::Biquad hpf, warmShelf, lp1, lp2, sideHp1, sideHp2;
    DynBand bandHarsh, bandAir;
    double fullEnv = 0, tFast = 0, tSlow = 0, tGainDb = 0;
    double glueAvgSq = 0, glueGr = 0;
    int dynCtr = 0;
    double cEnvA = 0, cEnvR = 0, tfA = 0, tfR = 0, tsA = 0, tsR = 0, tSm = 0;
    double glueAtk = 0, glueRel = 0, glueAvgK = 0, lufsK = 0;

    juce::SmoothedValue<float> inGainSm, widthSm, makeupSm;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    Limiter limiter;

    // meter keluaran (K-weighting)
    dsputil::Biquad kOutShelf, kOutHpf;
    double lufsEnergy = 0, peakHold = -100.0;

    // state analisis
    enum { kLow, kMid, kPres, kAir, kSide, kMidFull, kFull, kPost, kN };
    struct AnalysisResult { float lowRel = 0, presRel = 0, airRel = 0, sideRel = -10, crestDb = 12, lufsPost = -20; };
    std::atomic<int> analysisCmd { 0 }, analysisState { 0 }, analysisMsg { 0 };
    std::atomic<float> analysisProgress { 0.f };
    double blk[kN] {}, tot[kN] {};
    double blkPeak = 0, totPeak = 0;
    long long blkCount = 0, totCount = 0;
    dsputil::Biquad aLow, aMid, aPres, aAir, kPostShelf, kPostHpf;
    AnalysisResult result;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoMasterProcessor)
};
