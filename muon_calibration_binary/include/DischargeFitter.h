#ifndef DISCHARGEFITTER_H
#define DISCHARGEFITTER_H

#include <vector>
#include <map>
#include <utility>
#include <algorithm>

class DischargeFitter
{
protected:
    int fGateBeg;
    int fGateEnd;
    int fSignalBegin;
    int fStep;

    float fTauCMin;
    float fTauCMax;
    float fTauEMin;
    float fTauEMax;

    float fAmplitude;
    float fTauC;
    float fTauE;
    float fChi2;
    float fR2;
    float best_one_minus_r2;
    float fZeroLevel;
    std::vector<float> fWfm;
    std::vector<float> fFitWfm;

    // Fixed tau mode
    bool fFixedTauMode;
    bool fDebugMode;

    // Simple cache for FindPeakValue (much faster than map)
    static const int CACHE_SIZE = 64;
    float fTauCCache[CACHE_SIZE];
    float fTauECache[CACHE_SIZE];
    float fPeakCache[CACHE_SIZE];
    int fCacheIndex;

    float DischargeValueRaw(float t, float A_prefactor, float tau_c, float tau_e);
    float FindPeakValue(float tau_c, float tau_e);

    virtual void CalculateInitialGuesses();
    virtual float GetPointWeight(int idx, float y, float model) const { return 1.0f; }
    virtual float GetFitError(int idx, float y, float model) const { return model - y; }

    float DischargeValueDerivativeA(float t, float A, float tau_c, float tau_e);
    float DischargeValueDerivativeTauC(float t, float A, float tau_c, float tau_e);
    float DischargeValueDerivativeTauE(float t, float A, float tau_c, float tau_e);

    float GoToLevel(float Level, int &point, int iterator, int iLastPoint);
    float LevelBy2Points(float X1, float Y1, float X2, float Y2, float Y0);

public:
    DischargeFitter(int gate_beg, int gate_end);
    virtual ~DischargeFitter() = default;

    void SetWaveform(const std::vector<float> &wfm, float zero_level);
    void SetTauBounds(float tau_c_min, float tau_c_max,
                      float tau_e_min, float tau_e_max);
    void SetSignalBegin(int signal_begin) { fSignalBegin = signal_begin; }
    void SetStep(int step) { fStep = std::max(1, step); }

    // Fixed tau mode methods
    void SetDebugMode(bool debug = false) { fDebugMode = debug; }
    void SetFixedTauMode(bool fixed = true) { fFixedTauMode = fixed; }
    void SetFixedTauValues(float tau_c, float tau_e);

    float DischargeValue(float t, float A_peak, float tau_c, float tau_e);

    void Fit(int max_iterations = 8);

    float GetFitValue(int sample);
    float GetFitValue(float x);
    float GetIntegral(int gate_beg, int gate_end);

    float GetAmplitude() const { return fAmplitude; }
    float GetExactAmplitude();
    float GetTauC() const { return fTauC; }
    float GetTauE() const { return fTauE; }
    float GetChiSquare() const { return fChi2; }
    float GetRSquare() const { return fR2; }

    bool IsFixedTauMode() const { return fFixedTauMode; }

    int CalcSignalBeginStraight();
};

#endif // DISCHARGEFITTER_H
