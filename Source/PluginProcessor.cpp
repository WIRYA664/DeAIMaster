#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace dsputil;

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout AutoMasterProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto addF = [&] (int idx, const juce::String& name, float mn, float mx, float def, const juce::String& unit)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { kIds[idx], 1 }, name,
            juce::NormalisableRange<float> (mn, mx, 0.01f), def,
            juce::AudioParameterFloatAttributes().withLabel (unit)));
    };

    addF (PInGain,    "Input Gain",      -12.f,   12.f,    0.f,   "dB");
    addF (PHarshFreq, "De-Harsh Freq",  2500.f, 7000.f, 4000.f,   "Hz");
    addF (PDeHarsh,   "De-Harsh",          0.f,  100.f,   25.f,   "%");
    addF (PDeAir,     "De-Air",            0.f,  100.f,   20.f,   "%");
    addF (PLp,        "Low-Pass",       8000.f, 20000.f, 18000.f, "Hz");
    addF (PWarmth,    "Warmth",           -3.f,    3.f,    0.f,   "dB");
    addF (PWidth,     "Stereo Width",      0.f,  150.f,  100.f,   "%");
    addF (PBassMono,  "Bass Mono",         0.f,  250.f,  100.f,   "Hz");
    addF (PTransient, "Transient",      -100.f,  100.f,   10.f,   "%");
    addF (PSat,       "Saturation",        0.f,  100.f,   20.f,   "%");
    addF (PGlue,      "Glue Comp",         0.f,  100.f,   25.f,   "%");
    addF (PMakeup,    "Makeup Gain",     -12.f,   24.f,    0.f,   "dB");
    addF (PTarget,    "Target LUFS",     -20.f,   -6.f,  -14.f,   "LUFS");
    addF (PCeiling,   "Ceiling",          -3.f,   -0.1f,  -1.f,   "dB");

    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { kIds[PBypass], 1 }, "Bypass", false));
    return layout;
}

AutoMasterProcessor::AutoMasterProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (int i = 0; i < PCount; ++i)
        prm[i] = apvts.getRawParameterValue (kIds[i]);

    bandHarsh.freq = 4000; bandHarsh.q = 1.2; bandHarsh.refDb = -14; bandHarsh.maxCut = 6.0;
    bandAir.freq = 11000;  bandAir.q = 0.8;   bandAir.refDb = -20;   bandAir.maxCut = 8.0;
}

bool AutoMasterProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

//==============================================================================
void AutoMasterProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = juce::jmax (samplesPerBlock, 64);

    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
        2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampler->initProcessing ((size_t) maxBlock);
    oversampler->reset();

    limiter.prepare (sr);
    setLatencySamples ((int) std::ceil (oversampler->getLatencyInSamples()) + limiter.N - 1);

    cEnvA = onePoleCoef (sr, 3.0);   cEnvR = onePoleCoef (sr, 40.0);
    tfA = onePoleCoef (sr, 0.5);     tfR = onePoleCoef (sr, 25.0);
    tsA = onePoleCoef (sr, 15.0);    tsR = onePoleCoef (sr, 120.0);
    tSm = 1.0 - onePoleCoef (sr, 1.0);
    glueAtk = 1.0 - onePoleCoef (sr, 20.0);
    glueRel = 1.0 - onePoleCoef (sr, 150.0);
    glueAvgK = 1.0 - onePoleCoef (sr, 600.0);
    lufsK = 1.0 - onePoleCoef (sr, 1500.0);

    for (auto* f : { &hpf, &warmShelf, &lp1, &lp2, &sideHp1, &sideHp2, &kOutShelf, &kOutHpf,
                     &aLow, &aMid, &aPres, &aAir, &kPostShelf, &kPostHpf,
                     &bandHarsh.det, &bandHarsh.filt, &bandAir.det, &bandAir.filt })
        f->reset();

    bandHarsh.env = bandAir.env = 0; bandHarsh.gDb = bandAir.gDb = 0;
    fullEnv = tFast = tSlow = tGainDb = 0; glueAvgSq = 1e-6; glueGr = 0; lufsEnergy = 0; peakHold = -100.0;

    // K-weighting (pendekatan ITU-R BS.1770)
    kOutShelf.setHighShelf (sr, 1681.97, 3.999, 0.7072);
    kOutHpf.setHighpass (sr, 38.135, 0.5003);
    kPostShelf.setHighShelf (sr, 1681.97, 3.999, 0.7072);
    kPostHpf.setHighpass (sr, 38.135, 0.5003);

    aLow.setBandpass (sr, 120.0, 0.9);
    aMid.setBandpass (sr, 1000.0, 0.9);
    aPres.setBandpass (sr, 4000.0, 0.9);
    aAir.setBandpass (sr, 11000.0, 0.9);

    inGainSm.reset (sr, 0.03);  inGainSm.setCurrentAndTargetValue (1.0f);
    widthSm.reset (sr, 0.03);   widthSm.setCurrentAndTargetValue (1.0f);
    makeupSm.reset (sr, 0.03);  makeupSm.setCurrentAndTargetValue (1.0f);

    analysisState.store (0);
}

