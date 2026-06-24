#include "platform/localization.hpp"

#include <ctime>

namespace platform
{
std::string GetLocalizedTypeName(std::string const & type)
{
  return type;
}

std::string GetLocalizedBrandName(std::string const & brand)
{
  return brand;
}

std::string GetLocalizedString(std::string const & key)
{
  return key;
}

std::string GetCurrencySymbol(std::string const & currencyCode)
{
  return currencyCode;
}

std::string GetLocalizedMyPositionBookmarkName()
{
  std::time_t t = std::time(nullptr);
  char buffer[100] = {};
  (void)std::strftime(buffer, sizeof(buffer), "%c", std::localtime(&t));
  return buffer;
}

LocalizedUnits const & GetLocalizedDistanceUnits()
{
  static LocalizedUnits const units = {"m", "km"};
  return units;
}

LocalizedUnits const & GetLocalizedAltitudeUnits()
{
  static LocalizedUnits const units = {"m", "km"};
  return units;
}

std::string const & GetLocalizedSpeedUnits(measurement_utils::Units units)
{
  static std::string const metric = "kilometers_per_hour";
  static std::string const imperial = "miles_per_hour";
  return units == measurement_utils::Units::Imperial ? imperial : metric;
}

std::string const & GetLocalizedSpeedUnits()
{
  return GetLocalizedSpeedUnits(measurement_utils::GetMeasurementUnits());
}
}  // namespace platform
