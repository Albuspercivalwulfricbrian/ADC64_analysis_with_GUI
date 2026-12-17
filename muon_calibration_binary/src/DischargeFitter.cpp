#include "DischargeFitter.h"
#include <cmath>
#include <algorithm>
#include <iostream>
#include <limits>

DischargeFitter::DischargeFitter(int gate_beg, int gate_end)
    : fGateBeg(gate_beg), fGateEnd(gate_end), fSignalBegin(0), fStep(2),
      fTauCMin(0.5f), fTauCMax(50.0f),
      fTauEMin(5.0f), fTauEMax(500.0f),
      fAmplitude(0.0f), fTauC(5.0f), fTauE(50.0f),
      fChi2(999.0f), fR2(0.0f),
      best_one_minus_r2(999.0f),
      fZeroLevel(0.0f),
      fFixedTauMode(false),
      fDebugMode(false),
      fCacheIndex(0)
{
    for (int i = 0; i < CACHE_SIZE; i++)
    {
        fTauCCache[i] = -1.0f;
        fTauECache[i] = -1.0f;
        fPeakCache[i] = -1.0f;
    }
}

void DischargeFitter::SetWaveform(const std::vector<float> &wfm, float zero_level)
{
    fWfm = wfm;
    fZeroLevel = zero_level;
    fFitWfm.resize(wfm.size(), 0.0f);
}

void DischargeFitter::SetTauBounds(float tau_c_min, float tau_c_max,
                                   float tau_e_min, float tau_e_max)
{
    fTauCMin = tau_c_min;
    fTauCMax = tau_c_max;
    fTauEMin = tau_e_min;
    fTauEMax = tau_e_max;
}

void DischargeFitter::SetFixedTauValues(float tau_c, float tau_e)
{
    fTauC = tau_c;
    fTauE = tau_e;
    fFixedTauMode = true;
}

float DischargeFitter::DischargeValueRaw(float t, float A_prefactor, float tau_c, float tau_e)
{
    if (t < 0)
        return 0.0f;
    return A_prefactor * (1.0f - (1.0f + t / tau_c) * exp(-t / tau_c)) * exp(-t / tau_e);
}

float DischargeFitter::FindPeakValue(float tau_c, float tau_e)
{
    for (int i = 0; i < CACHE_SIZE; i++)
    {
        if (fabs(fTauCCache[i] - tau_c) < 0.001f &&
            fabs(fTauECache[i] - tau_e) < 0.001f)
        {
            return fPeakCache[i];
        }
    }

    float ratio = tau_c / (tau_c + tau_e + 1e-6f);
    float peak_approx = ratio * exp(-ratio);

    float t_peak = tau_c * (1.0f + tau_c / (tau_e + 1e-6f));
    float max_val = peak_approx;

    for (int k = 0; k < 5; k++)
    {
        float t = t_peak * (0.8f + 0.1f * k);
        if (t < 0)
            continue;
        float exp_tc = exp(-t / tau_c);
        float exp_te = exp(-t / tau_e);
        float val = (1.0f - (1.0f + t / tau_c) * exp_tc) * exp_te;
        if (val > max_val)
            max_val = val;
    }

    float rounded_tau_c = roundf(tau_c * 100.0f) / 100.0f;
    float rounded_tau_e = roundf(tau_e * 100.0f) / 100.0f;

    fTauCCache[fCacheIndex] = rounded_tau_c;
    fTauECache[fCacheIndex] = rounded_tau_e;
    fPeakCache[fCacheIndex] = max_val;

    fCacheIndex = (fCacheIndex + 1) % CACHE_SIZE;

    return max_val;
}

float DischargeFitter::DischargeValue(float t, float A_peak, float tau_c, float tau_e)
{
    if (t < 0)
        return 0.0f;
    float raw_value = DischargeValueRaw(t, 1.0f, tau_c, tau_e);
    float peak_raw = FindPeakValue(tau_c, tau_e);
    return (peak_raw > 1e-6f) ? A_peak * (raw_value / peak_raw) : 0.0f;
}