//==============================================================================
void AutoMasterProcessor::updateDynBand (DynBand& b, double amount)
{
    double target = 0.0;
    if (amount > 0.0 && fullEnv > 1e-4)
    {
        const double excess = (linToDb (b.env) - linToDb (fullEnv)) - b.refDb;
        target = -juce::jlimit (0.0, b.maxCut, excess * 0.8) * amount;
    }
    b.gDb += (target - b.gDb) * (target < b.gDb ? 0.4 : 0.06);
    b.filt.setPeak (sr, b.freq, b.q, b.gDb);
}

void AutoMasterProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0) return;
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    // perintah analisis dari UI
    const int cmd = analysisCmd.exchange (0);
    if (cmd == 1) startAnalysisInternal();
    else if (cmd == 2 && analysisState.load() == 1) finishAnalysis();

    if (prm[PBypass]->load() > 0.5f) return;

    const bool analysing = analysisState.load (std::memory_order_relaxed) == 1;
    if (analysing) analyseInput (L, R, n);

    // ---- parameter ----
    const double inGainDb = prm[PInGain]->load();
    const double harshAmt = prm[PDeHarsh]->load() / 100.0;
    const double airAmt   = prm[PDeAir]->load() / 100.0;
    const double lpFreq   = prm[PLp]->load();
    const double warmth   = prm[PWarmth]->load();
    const double width    = prm[PWidth]->load() / 100.0;
    const double bassMono = prm[PBassMono]->load();
    const double tAmt     = prm[PTransient]->load() / 100.0;
    const double sat      = prm[PSat]->load();
    const double glue     = prm[PGlue]->load() / 100.0;
    const double makeupDb = prm[PMakeup]->load();
    const double ceilDb   = prm[PCeiling]->load();

    inGainSm.setTargetValue ((float) dbToLin (inGainDb));
    widthSm.setTargetValue ((float) width);
    makeupSm.setTargetValue ((float) dbToLin (makeupDb));

    hpf.setHighpass (sr, 25.0, 0.707);
    warmShelf.setLowShelf (sr, 140.0, warmth, 0.7);
    const bool lpOn = lpFreq < 19900.0;
    if (lpOn) { lp1.setLowpass (sr, lpFreq, 0.5412); lp2.setLowpass (sr, lpFreq, 1.3066); }
    const bool sideOn = bassMono > 20.0;
    if (sideOn) { sideHp1.setHighpass (sr, bassMono, 0.5412); sideHp2.setHighpass (sr, bassMono, 1.3066); }
    bandHarsh.freq = prm[PHarshFreq]->load();
    bandHarsh.det.setBandpass (sr, bandHarsh.freq, 1.2);
    bandAir.det.setBandpass (sr, bandAir.freq, 0.8);

    // ================= Tahap A: EQ, de-harsh, stereo, transient =================
    for (int i = 0; i < n; ++i)
    {
        const double g = (double) inGainSm.getNextValue();
        double l = (double) L[i] * g, r = (double) R[i] * g;

        l = hpf.process (0, l);        r = hpf.process (1, r);
        l = warmShelf.process (0, l);  r = warmShelf.process (1, r);

        // dynamic EQ (de-harsh + de-air), detektor dari sinyal mid
        const double m0 = 0.5 * (l + r);
        fullEnv       = follow (fullEnv, std::abs (m0), cEnvA, cEnvR);
        bandHarsh.env = follow (bandHarsh.env, std::abs (bandHarsh.det.process (0, m0)), cEnvA, cEnvR);
        bandAir.env   = follow (bandAir.env,   std::abs (bandAir.det.process (0, m0)),   cEnvA, cEnvR);
        if (++dynCtr >= 16)
        {
            dynCtr = 0;
            updateDynBand (bandHarsh, harshAmt);
            updateDynBand (bandAir, airAmt);
        }
        l = bandAir.filt.process (0, bandHarsh.filt.process (0, l));
        r = bandAir.filt.process (1, bandHarsh.filt.process (1, r));

        // low-pass 24 dB/oct (buang artefak codec di atas ~16-18 kHz)
        if (lpOn)
        {
            l = lp2.process (0, lp1.process (0, l));
            r = lp2.process (1, lp1.process (1, r));
        }

        // mid/side: bass mono + width
        const double w = (double) widthSm.getNextValue();
        double m = 0.5 * (l + r), s = 0.5 * (l - r);
        if (sideOn) s = sideHp2.process (0, sideHp1.process (0, s));
        s *= w;
        l = m + s;  r = m - s;

        // transient shaper (linked)
        const double mm = std::abs (0.5 * (l + r));
        tFast = follow (tFast, mm, tfA, tfR);
        tSlow = follow (tSlow, mm, tsA, tsR);
        const double diff = 20.0 * std::log10 ((tFast + 1e-5) / (tSlow + 1e-5));
        const double tg = juce::jlimit (-6.0, 6.0, tAmt * juce::jmax (0.0, diff) * 0.5);
        tGainDb += (tg - tGainDb) * tSm;
        const double tl = std::exp (tGainDb * 0.1151292546);
        l *= tl; r *= tl;

        L[i] = (float) l;
        R[i] = (float) r;
    }

    // ================= Tahap B: saturasi (oversampling 2x) =================
    {
        const bool satOn = sat > 0.5;
        const float gs = 1.0f + (float) sat * 0.02f;
        const float bias = 0.06f * (float) (sat / 100.0);
        const float tb = std::tanh (gs * bias);
        const float inv = 1.0f / gs;

        for (int off = 0; off < n; off += maxBlock)
        {
            const int len = juce::jmin (maxBlock, n - off);
            float* c[2] = { L + off, R + off };
            juce::dsp::AudioBlock<float> ab (c, 2, (size_t) len);
            auto up = oversampler->processSamplesUp (ab);
            if (satOn)
            {
                for (size_t ch = 0; ch < 2; ++ch)
                {
                    float* d = up.getChannelPointer (ch);
                    for (size_t k = 0; k < up.getNumSamples(); ++k)
                        d[k] = (std::tanh (gs * (d[k] + bias)) - tb) * inv;
                }
            }
            oversampler->processSamplesDown (ab);
        }
    }

    // ================= Tahap C: glue compressor (level-independen) + makeup =================
    {
        const double ratio = 1.0 + glue * 3.0;   // 1:1 .. 4:1
        const double k = 1.0 - 1.0 / ratio;
        for (int i = 0; i < n; ++i)
        {
            double l = L[i], r = R[i];
            if (glue > 0.001)
            {
                const double peak = std::max (std::abs (l), std::abs (r));
                glueAvgSq += (peak * peak - glueAvgSq) * glueAvgK;
                const double thr = 10.0 * std::log10 (glueAvgSq + 1e-12) + 2.0;
                const double over = linToDb (peak) - thr;
                const double tgt = over > 0.0 ? over * k : 0.0;
                glueGr += (tgt - glueGr) * (tgt > glueGr ? glueAtk : glueRel);
                const double gg = dbToLin (-glueGr);
                l *= gg; r *= gg;
            }
            const double mk = (double) makeupSm.getNextValue();
            L[i] = (float) (l * mk);
            R[i] = (float) (r * mk);
        }
    }

    if (analysing)
    {
        analysePost (L, R, n);
        analysisCommit (n);
    }

    // ================= Tahap D: limiter lookahead + meter =================
    {
        const float ceilLin = (float) dbToLin (ceilDb);
        float minG = 1.0f, peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            minG = std::min (minG, limiter.process (l, r, ceilLin));
            L[i] = l; R[i] = r;
            peak = std::max (peak, std::max (std::abs (l), std::abs (r)));

            const double kl = kOutHpf.process (0, kOutShelf.process (0, (double) l));
            const double kr = kOutHpf.process (1, kOutShelf.process (1, (double) r));
            lufsEnergy += (kl * kl + kr * kr - lufsEnergy) * lufsK;
        }
        const double pk = linToDb ((double) peak);
        peakHold = std::max (pk, peakHold - 20.0 * (double) n / sr);
        meterPeakDb.store ((float) peakHold);
        meterLufs.store ((float) (-0.691 + 10.0 * std::log10 (lufsEnergy + 1e-12)));
        meterLimGr.store ((float) linToDb ((double) minG));
    }
}

