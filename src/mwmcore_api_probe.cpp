#include "mwmcore/mwmcore.h"

#include <iostream>

int main(int argc, char ** argv)
{
  if (argc != 3)
  {
    std::cerr << "Usage: mwmcore_api_probe <resource-dir> <path-to-mwm>\n";
    return 2;
  }

  auto check = [](int32_t result, char const * call)
  {
    if (result == MWMCORE_OK)
      return true;

    std::cerr << call << " failed: " << mwmcore_last_error() << "\n";
    return false;
  };

  if (!check(mwmcore_set_paths(argv[1], nullptr, nullptr), "mwmcore_set_paths"))
    return 1;
  if (!check(mwmcore_load_classificator(), "mwmcore_load_classificator"))
    return 1;

  size_t sectionCount = 0;
  if (!check(mwmcore_get_section_count(argv[2], &sectionCount), "mwmcore_get_section_count"))
    return 1;

  int32_t hasRouting = 0;
  if (!check(mwmcore_has_section(argv[2], "routing", &hasRouting), "mwmcore_has_section"))
    return 1;

  MwmCoreFeatureStats stats = {};
  if (!check(mwmcore_count_features(argv[2], &stats), "mwmcore_count_features"))
    return 1;

  MwmCoreRoutingSettings car = {};
  if (!check(mwmcore_get_routing_settings(MWMCORE_VEHICLE_CAR, &car), "mwmcore_get_routing_settings"))
    return 1;

  uint32_t callbackCount = 0;
  auto callback = [](MwmCoreFeature const * feature, void * userData) -> int32_t
  {
    auto * count = static_cast<uint32_t *>(userData);
    if (*count == 0)
      std::cout << "first_feature index=" << feature->index << " geom=" << feature->geom_type
                << " lat=" << feature->latitude << " lon=" << feature->longitude
                << " type_count=" << feature->type_count << "\n";

    ++(*count);
    return *count < 4 ? 1 : 0;
  };

  if (!check(mwmcore_for_each_feature(argv[2], callback, &callbackCount), "mwmcore_for_each_feature"))
    return 1;

  std::cout << "version=" << mwmcore_version() << "\n";
  std::cout << "sections=" << sectionCount << " has_routing=" << hasRouting << "\n";
  std::cout << "features=" << stats.total << " points=" << stats.points << " lines=" << stats.lines
            << " areas=" << stats.areas << "\n";
  std::cout << "car_finish_tolerance_m=" << car.finish_tolerance_m << "\n";
  std::cout << "callback_count=" << callbackCount << "\n";
  return 0;
}
