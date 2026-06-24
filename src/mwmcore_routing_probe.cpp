#include "routing/routing_settings.hpp"

#include <exception>
#include <iostream>

int main()
{
  try
  {
    auto const settings = routing::GetRoutingSettings(routing::VehicleType::Car);
    std::cout << "routing car match_threshold_m=" << settings.m_matchingThresholdM
              << " finish_tolerance_m=" << settings.m_finishToleranceM << "\n";
    return 0;
  }
  catch (std::exception const & ex)
  {
    std::cerr << "mwmcore_routing_probe failed: " << ex.what() << "\n";
    return 1;
  }
}
