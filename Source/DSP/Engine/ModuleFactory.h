#pragma once

#include "DSP/Modules/Module.h"

#include <memory>

namespace zygote::repair
{
/** Time-domain implementation of a module (null when it only works on spectra). */
[[nodiscard]] std::unique_ptr<TimeModule> createTimeModule (ModuleId m);
/** Spectral implementation of a module (null when it only works on the time signal). */
[[nodiscard]] std::unique_ptr<SpectralModule> createSpectralModule (ModuleId m);
/** True when the module works on spectra with these parameters. */
[[nodiscard]] bool usesSpectrum (ModuleId m, const ParamSet& p) noexcept;
/** True when the settings ask for the network of the module (it may be missing: then the module works without). */
[[nodiscard]] bool usesNetwork (ModuleId m, const ParamSet& p) noexcept;
} // namespace zygote::repair
