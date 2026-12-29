#pragma once

#include "DSP/Zyda/Analysis/SpectralFeatures.h"

#include <array>

namespace zygote::dsp
{
/** Telemetry columns written by ZydaProcessor (one row every `decimation` samples) for the
    offline research harness. Values describe analysis channel 0 and output channel 0. */
enum TelemetryColumn : int
{
    kTelLevel = 0, kTelLf, kTelHf, kTelHfRatio, kTelCentroid, kTelSpread, kTelSkewness, kTelKurtosis,
    kTelFlatness, kTelPeakHz, kTelContrast, kTelSRatio, kTelZcr, kTelPeriodicity, kTelOnset, kTelVoice,
    kTelRelHf, kTelSnrHf, kTelRunMs, kTelPreRun,
    kTelPSibilant, kTelPNonSibilant, kTelPVoiced, kTelPPlosive, kTelPBreath, kTelPSilence,
    kTelEventActive, kTelEventPhase, kTelConfidence, kTelEventPeakHz,
    kTelCSib, kTelCFric, kTelCTrans, kTelCHarm, kTelCIntell,
    kTelRequestS, kTelRequestSh, kTelDemandS, kTelDemandSh, kTelDemandStage2, kTelSeverity, kTelGuardCost,
    kTelGrS, kTelGrSh, kTelGrStage2, kTelGrBroadband, kTelCutHzS, kTelCutHzSh, kTelSplitHz,
    kTelInput, kTelOutput,
    kTelAverage8ms,                                  // kNumAveraged columns
    kTelAverage30ms = kTelAverage8ms + kNumAveraged, // kNumAveraged columns
    kTelLevelerGain = kTelAverage30ms + kNumAveraged, // applied, signed (> 0 reduces)
    kTelLevelerLevel, kTelLevelerVoice, kTelWhistleHz, kTelWhistleDepth,
    kTelAlignedP, kTelExpectedDb, kTelExpectedScale, // Neural engine: about the input sample `lookahead - ramp` ago
    kTelNumColumns
};

inline constexpr std::array<const char*, kTelNumColumns> kTelemetryNames {
    "level", "lf", "hf", "hf_ratio", "centroid", "spread", "skewness", "kurtosis",
    "flatness", "peak_hz", "contrast", "s_ratio", "zcr", "periodicity", "onset", "voice",
    "rel_hf", "snr_hf", "run_ms", "pre_run",
    "p_sibilant", "p_nonsibilant", "p_voiced", "p_plosive", "p_breath", "p_silence",
    "event_active", "event_phase", "confidence", "event_peak_hz",
    "c_sib", "c_fric", "c_trans", "c_harm", "c_intell",
    "request_s", "request_sh", "demand_s", "demand_sh", "demand_stage2", "severity", "guard_cost",
    "gr_s", "gr_sh", "gr_stage2", "gr_broadband", "cut_hz_s", "cut_hz_sh", "split_hz",
    "input", "output",
    "hf_ratio_8", "contrast_8", "periodicity_8", "rel_hf_8", "flatness_8", "log_zcr_8",
    "hf_ratio_30", "contrast_30", "periodicity_30", "rel_hf_30", "flatness_30", "log_zcr_30",
    "leveler_gain", "leveler_level", "leveler_voice", "whistle_hz", "whistle_db",
    "p_aligned", "expected_db", "expected_scale"
};

} // namespace zygote::dsp
