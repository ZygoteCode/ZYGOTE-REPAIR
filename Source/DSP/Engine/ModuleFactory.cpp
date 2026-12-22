#include "DSP/Engine/ModuleFactory.h"

#include "DSP/Modules/DeClick.h"
#include "DSP/Modules/DeHum.h"
#include "DSP/Modules/DeNoise.h"

namespace zygote::repair
{
std::unique_ptr<TimeModule> createTimeModule (ModuleId m)
{
    switch (m)
    {
        case ModuleId::DeClick: return std::make_unique<DeClick>();
        case ModuleId::DeCrackle: return std::make_unique<DeCrackle>();
        case ModuleId::DeHum: return std::make_unique<DeHum>();
        default: return nullptr;
    }
}

std::unique_ptr<SpectralModule> createSpectralModule (ModuleId m)
{
    switch (m)
    {
        case ModuleId::DeNoise: return std::make_unique<DeNoise>();
        default: return nullptr;
    }
}

bool usesSpectrum (ModuleId m, const ParamSet& p) noexcept
{
    switch (m)
    {
        case ModuleId::DeWind:
        case ModuleId::DeBleed:
        case ModuleId::DeNoise:
        case ModuleId::DeReverb: return true;
        case ModuleId::DeEss: return p.choice (Param::EssMode) >= 2;
        default: return false;
    }
}
} // namespace zygote::repair
