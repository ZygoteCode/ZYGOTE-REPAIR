#pragma once

#include "DSP/Engine/Parameters.h"

namespace zygote::params
{
/** One or two sentences on what a control does (tooltips, manual). Never null; empty for a parameter without text. */
[[nodiscard]] const char* helpFor (repair::Param p) noexcept;
/** What a module is for, one sentence. */
[[nodiscard]] const char* helpFor (repair::ModuleId m) noexcept;
} // namespace zygote::params
