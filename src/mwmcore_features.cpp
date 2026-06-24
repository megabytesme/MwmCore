#include "indexer/feature.hpp"
#include "indexer/feature_processor.hpp"
#include "indexer/classificator_loader.hpp"

#include "geometry/mercator.hpp"

#include <cstdint>
#include <exception>
#include <iostream>
#include <string>

namespace
{
char const * GeomName(feature::GeomType type)
{
  switch (type)
  {
  case feature::GeomType::Undefined: return "undefined";
  case feature::GeomType::Point: return "point";
  case feature::GeomType::Line: return "line";
  case feature::GeomType::Area: return "area";
  }
  return "unknown";
}
}  // namespace

int main(int argc, char ** argv)
{
  if (argc != 2)
  {
    std::cerr << "Usage: mwmcore_features <path-to-mwm>\n";
    return 2;
  }

  try
  {
    classificator::Load();

    uint64_t total = 0;
    uint64_t points = 0;
    uint64_t lines = 0;
    uint64_t areas = 0;

    feature::ForEachFeature(argv[1], [&](FeatureType & feature, uint32_t index)
    {
      ++total;
      switch (feature.GetGeomType())
      {
      case feature::GeomType::Point: ++points; break;
      case feature::GeomType::Line: ++lines; break;
      case feature::GeomType::Area: ++areas; break;
      case feature::GeomType::Undefined: break;
      }

      if (total <= 16)
      {
        auto const center = feature.GetCenter();
        auto const latLon = mercator::ToLatLon(center);
        std::cout << "#" << total << " index=" << index << " geom=" << GeomName(feature.GetGeomType())
                  << " lat=" << latLon.m_lat << " lon=" << latLon.m_lon;

        bool firstType = true;
        feature.ForEachType([&](uint32_t type)
        {
          std::cout << (firstType ? " types=" : ",") << type;
          firstType = false;
        });
        std::cout << "\n";
      }
    });

    std::cout << "total=" << total << " points=" << points << " lines=" << lines << " areas=" << areas << "\n";
    return 0;
  }
  catch (std::exception const & ex)
  {
    std::cerr << "mwmcore_features failed: " << ex.what() << "\n";
    return 1;
  }
}
