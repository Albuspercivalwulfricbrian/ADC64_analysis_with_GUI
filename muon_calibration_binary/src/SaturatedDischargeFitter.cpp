#include "SaturatedDischargeFitter.h"
#include <cmath>
#include <algorithm>
#include <limits>

SaturatedDischargeFitter::SaturatedDischargeFitter(int gate_beg, int gate_end)
    : DischargeFitter(gate_beg, gate_end),
      fSatLevel(0.0f), fFirstSat(-1), fLastSat(-1), fIsSaturated(false)
{
    fStep = 1; // Step = 1 for full resolution on steep leading edge
}

// bool SaturatedDischargeFitter::DetectSaturation(float noise_tol)
// {
//     fIsSaturated = false;
//     fFirstSat = -1;
//     fLastSat = -1;

//     if (fWfm.empty() || fGateBeg >= fGateEnd)
//         return false;

//     int beg = std::max(0, fGateBeg);
//     int end = std::min((int)fWfm.size() - 1, fGateEnd);

//     float max_val = -std::numeric_limits<float>::max();
//     for (int i = beg; i <= end; ++i)
//     {
//         if (fWfm[i] > max_val)
//             max_val = fWfm[i];
//     }

//     int sat_count = 0;
//     for (int i = beg; i <= end; ++i)
//     {
//         if (max_val - fWfm[i] <= noise_tol)
//         {
//             if (fFirstSat == -1)
//                 fFirstSat = i;
//             fLastSat = i;
//             sat_count++;
//         }
//     }

//     // Continuous plateau of 3 or more samples at maximum indicates ADC saturation
//     if (sat_count >= 3 && (fLastSat - fFirstSat + 1) == sat_count)
//     {
//         fSatLevel = max_val - noise_tol;
//         fIsSaturated = true;
//     }

//     return fIsSaturated;
// }

bool SaturatedDischargeFitter::DetectSaturation(float noise_tol)
{
    fIsSaturated = false;
    fFirstSat = -1;
    fLastSat = -1;

    if (fWfm.empty() || fGateBeg >= fGateEnd)
        return false;

    int beg = std::max(0, fGateBeg);
    int end = std::min((int)fWfm.size() - 1, fGateEnd);

    float max_val = -std::numeric_limits<float>::max();
    for (int i = beg; i <= end; ++i)
    {
        if (fWfm[i] > max_val)
            max_val = fWfm[i];
    }

    int best_len = 0;
    int cur_len = 0;
    int overall_first = -1;
    int overall_last = -1;

    for (int i = beg; i <= end; ++i)
    {
        if (max_val - fWfm[i] <= noise_tol)
        {
            if (overall_first == -1)
                overall_first = i; // Самая первая точка зашкала в окне
            overall_last = i;      // Самая последняя точка зашкала в окне

            cur_len++;
            if (cur_len > best_len)
                best_len = cur_len;
        }
        else
        {
            cur_len = 0;
        }
    }

    if (best_len >= 5)
    {
        fFirstSat = overall_first;
        fLastSat = overall_last;
        fSatLevel = max_val - noise_tol;
        fIsSaturated = true;
    }

    return fIsSaturated;
}

void SaturatedDischargeFitter::CalculateInitialGuesses()
{
    if (!fIsSaturated)
    {
        DischargeFitter::CalculateInitialGuesses();
        return;
    }

    // Use center of specified bounds for tau_c and tau_e
    if (!fFixedTauMode)
    {
        fTauC = 0.5f * (fTauCMin + fTauCMax);
        fTauE = 0.5f * (fTauEMin + fTauEMax);
    }

    // Accurate initial amplitude estimate using saturation exit sample (fLastSat)
    // so that 8 iterations are sufficient without slow ramp-up
    float peak_raw = FindPeakValue(fTauC, fTauE);
    float t_exit = (float)(fLastSat - fSignalBegin);
    float model_at_exit = (peak_raw > 1e-6f) ? (DischargeValueRaw(t_exit, 1.0f, fTauC, fTauE) / peak_raw) : 0.0f;

    if (model_at_exit > 0.05f)
    {
        fAmplitude = fSatLevel / model_at_exit;
    }
    else
    {
        int plat_width = fLastSat - fFirstSat + 1;
        fAmplitude = fSatLevel * (1.0f + 0.02f * plat_width);
    }
}

float SaturatedDischargeFitter::GetFitError(int idx, float y, float model) const
{
    if (fIsSaturated && idx >= fFirstSat && idx <= fLastSat)
    {
        return model - fSatLevel;
    }
    return model - y;
}

float SaturatedDischargeFitter::GetPointWeight(int idx, float y, float model) const
{
    if (fIsSaturated && idx >= fFirstSat && idx <= fLastSat)
    {
        // Drop clipped samples when model is above threshold;
        // apply strong upward penalty if model drops below threshold
        return (model >= fSatLevel) ? 0.0f : 5.0f;
    }

    // Suppress delayed scintillation peaks (y > model) on the decay tail
    if (fIsSaturated && idx > fLastSat && y > model)
    {
        return 0.05f;
    }

    return 1.0f;
}

float SaturatedDischargeFitter::GetHybridIntegral(int gate_beg, int gate_end) const
{
    float integral = 0.0f;
    int end = std::min(gate_end, (int)fWfm.size() - 1);

    for (int i = std::max(0, gate_beg); i <= end; ++i)
    {
        bool is_clipped = fIsSaturated && (i >= fFirstSat && i <= fLastSat);
        integral += is_clipped ? fFitWfm[i] : fWfm[i];
    }

    return integral;
}

float SaturatedDischargeFitter::GetClippedCapIntegral(int gate_beg, int gate_end) const
{
    if (!fIsSaturated)
        return 0.0f;

    float cap_integral = 0.0f;
    int beg = std::max({0, gate_beg, fFirstSat});
    int end = std::min({(int)fWfm.size() - 1, gate_end, fLastSat});

    for (int i = beg; i <= end; ++i)
    {
        float diff = fFitWfm[i] - fWfm[i];
        if (diff > 0.0f)
            cap_integral += diff;
    }

    return cap_integral;
}
