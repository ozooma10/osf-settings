#pragma once

#include <cstdint>

namespace OSFSettings
{
    // Returns the HRESULT of handing the Nexus URL to the desktop shell, or S_FALSE when
    // that failed and launching the URL directly from this process opened it instead.
    std::int32_t OpenModPage(std::uint32_t nexusModId);
}
