#ifndef SATURATEDDISCHARGEFITTER_H
#define SATURATEDDISCHARGEFITTER_H

#include "DischargeFitter.h"

class SaturatedDischargeFitter : public DischargeFitter
{
private:
    float fSatLevel;
    int fFirstSat;
    int fLastSat;
    bool fIsSaturated;

protected:
    void CalculateInitialGuesses() override;
    float GetPointWeight(int idx, float y, float model) const override;
    float GetFitError(int idx, float y, float model) const override;

public:
    SaturatedDischargeFitter(int gate_beg, int gate_end);
    ~SaturatedDischargeFitter() override = default;

    bool DetectSaturation(float noise_tol = 2.0f);

    bool IsSaturated() const { return fIsSaturated; }
    float GetSaturationLevel() const { return fSatLevel; }
    int GetFirstSatSample() const { return fFirstSat; }
    int GetLastSatSample() const { return fLastSat; }

    float GetHybridIntegral(int gate_beg, int gate_end) const;
    float GetClippedCapIntegral(int gate_beg, int gate_end) const;
};

#endif // SATURATEDDISCHARGEFITTER_H
