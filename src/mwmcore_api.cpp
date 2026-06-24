#include "mwmcore/mwmcore.h"

#include "coding/files_container.hpp"

#include "geometry/mercator.hpp"

#include "indexer/classificator_loader.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_processor.hpp"

#include "platform/platform.hpp"

#include "routing/routing_settings.hpp"
#include "routing/vehicle_mask.hpp"

#include "base/assert.hpp"
#include "base/file_name_utils.hpp"
#include "base/src_point.hpp"

#include <algorithm>
#include <cstring>
#include <exception>
#include <mutex>
#include <string>

namespace
{
MwmCoreLogCallback g_mwmCoreLogCallback = nullptr;
void * g_mwmCoreLogUserData = nullptr;
}  // namespace

thread_local std::string g_mwmCoreLastError;

void MwmCoreTrace(std::string const & message)
{
  auto callback = g_mwmCoreLogCallback;
  if (callback != nullptr)
    callback(message.c_str(), g_mwmCoreLogUserData);
}

namespace
{

void ClearLastError()
{
  g_mwmCoreLastError.clear();
}

int32_t Fail(MwmCoreResult result, std::string error)
{
  g_mwmCoreLastError = std::move(error);
  return static_cast<int32_t>(result);
}

bool MwmCoreAssertHandler(base::SrcPoint const & srcPoint, std::string const & msg)
{
  MwmCoreTrace("Native assert " + std::string(srcPoint.FileName()) + ":" + std::to_string(srcPoint.Line()) + " " + msg);
  g_mwmCoreLastError = msg;
  return false;
}

void EnsureAssertHandlerInstalled()
{
  static std::once_flag once;
  std::call_once(once, [] { base::SetAssertFunction(&MwmCoreAssertHandler); });
}

template <typename Fn>
int32_t Guard(Fn && fn)
{
  try
  {
    EnsureAssertHandlerInstalled();
    ClearLastError();
    return fn();
  }
  catch (std::exception const & ex)
  {
    return Fail(MWMCORE_EXCEPTION, ex.what());
  }
  catch (...)
  {
    return Fail(MWMCORE_EXCEPTION, "Unknown native exception");
  }
}

bool IsNullOrEmpty(char const * value)
{
  return value == nullptr || value[0] == '\0';
}

std::string DirectoryOrEmpty(char const * value)
{
  if (IsNullOrEmpty(value))
    return {};
  return base::AddSlashIfNeeded(std::string(value));
}

void CopySectionName(std::string const & name, char (& out)[32])
{
  std::memset(out, 0, sizeof(out));
  auto const count = std::min(name.size(), sizeof(out) - 1);
  std::memcpy(out, name.data(), count);
}

int32_t ToMwmCoreGeomType(feature::GeomType type)
{
  switch (type)
  {
  case feature::GeomType::Point: return MWMCORE_GEOM_POINT;
  case feature::GeomType::Line: return MWMCORE_GEOM_LINE;
  case feature::GeomType::Area: return MWMCORE_GEOM_AREA;
  case feature::GeomType::Undefined: return MWMCORE_GEOM_UNDEFINED;
  }
  return MWMCORE_GEOM_UNDEFINED;
}

routing::VehicleType ToVehicleType(int32_t vehicleType)
{
  switch (vehicleType)
  {
  case MWMCORE_VEHICLE_PEDESTRIAN: return routing::VehicleType::Pedestrian;
  case MWMCORE_VEHICLE_BICYCLE: return routing::VehicleType::Bicycle;
  case MWMCORE_VEHICLE_CAR: return routing::VehicleType::Car;
  case MWMCORE_VEHICLE_TRANSIT: return routing::VehicleType::Transit;
  default: throw std::invalid_argument("Unknown MwmCoreVehicleType");
  }
}
}  // namespace

char const * MWMCORE_CALL mwmcore_version(void)
{
  return "mwmcore-comaps-0.1";
}

char const * MWMCORE_CALL mwmcore_last_error(void)
{
  return g_mwmCoreLastError.c_str();
}

void MWMCORE_CALL mwmcore_set_log_callback(MwmCoreLogCallback callback, void * user_data)
{
  g_mwmCoreLogCallback = callback;
  g_mwmCoreLogUserData = user_data;
  EnsureAssertHandlerInstalled();
}

