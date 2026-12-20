#include <cassert>
#include <cstring>
#include <type_traits>
#include "ce_config.hpp"
#include "gps_input_source.hpp"

#if defined(AAC_BUILD_PROFILE_PRODUCTION)
static_assert(std::is_same<gps_input::Selected, gps_input::RealSource>::value,
              "Production must select only the real receiver source");
static_assert(ce_config::build_profile == ce_config::BuildProfile::production,
              "Production profile metadata must match build macro");
static_assert(ce_config::civil_timezone == presentation::DisplayZone::eastern,
              "Production civil timezone must be U.S. Eastern");
static_assert(ce_config::dst_rule == ce_config::DstRule::contemporary_us,
              "Production must use automatic contemporary U.S. DST");
#else
static_assert(std::is_same<gps_input::Selected, gps_input::SimulatedSource>::value,
              "Development must select the simulated receiver source");
static_assert(ce_config::build_profile == ce_config::BuildProfile::development,
              "Development profile metadata must match build macro");
static_assert(ce_config::production_settings.civil_timezone ==
                  presentation::DisplayZone::eastern,
              "Shared production settings must specify U.S. Eastern");
static_assert(ce_config::civil_timezone == presentation::DisplayZone::utc,
              "Development profile must preserve its UTC default");
#endif

int main() {
#if defined(AAC_BUILD_PROFILE_PRODUCTION)
    assert(std::strcmp(gps_input::Selected::diagnosticLine(), "GPS_SOURCE=REAL\r\n") == 0);
#else
    assert(std::strcmp(gps_input::Selected::diagnosticLine(),
                       "GPS_SOURCE=SIMULATED\r\n") == 0);
#endif
}