void DischargeFitter::CalculateInitialGuesses()
{
    if (fWfm.empty() || fSignalBegin >= fGateEnd)
        return;

    float data_peak = 0.0f;
    int peak_idx = fSignalBegin;
    for (int i = fSignalBegin; i <= fGateEnd && i < (int)fWfm.size(); i++)
    {
        if (fWfm[i] > data_peak)
        {
            data_peak = fWfm[i];
            peak_idx = i;
        }
    }

    fAmplitude = data_peak;

    if (fFixedTauMode)
        return;

    // tau_e guess
    float decay_target = data_peak * 0.368f;
    fTauE = fTauEMax;
    for (int i = peak_idx + 1; i <= fGateEnd && i < (int)fWfm.size(); i++)
    {
        if (fWfm[i] <= decay_target)
        {
            float t_1e = (float)(i - 1 - peak_idx) + (decay_target - fWfm[i - 1]) / (fWfm[i] - fWfm[i - 1]);
            fTauE = t_1e * 0.7f;
            break;
        }
    }
    fTauE = std::clamp(fTauE, fTauEMin, fTauEMax);

    // tau_c guess
    float t20 = -1.0f, t80 = -1.0f;
    for (int i = fSignalBegin; i < peak_idx; i++)
    {
        if (fWfm[i] >= 0.2f * data_peak && t20 < 0)
            t20 = (float)(i - fSignalBegin);
        if (fWfm[i] >= 0.8f * data_peak && t80 < 0)
            t80 = (float)(i - fSignalBegin);
    }
    if (t20 > 0 && t80 > t20)
    {
        fTauC = (t80 - t20) / 2.2f;
    }
    else
    {
        fTauC = 15.0f;
    }
    fTauC = std::clamp(fTauC, fTauCMin, fTauCMax);
}

float DischargeFitter::DischargeValueDerivativeA(float t, float A, float tau_c, float tau_e)
{
    if (t < 0)
        return 0.0f;
    float raw_value = DischargeValueRaw(t, 1.0f, tau_c, tau_e);
    float peak_raw = FindPeakValue(tau_c, tau_e);
    return (peak_raw > 1e-6f) ? (raw_value / peak_raw) : 0.0f;
}

float DischargeFitter::DischargeValueDerivativeTauC(float t, float A, float tau_c, float tau_e)
{
    if (t < 0 || tau_c <= 0)
        return 0.0f;

    float eps = 0.001f * tau_c;
    float f_plus = DischargeValue(t, A, tau_c + eps, tau_e);
    float f_minus = DischargeValue(t, A, tau_c - eps, tau_e);
    return (f_plus - f_minus) / (2.0f * eps);
}

float DischargeFitter::DischargeValueDerivativeTauE(float t, float A, float tau_c, float tau_e)
{
    if (t < 0 || tau_e <= 0)
        return 0.0f;

    float eps = 0.001f * tau_e;
    float f_plus = DischargeValue(t, A, tau_c, tau_e + eps);
    float f_minus = DischargeValue(t, A, tau_c, tau_e - eps);
    return (f_plus - f_minus) / (2.0f * eps);
}