int32_t MWMCORE_CALL mwmcore_set_paths(char const * resource_dir, char const * writable_dir, char const * settings_dir)
{
  return Guard([&]
  {
    Platform & platform = GetPlatform();

    auto const resourceDir = DirectoryOrEmpty(resource_dir);
    if (!resourceDir.empty())
      platform.SetResourceDir(resourceDir);

    auto const writableDir = DirectoryOrEmpty(writable_dir);
    if (!writableDir.empty())
      platform.SetWritableDirForTests(writableDir);

    auto const settingsDir = DirectoryOrEmpty(settings_dir);
    if (!settingsDir.empty())
      platform.SetSettingsDir(settingsDir);
    else if (!writableDir.empty())
      platform.SetSettingsDir(writableDir);

    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_load_classificator(void)
{
  return Guard([&]
  {
    classificator::Load();
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_get_section_count(char const * mwm_path, size_t * out_count)
{
  return Guard([&]
  {
    if (IsNullOrEmpty(mwm_path) || out_count == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "mwm_path and out_count are required");

    FilesContainerR container(mwm_path);
    size_t count = 0;
    container.ForEachTagInfo([&](FilesContainerBase::TagInfo const &) { ++count; });
    *out_count = count;
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_read_sections(char const * mwm_path, MwmCoreSectionInfo * out_sections, size_t capacity,
                                           size_t * out_written)
{
  return Guard([&]
  {
    if (IsNullOrEmpty(mwm_path) || out_written == nullptr || (capacity != 0 && out_sections == nullptr))
      return Fail(MWMCORE_INVALID_ARGUMENT, "mwm_path, out_sections, and out_written are required");

    FilesContainerR container(mwm_path);
    size_t written = 0;
    container.ForEachTagInfo([&](FilesContainerBase::TagInfo const & info)
    {
      if (written >= capacity)
        return;

      auto & section = out_sections[written++];
      CopySectionName(info.m_tag, section.name);
      section.offset = info.m_offset;
      section.size = info.m_size;
    });

    *out_written = written;
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_has_section(char const * mwm_path, char const * section_name, int32_t * out_has_section)
{
  return Guard([&]
  {
    if (IsNullOrEmpty(mwm_path) || IsNullOrEmpty(section_name) || out_has_section == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "mwm_path, section_name, and out_has_section are required");

    FilesContainerR container(mwm_path);
    *out_has_section = container.IsExist(section_name) ? 1 : 0;
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_count_features(char const * mwm_path, MwmCoreFeatureStats * out_stats)
{
  return Guard([&]
  {
    if (IsNullOrEmpty(mwm_path) || out_stats == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "mwm_path and out_stats are required");

    MwmCoreFeatureStats stats = {};
    feature::ForEachFeature(mwm_path, [&](FeatureType & feature, uint32_t)
    {
      ++stats.total;
      switch (feature.GetGeomType())
      {
      case feature::GeomType::Point: ++stats.points; break;
      case feature::GeomType::Line: ++stats.lines; break;
      case feature::GeomType::Area: ++stats.areas; break;
      case feature::GeomType::Undefined: break;
      }
    });

    *out_stats = stats;
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_for_each_feature(char const * mwm_path, MwmCoreFeatureCallback callback, void * user_data)
{
  return Guard([&]
  {
    if (IsNullOrEmpty(mwm_path) || callback == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "mwm_path and callback are required");

    bool keepGoing = true;
    feature::ForEachFeature(mwm_path, [&](FeatureType & feature, uint32_t index)
    {
      if (!keepGoing)
        return;

      MwmCoreFeature out = {};
      out.index = index;
      out.geom_type = ToMwmCoreGeomType(feature.GetGeomType());

      auto const latLon = mercator::ToLatLon(feature.GetCenter());
      out.latitude = latLon.m_lat;
      out.longitude = latLon.m_lon;

      feature.ForEachType([&](uint32_t type)
      {
        if (out.type_count < std::size(out.types))
          out.types[out.type_count++] = type;
      });

      keepGoing = callback(&out, user_data) != 0;
    });

    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_get_routing_settings(int32_t vehicle_type, MwmCoreRoutingSettings * out_settings)
{
  return Guard([&]
  {
    if (out_settings == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "out_settings is required");

    auto const settings = routing::GetRoutingSettings(ToVehicleType(vehicle_type));
    out_settings->use_direction_for_route_building = settings.m_useDirectionForRouteBuilding ? 1 : 0;
    out_settings->match_route = settings.m_matchRoute ? 1 : 0;
    out_settings->sound_direction = settings.m_soundDirection ? 1 : 0;
    out_settings->matching_threshold_m = settings.m_matchingThresholdM;
    out_settings->show_turn_after_next = settings.m_showTurnAfterNext ? 1 : 0;
    out_settings->min_speed_for_route_rebuild_mps = settings.m_minSpeedForRouteRebuildMpS;
    out_settings->finish_tolerance_m = settings.m_finishToleranceM;
    return static_cast<int32_t>(MWMCORE_OK);
  });
}