//==============================================================================
// Analisis otomatis
//==============================================================================
void AutoMasterProcessor::startAnalysisInternal()
{
    for (auto& v : blk) v = 0.0;
    for (auto& v : tot) v = 0.0;
    blkPeak = totPeak = 0.0;
    blkCount = totCount = 0;
    for (auto* f : { &aLow, &aMid, &aPres, &aAir, &kPostShelf, &kPostHpf }) f->reset();
    analysisProgress.store (0.f);
    analysisMsg.store (0);
    analysisState.store (1, std::memory_order_release);
}

void AutoMasterProcessor::analyseInput (const float* L, const float* R, int n)
{
    for (int i = 0; i < n; ++i)
    {
        const double l = L[i], r = R[i];
        const double m = 0.5 * (l + r), s = 0.5 * (l - r);
        blk[kFull]    += 0.5 * (l * l + r * r);
        blk[kMidFull] += m * m;
        blk[kSide]    += s * s;
        const double xl = aLow.process (0, m),  xm = aMid.process (0, m);
        const double xp = aPres.process (0, m), xa = aAir.process (0, m);
        blk[kLow] += xl * xl; blk[kMid] += xm * xm; blk[kPres] += xp * xp; blk[kAir] += xa * xa;
        blkPeak = std::max (blkPeak, std::max (std::abs (l), std::abs (r)));
    }
}