void DischargeFitter::Fit(int max_iterations)
{
    if (fWfm.empty() || fSignalBegin >= fGateEnd)
        return;

    CalculateInitialGuesses();

    float A = fAmplitude;
    float tau_c = fTauC;
    float tau_e = fTauE;

    if (fDebugMode)
        printf("Initial guesses: A=%.2f, tc=%.2f, te=%.2f, fixed=%d, step=%d\n",
               A, tau_c, tau_e, fFixedTauMode, fStep);

    float best_chi2 = std::numeric_limits<float>::max();
    float best_A = A;
    float best_tau_c = tau_c;
    float best_tau_e = tau_e;
    best_one_minus_r2 = 999.0f;

    int end_idx = std::min(fGateEnd, (int)fWfm.size() - 1);
    int n_points = 0;
    for (int i = fSignalBegin; i <= end_idx; i += fStep)
        n_points++;

    if (n_points < 4)
    {
        if (fDebugMode)
            printf("Warning: Not enough fit points (%d)\n", n_points);
        return;
    }

    float dof = std::max(1.0f, (float)n_points - (fFixedTauMode ? 1.0f : 3.0f));

    for (int iter = 0; iter < max_iterations; iter++)
    {
        float chi2 = 0.0f;
        float grad_A = 0.0f;
        float grad_tau_c = 0.0f;
        float grad_tau_e = 0.0f;
        float sum_weights = 0.0f;

        float current_peak = FindPeakValue(tau_c, tau_e);
        if (current_peak <= 0)
        {
            if (fDebugMode)
                printf("Warning: current_peak = %f\n", current_peak);
            break;
        }

        for (int i = fSignalBegin; i <= end_idx; i += fStep)
        {
            float t = (float)(i - fSignalBegin);
            float y = fWfm[i];

            float raw_val = DischargeValueRaw(t, 1.0f, tau_c, tau_e);
            float model = A * (raw_val / current_peak);

            float w = GetPointWeight(i, y, model);
            if (w <= 0.0f)
                continue;

            float error = GetFitError(i, y, model);
            chi2 += w * error * error;
            sum_weights += w;

            float dA = raw_val / current_peak;
            grad_A += 2.0f * w * error * dA;

            if (!fFixedTauMode)
            {
                grad_tau_c += 2.0f * w * error * DischargeValueDerivativeTauC(t, A, tau_c, tau_e);
                grad_tau_e += 2.0f * w * error * DischargeValueDerivativeTauE(t, A, tau_c, tau_e);
            }
        }

        if (sum_weights <= 1e-6f)
            break;

        float ss_res = chi2;
        chi2 /= sum_weights;
        grad_A /= sum_weights;

        if (!fFixedTauMode)
        {
            grad_tau_c /= sum_weights;
            grad_tau_e /= sum_weights;
        }

        // Calculate weighted R2 and 1-R2
        float ss_tot = 0.0f;
        float mean_y = 0.0f;

        for (int i = fSignalBegin; i <= end_idx; i += fStep)
        {
            float t = (float)(i - fSignalBegin);
            float model = A * (DischargeValueRaw(t, 1.0f, tau_c, tau_e) / current_peak);
            float w = GetPointWeight(i, fWfm[i], model);
            if (w > 0.0f)
                mean_y += w * fWfm[i];
        }
        mean_y /= sum_weights;

        for (int i = fSignalBegin; i <= end_idx; i += fStep)
        {
            float t = (float)(i - fSignalBegin);
            float model = A * (DischargeValueRaw(t, 1.0f, tau_c, tau_e) / current_peak);
            float w = GetPointWeight(i, fWfm[i], model);
            if (w > 0.0f)
                ss_tot += w * (fWfm[i] - mean_y) * (fWfm[i] - mean_y);
        }

        float r2 = (ss_tot > 1e-10f) ? 1.0f - ss_res / ss_tot : 0.0f;
        float one_minus_r2 = 1.0f - r2;

        if (fDebugMode)
            printf("Iter %d: A=%.2f, tc=%.2f, te=%.2f, chi2=%.2f, 1-R2=%.4f\n",
                   iter, A, tau_c, tau_e, chi2, one_minus_r2);

        if (one_minus_r2 < best_one_minus_r2)
        {
            best_one_minus_r2 = one_minus_r2;
            best_chi2 = chi2;
            best_A = A;
            best_tau_c = tau_c;
            best_tau_e = tau_e;
        }

        if (iter > 5 &&
            (fabs(one_minus_r2 - best_one_minus_r2) < 0.02f * best_one_minus_r2 || one_minus_r2 < 0.07f))
            break;

        float step_scale = 1.0f;
        if (one_minus_r2 < 0.4f)
            step_scale = 0.6f;
        if (one_minus_r2 < 0.3f)
            step_scale = 0.4f;
        if (one_minus_r2 < 0.15f)
            step_scale = 0.2f;

        // Update amplitude
        float grad_norm = sqrt(grad_A * grad_A + 1e-10f);
        A -= 0.1f * A * step_scale * (grad_A / grad_norm);

        if (!fFixedTauMode)
        {
            float step_size_tc = 0.2f * (fTauCMax - fTauCMin) * step_scale;
            float step_size_te = 0.2f * (fTauEMax - fTauEMin) * step_scale;

            tau_c -= step_size_tc * (grad_tau_c / sqrt(grad_tau_c * grad_tau_c + 1e-10f));
            tau_e -= step_size_te * (grad_tau_e / sqrt(grad_tau_e * grad_tau_e + 1e-10f));

            tau_c = std::clamp(tau_c, fTauCMin, fTauCMax);
            tau_e = std::clamp(tau_e, fTauEMin, fTauEMax);
        }

        if (A < 0.0f)
            A = 0.0f;
    }

    fAmplitude = best_A;
    fTauC = best_tau_c;
    fTauE = best_tau_e;
    fChi2 = best_chi2;
    fR2 = 1.0f - best_one_minus_r2;

    if (fDebugMode)
        printf("Fit done: A=%.2f, tc=%.2f, te=%.2f, chi2=%.2f, R2=%.4f\n\n",
               fAmplitude, fTauC, fTauE, fChi2, fR2);

    // Precompute fit waveform
    float final_peak = FindPeakValue(fTauC, fTauE);
    for (int i = 0; i < (int)fFitWfm.size(); i++)
    {
        if (i >= fSignalBegin && final_peak > 1e-6f)
        {
            float t = (float)(i - fSignalBegin);
            float raw_val = DischargeValueRaw(t, 1.0f, fTauC, fTauE);
            fFitWfm[i] = fAmplitude * (raw_val / final_peak);
        }
        else
        {
            fFitWfm[i] = 0.0f;
        }
    }

    // Calculate final statistics
    float ss_res = 0.0f, ss_tot_final = 0.0f, mean_final = 0.0f;
    float final_weights = 0.0f;
    for (int i = fSignalBegin; i <= end_idx; i++)
    {
        float w = GetPointWeight(i, fWfm[i], fFitWfm[i]);
        if (w > 0.0f)
        {
            mean_final += w * fWfm[i];
            final_weights += w;
        }
    }
    if (final_weights > 1e-6f)
        mean_final /= final_weights;

    for (int i = fSignalBegin; i <= end_idx; i++)
    {
        float w = GetPointWeight(i, fWfm[i], fFitWfm[i]);
        if (w > 0.0f)
        {
            float error = GetFitError(i, fWfm[i], fFitWfm[i]);
            ss_res += w * error * error;
            ss_tot_final += w * (fWfm[i] - mean_final) * (fWfm[i] - mean_final);
        }
    }

    fChi2 = ss_res / dof;
    fR2 = (ss_tot_final > 1e-10f) ? 1.0f - ss_res / ss_tot_final : 999.0f;
}

float DischargeFitter::GetFitValue(int sample)
{
    return (sample >= 0 && sample < (int)fFitWfm.size()) ? fFitWfm[sample] : 0.0f;
}

float DischargeFitter::GetFitValue(float x)
{
    int sample = (int)(x + 0.5f);
    return GetFitValue(sample);
}

float DischargeFitter::GetIntegral(int gate_beg, int gate_end)
{
    float t1 = std::max(0.0f, (float)(gate_beg - fSignalBegin));
    float t2 = std::max(0.0f, (float)(gate_end - fSignalBegin));
    if (t2 <= t1)
        return 0.0f;

    float peak_raw = FindPeakValue(fTauC, fTauE);
    if (peak_raw <= 1e-6f)
        return 0.0f;

    float norm_amp = fAmplitude / peak_raw;
    float sum_inv = 1.0f / fTauC + 1.0f / fTauE;
    float term1 = norm_amp * fTauE * (exp(-t1 / fTauE) - exp(-t2 / fTauE));
    float term2 = -norm_amp / sum_inv * ((1.0f + t2 / fTauC) * exp(-t2 * sum_inv) - (1.0f + t1 / fTauC) * exp(-t1 * sum_inv));

    return term1 + term2;
}

float DischargeFitter::GetExactAmplitude()
{
    if (fTauC <= 0.0f || fTauE <= 0.0f)
        return fAmplitude;

    float g_norm = FindPeakValue(fTauC, fTauE);
    if (g_norm <= 1e-6f)
        return fAmplitude;

    // 1. Находим точное время максимума t_max (метод Ньютона для производной g'(t) = 0)
    float t = 2.0f * fTauC;
    if (std::abs(fTauC - fTauE) >= 1e-4f)
    {
        for (int iter = 0; iter < 8; ++iter)
        {
            float exp_c = std::exp(-t / fTauC);
            float exp_e = std::exp(-t / fTauE);
            float gp = (t / (fTauC * fTauC)) * exp_c - (1.0f / fTauE) * exp_e;
            float gpp = ((1.0f - t / fTauC) / (fTauC * fTauC)) * exp_c + (1.0f / (fTauE * fTauE)) * exp_e;
            if (std::abs(gpp) < 1e-12f)
                break;
            t -= gp / gpp;
            if (t < 0.0f)
                t = 0.1f;
        }
    }

    // 2. Вычисляем значение ненормированной функции в точке точного максимума t_max
    float g_exact_peak = (1.0f - (1.0f + t / fTauC) * std::exp(-t / fTauC)) * std::exp(-t / fTauE);

    // 3. Пересчитываем истинную амплитуду кривой
    return fAmplitude * (g_exact_peak / g_norm);
}