void AutoMasterProcessor::analysePost (const float* L, const float* R, int n)
{
    for (int i = 0; i < n; ++i)
    {
        const double kl = kPostHpf.process (0, kPostShelf.process (0, (double) L[i]));
        const double kr = kPostHpf.process (1, kPostShelf.process (1, (double) R[i]));
        blk[kPost] += kl * kl + kr * kr;
    }
}

void AutoMasterProcessor::analysisCommit (int n)
{
    blkCount += n;
    if (blkCount < (long long) (0.1 * sr)) return;

    // gate absolut ~ -60 dBFS: abaikan bagian hening
    if (blk[kFull] / (double) blkCount > 1e-6)
    {
        for (int k = 0; k < kN; ++k) tot[k] += blk[k];
        totCount += blkCount;
        totPeak = std::max (totPeak, blkPeak);
    }
    for (auto& v : blk) v = 0.0;
    blkPeak = 0.0;
    blkCount = 0;

    const double seconds = (double) totCount / sr;
    analysisProgress.store ((float) juce::jmin (1.0, seconds / 20.0));
    if (seconds >= 20.0) finishAnalysis();
}

void AutoMasterProcessor::finishAnalysis()
{
    if ((double) totCount < sr * 1.0 || tot[kMid] <= 0.0)
    {
        analysisMsg.store (2);
        analysisState.store (0, std::memory_order_release);
        return;
    }
    auto rel = [&] (int a, int b) { return (float) (10.0 * std::log10 ((tot[a] + 1e-12) / (tot[b] + 1e-12))); };
    result.lowRel  = rel (kLow, kMid);
    result.presRel = rel (kPres, kMid);
    result.airRel  = rel (kAir, kMid);
    result.sideRel = rel (kSide, kMidFull);
    const double rmsDb = 10.0 * std::log10 (tot[kFull] / (double) totCount + 1e-12);
    result.crestDb = (float) (20.0 * std::log10 (totPeak + 1e-9) - rmsDb);
    result.lufsPost = (float) (-0.691 + 10.0 * std::log10 (tot[kPost] / (double) totCount + 1e-12));
    analysisProgress.store (1.f);
    analysisState.store (2, std::memory_order_release);
}

void AutoMasterProcessor::setParam (int idx, float v)
{
    if (auto* p = apvts.getParameter (kIds[idx]))
        p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p->convertTo0to1 (v)));
}

// Dipanggil dari thread UI. Aturan di bawah bersifat heuristik: sesuaikan dengan telinga.
void AutoMasterProcessor::applyAnalysisResults()
{
    if (analysisState.load (std::memory_order_acquire) != 2) return;
    const AnalysisResult r = result;

    const float presEx = r.presRel - (-3.0f);   // kelebihan energi 3-5 kHz vs referensi
    const float airEx  = r.airRel  - (-7.0f);   // kelebihan energi 8-16 kHz vs referensi
    const float lowEx  = r.lowRel  - 2.0f;      // kekurangan/kelebihan bass

    setParam (PDeHarsh,  juce::jlimit (0.f, 100.f, (presEx + 1.0f) * 20.0f));
    setParam (PDeAir,    juce::jlimit (0.f, 100.f, (airEx + 1.0f) * 20.0f));
    setParam (PLp,       airEx > 2.0f ? 16000.f : 18000.f);
    setParam (PWarmth,   juce::jlimit (-2.f, 3.f, -lowEx * 0.5f));
    setParam (PWidth,    r.sideRel > -3.f ? 80.f : (r.sideRel > -6.f ? 90.f : (r.sideRel < -18.f ? 115.f : 100.f)));
    setParam (PTransient, r.crestDb < 9.f ? 25.f : 10.f);
    setParam (PSat,      25.f);
    setParam (PGlue,     30.f);

    const float target = prm[PTarget]->load();
    const float newMakeup = prm[PMakeup]->load() + (target - r.lufsPost);
    setParam (PMakeup, juce::jlimit (-12.f, 24.f, newMakeup));

    analysisMsg.store (1);
    analysisState.store (0, std::memory_order_release);
}

//==============================================================================
juce::AudioProcessorEditor* AutoMasterProcessor::createEditor() { return new AutoMasterEditor (*this); }

void AutoMasterProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void AutoMasterProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AutoMasterProcessor(); }