float DischargeFitter::GoToLevel(float Level, int &point, int iterator, int iLastPoint)
{
    while ((point > 0) && (point < iLastPoint))
    {
        if ((Level - fWfm.at(point)) * (Level - fWfm.at(point + iterator)) <= 0)
        {
            return LevelBy2Points((float)point, fWfm[point],
                                  (float)(point + iterator), fWfm[point + iterator], Level);
        }
        point += iterator;
    }
    point = -1;
    return 0.0f;
}

float DischargeFitter::LevelBy2Points(float X1, float Y1, float X2, float Y2, float Y0)
{
    return (Y1 == Y2) ? X1 : (X1 * Y0 - X1 * Y2 - X2 * Y0 + X2 * Y1) / (Y1 - Y2);
}

int DischargeFitter::CalcSignalBeginStraight()
{
    if (fWfm.empty() || fGateBeg >= fGateEnd)
        return fGateBeg;

    int end_idx = std::min(fGateEnd, (int)fWfm.size());
    auto max_iter = std::max_element(fWfm.begin() + fGateBeg, fWfm.begin() + end_idx);
    float amplitude = *max_iter - fZeroLevel;
    int timeMax = (int)std::distance(fWfm.begin(), max_iter);
    if (amplitude <= 0)
        return fGateBeg;

    int point = timeMax;
    float front_time_beg_03 = GoToLevel(fZeroLevel + amplitude * 0.3f, point, -1, (int)fWfm.size() - 1);
    point = timeMax;
    float front_time_end = GoToLevel(fZeroLevel + amplitude * 0.6f, point, -1, (int)fWfm.size() - 1);

    int signal_begin = (int)std::ceil((2.0f * front_time_beg_03 - front_time_end));
    return std::max(fGateBeg, std::min(signal_begin, timeMax - 2));
}
