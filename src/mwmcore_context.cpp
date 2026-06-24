#include "mwmcore/mwmcore.h"

#include "base/file_name_utils.hpp"

#include "coding/reader.hpp"

#include "geometry/mercator.hpp"
#include "geometry/tree4d.hpp"

#include "indexer/categories_holder.hpp"
#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/scales.hpp"

#include "map/everywhere_search_params.hpp"
#include "map/search_api.hpp"
#include "map/viewport_search_params.hpp"

#include "platform/country_file.hpp"
#include "platform/local_country_file.hpp"
#include "platform/location.hpp"
#include "platform/platform.hpp"

#include "routing/checkpoints.hpp"
#include "routing/index_router.hpp"
#include "routing/route.hpp"
#include "routing/router_delegate.hpp"
#include "routing/routing_callbacks.hpp"
#include "routing_common/num_mwm_id.hpp"

#include "search/mode.hpp"
#include "search/result.hpp"

#include "storage/country_decl.hpp"
#include "storage/country_info_getter.hpp"
#include "storage/http_map_files_downloader.hpp"
#include "storage/storage.hpp"

#include "traffic/traffic_cache.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <cstring>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

extern thread_local std::string g_mwmCoreLastError;
extern void MwmCoreTrace(std::string const & message);

namespace
{
struct SearchRequestState
{
  std::mutex m_mutex;
  std::condition_variable m_cv;
  bool m_done = false;
  bool m_cancelled = false;
  bool m_abandoned = false;
  std::vector<MwmCoreSearchResult> m_results;
};

void ClearLastError()
{
  g_mwmCoreLastError.clear();
}

int32_t Fail(MwmCoreResult result, std::string error)
{
  g_mwmCoreLastError = std::move(error);
  return static_cast<int32_t>(result);
}

template <typename Fn>
int32_t Guard(Fn && fn)
{
  try
  {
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

template <size_t N>
void CopyString(std::string_view value, char (& out)[N])
{
  static_assert(N > 0);
  std::memset(out, 0, N);
  auto const count = std::min(value.size(), N - 1);
  std::memcpy(out, value.data(), count);
}

MwmCorePoint ToPoint(m2::PointD const & point)
{
  auto const latLon = mercator::ToLatLon(point);
  return {latLon.m_lat, latLon.m_lon, point.x, point.y};
}

m2::PointD ToMercator(MwmCoreLatLon const & point)
{
  return mercator::FromLatLon(point.latitude, point.longitude);
}

MwmCoreLatLonRect ToLatLonRect(m2::RectD const & rect)
{
  MwmCoreLatLonRect out = {};
  out.min_latitude = mercator::YToLat(rect.minY());
  out.min_longitude = mercator::XToLon(rect.minX());
  out.max_latitude = mercator::YToLat(rect.maxY());
  out.max_longitude = mercator::XToLon(rect.maxX());
  return out;
}

m2::RectD ToMercatorRect(MwmCoreLatLonRect const & rect)
{
  double const minX = mercator::LonToX(rect.min_longitude);
  double const maxX = mercator::LonToX(rect.max_longitude);
  double const minY = mercator::LatToY(rect.min_latitude);
  double const maxY = mercator::LatToY(rect.max_latitude);
  return {std::min(minX, maxX), std::min(minY, maxY), std::max(minX, maxX), std::max(minY, maxY)};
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

std::string MapNameFromPath(char const * mwmPath, char const * requestedName)
{
  if (!IsNullOrEmpty(requestedName))
    return requestedName;
  return base::GetNameFromFullPathWithoutExt(mwmPath);
}

struct RegisteredMap
{
  std::string m_name;
  std::string m_path;
  platform::LocalCountryFile m_localFile;
  MwmSet::MwmId m_mwmId;
  m2::RectD m_bounds;
  MwmCoreFeatureStats m_stats = {};
};

MwmCoreFeatureDetails MakeFeatureDetails(FeatureType & feature, uint32_t mapIndex, uint32_t featureIndex)
{
  MwmCoreFeatureDetails out = {};
  out.map_index = mapIndex;
  out.feature_index = featureIndex;
  out.geom_type = ToMwmCoreGeomType(feature.GetGeomType());
  out.center = ToPoint(feature.GetCenter());
  out.bounds = ToLatLonRect(feature.GetLimitRect(FeatureType::BEST_GEOMETRY));
  out.layer = feature.GetLayer();
  out.rank = feature.GetRank();
  out.population = feature.GetPopulation();

  feature.ForEachType([&](uint32_t type)
  {
    if (out.type_count < std::size(out.types))
      out.types[out.type_count++] = type;
  });

  feature.ForEachName([&](int8_t, std::string_view) { ++out.name_count; });

  auto const & metadata = feature.GetMetadata();
  out.metadata_count = static_cast<uint32_t>(metadata.Size());

  auto const & houseNumber = feature.GetHouseNumber();
  out.has_house_number = houseNumber.empty() ? 0 : 1;
  CopyString(houseNumber, out.house_number);
  return out;
}

class RouteHandle
{
public:
  RouteHandle(routing::RouterResultCode code, std::unique_ptr<routing::Route> route)
    : m_code(code)
    , m_route(std::move(route))
  {}

  routing::RouterResultCode m_code;
  std::unique_ptr<routing::Route> m_route;
};

MwmCoreRouteSegmentInfo MakeRouteSegmentInfo(routing::RouteSegment const & segment, size_t index)
{
  MwmCoreRouteSegmentInfo out = {};
  out.segment_index = static_cast<uint32_t>(index);
  auto const & roadSegment = segment.GetSegment();
  out.feature_index = roadSegment.GetFeatureId();
  out.road_segment_index = roadSegment.GetSegmentIdx();
  out.is_forward = roadSegment.IsForward() ? 1 : 0;

  auto const & turn = segment.GetTurn();
  out.point_index = turn.m_index;
  out.car_turn = static_cast<int32_t>(turn.m_turn);
  out.pedestrian_turn = static_cast<int32_t>(turn.m_pedestrianTurn);
  out.exit_number = turn.m_exitNum;
  out.distance_from_beginning_meters = segment.GetDistFromBeginningMeters();
  out.time_from_beginning_seconds = segment.GetTimeFromBeginningSec();
  out.junction = ToPoint(segment.GetJunction().GetPoint());

  auto const & speed = segment.GetSpeedLimit();
  out.speed_limit = speed.GetSpeed();
  out.speed_limit_units = static_cast<int32_t>(speed.GetUnits());

  auto const & roadName = segment.GetRoadNameInfo();
  CopyString(roadName.m_name, out.street_name);
  CopyString(roadName.m_ref, out.street_ref);
  CopyString(roadName.m_destination, out.destination);
  CopyString(roadName.m_destination_ref, out.destination_ref);
  CopyString(roadName.m_junction_ref, out.junction_ref);
  return out;
}

MwmCoreRoadProjection MakeRoadProjection(routing::EdgeProj const & projection, std::optional<uint32_t> mapIndex)
{
  MwmCoreRoadProjection out = {};
  out.found = 1;
  out.map_index = mapIndex.value_or(UINT32_MAX);
  out.feature_index = projection.m_edge.GetFeatureId().m_index;
  out.road_segment_index = projection.m_edge.GetSegId();
  out.is_forward = projection.m_edge.IsForward() ? 1 : 0;
  out.point = ToPoint(projection.m_point);
  out.edge_start = ToPoint(projection.m_edge.GetStartPoint());
  out.edge_end = ToPoint(projection.m_edge.GetEndPoint());
  return out;
}

}  // namespace

struct MwmCoreContext : SearchAPI::Delegate
{
  FrozenDataSource m_dataSource;
  std::vector<RegisteredMap> m_maps;
  std::unique_ptr<storage::Storage> m_storage;
  std::unique_ptr<storage::CountryInfoGetter> m_countryInfoGetter;
  traffic::TrafficCache m_trafficCache;
  std::unique_ptr<SearchAPI> m_searchApi;
  std::string m_searchLocale = "en";
  bool m_searchPrepared = false;
  std::optional<m2::PointD> m_currentPosition;
  m2::RectD m_searchViewport = mercator::Bounds::FullRect();
  std::thread::id m_uiThreadId = std::this_thread::get_id();
  std::mutex m_uiTaskMutex;
  std::deque<std::function<void()>> m_uiTasks;
  uint64_t m_nextRouteId = 1;

  storage::Storage & SearchStorage()
  {
    if (!m_storage)
    {
      MwmCoreTrace("Search storage create begin");
      std::string countriesJson;
      MwmCoreTrace("Search storage read countries begin");
      ReaderPtr<Reader>(GetPlatform().GetReader(COUNTRIES_FILE)).ReadAsString(countriesJson);
      MwmCoreTrace("Search storage read countries complete bytes=" + std::to_string(countriesJson.size()));
      m_storage = std::make_unique<storage::Storage>(
          countriesJson, std::make_unique<storage::HttpMapFilesDownloader>());
      MwmCoreTrace("Search storage create complete");
    }
    return *m_storage;
  }

  storage::CountryInfoGetter & SearchCountryInfoGetter()
  {
    if (!m_countryInfoGetter)
    {
      MwmCoreTrace("Search country info getter create begin");
      m_countryInfoGetter = storage::CountryInfoReader::CreateCountryInfoGetter(GetPlatform());
      MwmCoreTrace("Search country info getter create complete");
    }

    if (!m_countryInfoGetter)
      throw std::runtime_error("Unable to create CoMaps country info getter");

    if (m_storage)
    {
      MwmCoreTrace("Search country info affiliations begin");
      m_countryInfoGetter->SetAffiliations(m_storage->GetAffiliations());
      MwmCoreTrace("Search country info affiliations complete");
    }

    return *m_countryInfoGetter;
  }

  std::optional<uint32_t> MapIndexForId(MwmSet::MwmId const & id) const
  {
    for (uint32_t i = 0; i < m_maps.size(); ++i)
      if (m_maps[i].m_mwmId == id)
        return i;
    return std::nullopt;
  }

  std::optional<uint32_t> MapIndexForFile(platform::CountryFile const & file) const
  {
    for (uint32_t i = 0; i < m_maps.size(); ++i)
      if (m_maps[i].m_localFile.GetCountryFile() == file)
        return i;
    return std::nullopt;
  }

  uint32_t RequiredMapIndexForId(MwmSet::MwmId const & id) const
  {
    auto mapIndex = MapIndexForId(id);
    if (!mapIndex)
      throw std::runtime_error("Feature belongs to an unregistered map");
    return *mapIndex;
  }

  RegisteredMap & GetMap(uint32_t mapIndex)
  {
    if (mapIndex >= m_maps.size())
      throw std::out_of_range("map_index is out of range");
    return m_maps[mapIndex];
  }

  RegisteredMap const & GetMap(uint32_t mapIndex) const
  {
    if (mapIndex >= m_maps.size())
      throw std::out_of_range("map_index is out of range");
    return m_maps[mapIndex];
  }

  void RefreshCountryInfo()
  {
    ResetSearch();
  }

  void ResetSearch()
  {
    m_searchPrepared = false;
    m_searchApi.reset();
  }

  SearchAPI & SearchApi(char const * locale)
  {
    std::string const requestedLocale = IsNullOrEmpty(locale) ? "en" : locale;
    if (!m_searchApi)
    {
      auto & storage = SearchStorage();
      auto & infoGetter = SearchCountryInfoGetter();
      m_searchLocale = requestedLocale;
      MwmCoreTrace("SearchAPI create begin maps=" + std::to_string(m_maps.size()));
      m_searchApi = std::make_unique<SearchAPI>(m_dataSource, storage, infoGetter, 1, *this);
      m_searchApi->SetLocale(m_searchLocale);
      MwmCoreTrace("SearchAPI create complete locale=" + m_searchLocale);
    }
    else if (requestedLocale != m_searchLocale)
    {
      m_searchLocale = requestedLocale;
      m_searchApi->SetLocale(m_searchLocale);
    }
    return *m_searchApi;
  }

  void ConfigureSearchLocation(MwmCoreSearchOptions const & opts)
  {
    if (opts.has_position)
      m_currentPosition = ToMercator(opts.position);
    else
      m_currentPosition.reset();

    m_searchViewport = opts.has_viewport ? ToMercatorRect(opts.viewport) : mercator::Bounds::FullRect();
    SearchApi(opts.locale).OnViewportChanged(m_searchViewport);
  }

  MwmCoreSearchResult ToSearchResult(search::Result const & result) const
  {
    MwmCoreSearchResult out = {};
    out.result_type = static_cast<int32_t>(result.GetResultType());
    out.map_index = std::numeric_limits<uint32_t>::max();
    out.feature_index = std::numeric_limits<uint32_t>::max();
    out.center = result.HasPoint() ? ToPoint(result.GetFeatureCenter()) : MwmCorePoint{};

    CopyString(result.GetString(), out.name);
    CopyString(result.GetAddress(), out.address);
    CopyString(result.GetFeatureDescription(), out.description);

    if (result.GetResultType() == search::Result::Type::Feature)
    {
      auto const & featureId = result.GetFeatureID();
      auto const mapIndex = MapIndexForId(featureId.m_mwmId);
      if (mapIndex)
        out.map_index = *mapIndex;
      out.feature_index = featureId.m_index;
      out.feature_type = result.GetFeatureType();
    }
    else if (result.IsSuggest())
    {
      CopyString(result.GetSuggestionString(), out.description);
    }

    return out;
  }

  void RunUITask(std::function<void()> fn) override
  {
    if (std::this_thread::get_id() == m_uiThreadId)
    {
      fn();
      return;
    }

    std::lock_guard<std::mutex> lock(m_uiTaskMutex);
    m_uiTasks.push_back(std::move(fn));
  }

  bool RunQueuedUITask()
  {
    std::function<void()> fn;
    {
      std::lock_guard<std::mutex> lock(m_uiTaskMutex);
      if (m_uiTasks.empty())
        return false;

      fn = std::move(m_uiTasks.front());
      m_uiTasks.pop_front();
    }

    fn();
    return true;
  }

  void DrainQueuedUITasks()
  {
    while (RunQueuedUITask())
    {
    }
  }

  std::optional<m2::PointD> GetCurrentPosition() const override { return m_currentPosition; }

  m2::PointD GetMinDistanceBetweenResults() const override { return {0.0, 0.0}; }

  std::shared_ptr<routing::NumMwmIds> MakeNumMwmIds() const
  {
    auto ids = std::make_shared<routing::NumMwmIds>();
    for (auto const & map : m_maps)
      ids->RegisterFile(map.m_localFile.GetCountryFile());
    return ids;
  }

  std::unique_ptr<m4::Tree<routing::NumMwmId>> MakeNumMwmTree(routing::NumMwmIds const & ids) const
  {
    auto tree = std::make_unique<m4::Tree<routing::NumMwmId>>();
    ids.ForEachId([&](routing::NumMwmId id)
    {
      auto const mapIndex = MapIndexForFile(ids.GetFile(id));
      if (mapIndex)
        tree->Add(id, m_maps[*mapIndex].m_bounds);
    });
    return tree;
  }

  std::string CountryFileForPoint(m2::PointD const & point) const
  {
    for (auto const & map : m_maps)
      if (map.m_bounds.IsPointInside(point))
        return map.m_localFile.GetCountryFile().GetName();

    double bestDistance = std::numeric_limits<double>::max();
    std::string bestName;
    for (auto const & map : m_maps)
    {
      auto const distance = mercator::DistanceOnEarth(point, map.m_bounds.Center());
      if (distance < bestDistance)
      {
        bestDistance = distance;
        bestName = map.m_localFile.GetCountryFile().GetName();
      }
    }
    return bestName;
  }

  m2::RectD CountryRect(std::string const & countryId) const
  {
    for (auto const & map : m_maps)
      if (map.m_localFile.GetCountryFile().GetName() == countryId || map.m_name == countryId)
        return map.m_bounds;
    return {};
  }

  std::unique_ptr<routing::IndexRouter> MakeRouter(routing::VehicleType vehicleType, bool loadAltitudes)
  {
    auto numMwmIds = MakeNumMwmIds();
    auto numMwmTree = MakeNumMwmTree(*numMwmIds);
    routing::CountryParentNameGetterFn parentName = [](std::string const &) { return std::string(); };
    routing::TCountryFileFn countryFile = [this](m2::PointD const & point) { return CountryFileForPoint(point); };
    routing::CountryRectFn countryRect = [this](std::string const & countryId) { return CountryRect(countryId); };
    return std::make_unique<routing::IndexRouter>(vehicleType, loadAltitudes, parentName, countryFile, countryRect,
                                                  numMwmIds, std::move(numMwmTree), m_trafficCache, m_dataSource);
  }

  uint64_t NextRouteId() { return m_nextRouteId++; }
};

struct MwmCoreRoute : RouteHandle
{
  using RouteHandle::RouteHandle;
};

int32_t MWMCORE_CALL mwmcore_context_create(MwmCoreContext ** out_context)
{
  return Guard([&]
  {
    if (out_context == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "out_context is required");
    *out_context = new MwmCoreContext();
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

void MWMCORE_CALL mwmcore_context_destroy(MwmCoreContext * context)
{
  delete context;
}

int32_t MWMCORE_CALL mwmcore_context_register_map(MwmCoreContext * context, char const * mwm_path,
                                                 char const * map_name, int64_t version,
                                                 uint32_t * out_map_index)
{
  return Guard([&]
  {
    if (context == nullptr || IsNullOrEmpty(mwm_path))
      return Fail(MWMCORE_INVALID_ARGUMENT, "context and mwm_path are required");

    std::string path = mwm_path;
    std::string fileCountryName = base::GetNameFromFullPathWithoutExt(path);
    std::string displayName = MapNameFromPath(mwm_path, map_name);
    std::string directory = base::GetDirectory(path);
    if (directory == ".")
      directory.clear();

    platform::LocalCountryFile localFile(base::AddSlashIfNeeded(directory), platform::CountryFile(fileCountryName),
                                         version);
    localFile.SyncWithDisk();
    if (!localFile.OnDisk(MapFileType::Map))
      return Fail(MWMCORE_NOT_FOUND, "MWM file was not found on disk: " + path);

    auto [mwmId, result] = context->m_dataSource.RegisterMap(localFile);
    if (!mwmId.IsAlive() || result == MwmSet::RegResult::BadFile || result == MwmSet::RegResult::UnsupportedFileFormat)
      return Fail(MWMCORE_EXCEPTION, "CoMaps rejected MWM registration: " + DebugPrint(result));

    FeaturesLoaderGuard guard(context->m_dataSource, mwmId);

    RegisteredMap map;
    map.m_name = std::move(displayName);
    map.m_path = std::move(path);
    map.m_localFile = std::move(localFile);
    map.m_mwmId = mwmId;
    map.m_bounds = mwmId.GetInfo()->m_bordersRect;

    map.m_stats.total = guard.GetNumFeatures();

    auto const mapIndex = static_cast<uint32_t>(context->m_maps.size());
    context->m_maps.emplace_back(std::move(map));
    context->RefreshCountryInfo();

    if (out_map_index)
      *out_map_index = mapIndex;

    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_context_clear(MwmCoreContext * context)
{
  return Guard([&]
  {
    if (context == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context is required");

    context->ResetSearch();
    context->m_dataSource.Clear();
    context->m_maps.clear();
    context->RefreshCountryInfo();
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_context_get_map_count(MwmCoreContext const * context, size_t * out_count)
{
  return Guard([&]
  {
    if (context == nullptr || out_count == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context and out_count are required");

    *out_count = context->m_maps.size();
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_context_get_map_info(MwmCoreContext const * context, uint32_t map_index,
                                                 MwmCoreMapInfo * out_info)
{
  return Guard([&]
  {
    if (context == nullptr || out_info == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context and out_info are required");

    auto const & map = context->GetMap(map_index);
    MwmCoreMapInfo out = {};
    out.map_index = map_index;
    out.version = map.m_localFile.GetVersion();
    out.bounds = ToLatLonRect(map.m_bounds);
    out.stats = map.m_stats;
    CopyString(map.m_name, out.name);
    CopyString(map.m_path, out.path);
    *out_info = out;
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_context_for_each_feature(MwmCoreContext * context, uint32_t map_index,
                                                     MwmCoreFeatureDetailsCallback callback, void * user_data)
{
  return Guard([&]
  {
    if (context == nullptr || callback == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context and callback are required");

    auto const & map = context->GetMap(map_index);
    FeaturesLoaderGuard guard(context->m_dataSource, map.m_mwmId);

    bool keepGoing = true;
    auto const count = guard.GetNumFeatures();
    for (uint32_t index = 0; keepGoing && index < count; ++index)
    {
      auto feature = guard.GetFeatureByIndex(index);
      if (!feature)
        continue;
      auto details = MakeFeatureDetails(*feature, map_index, index);
      keepGoing = callback(&details, user_data) != 0;
    }
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_context_for_each_feature_in_rect(MwmCoreContext * context, MwmCoreLatLonRect const * rect,
                                                             int32_t scale,
                                                             MwmCoreFeatureDetailsCallback callback,
                                                             void * user_data)
{
  return Guard([&]
  {
    if (context == nullptr || rect == nullptr || callback == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context, rect and callback are required");

    bool keepGoing = true;
    auto mercatorRect = ToMercatorRect(*rect);
    context->m_dataSource.ForEachInRect([&](FeatureType & feature)
    {
      if (!keepGoing)
        return;

      auto const mapIndex = context->RequiredMapIndexForId(feature.GetID().m_mwmId);
      auto details = MakeFeatureDetails(feature, mapIndex, feature.GetID().m_index);
      keepGoing = callback(&details, user_data) != 0;
    }, mercatorRect, scale);

    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_context_read_feature(MwmCoreContext * context, uint32_t map_index,
                                                 uint32_t feature_index, MwmCoreFeatureDetails * out_feature)
{
  return Guard([&]
  {
    if (context == nullptr || out_feature == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context and out_feature are required");

    auto const & map = context->GetMap(map_index);
    FeaturesLoaderGuard guard(context->m_dataSource, map.m_mwmId);
    auto feature = guard.GetFeatureByIndex(feature_index);
    if (!feature)
      return Fail(MWMCORE_NOT_FOUND, "feature_index was not found");

    *out_feature = MakeFeatureDetails(*feature, map_index, feature_index);
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_context_feature_for_each_point(MwmCoreContext * context, uint32_t map_index,
                                                           uint32_t feature_index, int32_t scale,
                                                           MwmCorePointCallback callback, void * user_data)
{
  return Guard([&]
  {
    if (context == nullptr || callback == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context and callback are required");

    auto const & map = context->GetMap(map_index);
    FeaturesLoaderGuard guard(context->m_dataSource, map.m_mwmId);
    auto feature = guard.GetFeatureByIndex(feature_index);
    if (!feature)
      return Fail(MWMCORE_NOT_FOUND, "feature_index was not found");

    bool keepGoing = true;
    feature->ForEachPoint([&](m2::PointD const & point)
    {
      if (!keepGoing)
        return;
      auto out = ToPoint(point);
      keepGoing = callback(&out, user_data) != 0;
    }, scale);

    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_context_feature_for_each_triangle(MwmCoreContext * context, uint32_t map_index,
                                                              uint32_t feature_index, int32_t scale,
                                                              MwmCoreTriangleCallback callback,
                                                              void * user_data)
{
  return Guard([&]
  {
    if (context == nullptr || callback == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context and callback are required");

    auto const & map = context->GetMap(map_index);
    FeaturesLoaderGuard guard(context->m_dataSource, map.m_mwmId);
    auto feature = guard.GetFeatureByIndex(feature_index);
    if (!feature)
      return Fail(MWMCORE_NOT_FOUND, "feature_index was not found");

    bool keepGoing = true;
    feature->ForEachTriangle([&](m2::PointD const & a, m2::PointD const & b, m2::PointD const & c)
    {
      if (!keepGoing)
        return;
      auto outA = ToPoint(a);
      auto outB = ToPoint(b);
      auto outC = ToPoint(c);
      keepGoing = callback(&outA, &outB, &outC, user_data) != 0;
    }, scale);

    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_context_feature_for_each_name(MwmCoreContext * context, uint32_t map_index,
                                                          uint32_t feature_index, MwmCoreStringCallback callback,
                                                          void * user_data)
{
  return Guard([&]
  {
    if (context == nullptr || callback == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context and callback are required");

    auto const & map = context->GetMap(map_index);
    FeaturesLoaderGuard guard(context->m_dataSource, map.m_mwmId);
    auto feature = guard.GetFeatureByIndex(feature_index);
    if (!feature)
      return Fail(MWMCORE_NOT_FOUND, "feature_index was not found");

    bool keepGoing = true;
    feature->ForEachName([&](int8_t language, std::string_view value)
    {
      if (!keepGoing)
        return;
      std::string copy(value);
      keepGoing = callback(language, copy.c_str(), user_data) != 0;
    });

    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_context_feature_for_each_metadata(MwmCoreContext * context, uint32_t map_index,
                                                              uint32_t feature_index,
                                                              MwmCoreStringCallback callback, void * user_data)
{
  return Guard([&]
  {
    if (context == nullptr || callback == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context and callback are required");

    auto const & map = context->GetMap(map_index);
    FeaturesLoaderGuard guard(context->m_dataSource, map.m_mwmId);
    auto feature = guard.GetFeatureByIndex(feature_index);
    if (!feature)
      return Fail(MWMCORE_NOT_FOUND, "feature_index was not found");

    bool keepGoing = true;
    feature->GetMetadata().ForEach([&](feature::Metadata::EType type, std::string const & value)
    {
      if (!keepGoing)
        return;
      keepGoing = callback(static_cast<int32_t>(type), value.c_str(), user_data) != 0;
    });

    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_context_search(MwmCoreContext * context, char const * query,
                                            MwmCoreSearchOptions const * options,
                                            MwmCoreSearchResultCallback callback, void * user_data)
{
  return Guard([&]
  {
    if (context == nullptr || IsNullOrEmpty(query) || callback == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context, query and callback are required");

    MwmCoreSearchOptions const defaults = {};
    auto const & opts = options == nullptr ? defaults : *options;

    constexpr auto kMinimumSearchTimeout = std::chrono::seconds(30);
    constexpr auto kSearchWarmupGrace = std::chrono::seconds(30);

    std::optional<std::chrono::steady_clock::duration> timeout;
    if (opts.timeout_seconds != 0)
      timeout = std::max(std::chrono::seconds(opts.timeout_seconds), kMinimumSearchTimeout);

    auto state = std::make_shared<SearchRequestState>();

    MwmCoreTrace("Search enter query=\"" + std::string(query) + "\" maps=" + std::to_string(context->m_maps.size()));

    auto onResults = [context, state](search::Results const & results)
    {
      std::lock_guard<std::mutex> lock(state->m_mutex);
      if (state->m_abandoned)
        return;

      if (results.IsEndMarker())
      {
        state->m_done = true;
        state->m_cancelled = results.IsEndedCancelled();
        MwmCoreTrace(std::string("Search end marker cancelled=") + (state->m_cancelled ? "true" : "false"));
        state->m_cv.notify_one();
        return;
      }

      state->m_results.clear();
      state->m_results.reserve(results.GetCount());
      for (size_t i = 0; i < results.GetCount(); ++i)
        state->m_results.push_back(context->ToSearchResult(results[i]));
      MwmCoreTrace("Search batch results=" + std::to_string(state->m_results.size()));
    };

    MwmCoreTrace("Search configure begin");
    auto & searchApi = context->SearchApi(opts.locale);
    context->ConfigureSearchLocation(opts);
    MwmCoreTrace("Search configure complete");

    bool searchStarted = false;
    std::string const inputLocale = IsNullOrEmpty(opts.locale) ? "en" : opts.locale;
    if (opts.mode == MWMCORE_SEARCH_VIEWPORT)
    {
      search::ViewportSearchParams params{query, inputLocale, timeout, false /* isCategory */, {},
                                          [onResults](search::Results results) { onResults(results); }};
      searchStarted = searchApi.SearchInViewport(std::move(params));
    }
    else
    {
      search::EverywhereSearchParams params{
          query, inputLocale, timeout, false /* isCategory */,
          [onResults](search::Results results, std::vector<search::ProductInfo> const &) { onResults(results); }};
      MwmCoreTrace("SearchEverywhere invoke");
      searchStarted = searchApi.SearchEverywhere(std::move(params));
    }

    if (!searchStarted)
    {
      MwmCoreTrace("Search not started");
      return static_cast<int32_t>(MWMCORE_OK);
    }

    MwmCoreTrace("Search started");

    {
      auto waitTimeout = timeout.value_or(kMinimumSearchTimeout) + kSearchWarmupGrace;
      MwmCoreTrace("Search wait timeout seconds=" +
                   std::to_string(std::chrono::duration_cast<std::chrono::seconds>(waitTimeout).count()));

      bool completed = false;
      auto const deadline = std::chrono::steady_clock::now() + waitTimeout;
      auto const pumpWait =
          std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::milliseconds(25));

      while (true)
      {
        context->DrainQueuedUITasks();

        std::unique_lock<std::mutex> lock(state->m_mutex);
        if (state->m_done)
        {
          completed = true;
          break;
        }

        auto const now = std::chrono::steady_clock::now();
        if (now >= deadline)
          break;

        auto waitFor = deadline - now;
        if (waitFor > pumpWait)
          waitFor = pumpWait;
        state->m_cv.wait_for(lock, waitFor, [&] { return state->m_done; });
      }

      context->DrainQueuedUITasks();
      {
        std::lock_guard<std::mutex> lock(state->m_mutex);
        completed = completed || state->m_done;
      }

      if (!completed)
      {
        MwmCoreTrace("Search wait timeout; cancelling native search");
        {
          std::lock_guard<std::mutex> lock(state->m_mutex);
          state->m_abandoned = true;
        }
        searchApi.CancelSearch(opts.mode == MWMCORE_SEARCH_VIEWPORT ? search::Mode::Viewport : search::Mode::Everywhere);
        return Fail(MWMCORE_UNSUPPORTED, "Native search timed out before completion.");
      }
    }

    size_t const count = opts.max_results == 0 ? state->m_results.size() : std::min(opts.max_results, state->m_results.size());
    MwmCoreTrace("Search callback return count=" + std::to_string(count));
    for (size_t i = 0; i < count; ++i)
      if (callback(&state->m_results[i], user_data) == 0)
        break;

    return state->m_cancelled ? static_cast<int32_t>(MWMCORE_UNSUPPORTED) : static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_context_prepare_search(MwmCoreContext * context, char const * locale)
{
  return Guard([&]
  {
    if (context == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context is required");

    std::string const safeLocale = IsNullOrEmpty(locale) ? "en" : locale;
    if (context->m_maps.empty())
    {
      MwmCoreTrace("Search prepare skipped; no registered maps");
      return static_cast<int32_t>(MWMCORE_OK);
    }

    if (context->m_searchPrepared && context->m_searchLocale == safeLocale)
    {
      MwmCoreTrace("Search prepare skipped; already prepared locale=" + safeLocale);
      return static_cast<int32_t>(MWMCORE_OK);
    }

    MwmCoreTrace("Search prepare begin locale=" + safeLocale + " maps=" + std::to_string(context->m_maps.size()));
    auto & searchApi = context->SearchApi(safeLocale.c_str());
    searchApi.OnViewportChanged(mercator::Bounds::FullRect());
    searchApi.InitAfterWorldLoaded();
    MwmCoreTrace("Search prepare warmup search begin");

    MwmCoreSearchOptions warmup = {};
    warmup.mode = MWMCORE_SEARCH_EVERYWHERE;
    warmup.locale = safeLocale.c_str();
    warmup.max_results = 1;
    warmup.timeout_seconds = 60;

    auto warmupCallback = [](MwmCoreSearchResult const *, void *) -> int32_t { return 0; };
    int32_t const result =
        mwmcore_context_search(context, "mwmcorewarmup", &warmup, warmupCallback, nullptr);
    if (result == static_cast<int32_t>(MWMCORE_OK))
      context->m_searchPrepared = true;

    MwmCoreTrace("Search prepare complete result=" + std::to_string(result));
    return result;
  });
}

int32_t MWMCORE_CALL mwmcore_context_calculate_route(MwmCoreContext * context, MwmCoreLatLon const * points,
                                                    size_t point_count, MwmCoreRouteOptions const * options,
                                                    MwmCoreRoutingProgressCallback progress_callback,
                                                    void * progress_user_data, MwmCoreRoute ** out_route)
{
  return Guard([&]
  {
    if (context == nullptr || points == nullptr || point_count < 2 || out_route == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context, at least two points, and out_route are required");

    MwmCoreRouteOptions const defaults = {MWMCORE_VEHICLE_CAR, 0, 0, 0.0, 0.0};
    auto const & opts = options == nullptr ? defaults : *options;
    auto vehicleType = ToVehicleType(opts.vehicle_type);

    std::vector<m2::PointD> checkpoints;
    checkpoints.reserve(point_count);
    for (size_t i = 0; i < point_count; ++i)
      checkpoints.push_back(ToMercator(points[i]));

    auto router = context->MakeRouter(vehicleType, opts.load_altitudes != 0);

    routing::RouterDelegate delegate;
    if (progress_callback)
      delegate.SetProgressCallback([=](float progress) { progress_callback(progress, progress_user_data); });

    m2::PointD startDirection = m2::PointD::Zero();
    if (opts.start_direction_latitude != 0.0 || opts.start_direction_longitude != 0.0)
      startDirection = mercator::FromLatLon(opts.start_direction_latitude, opts.start_direction_longitude) -
                       checkpoints.front();

    auto route = std::make_unique<routing::Route>(router->GetName(), context->NextRouteId());
    routing::Checkpoints routeCheckpoints(std::move(checkpoints));
    auto const result =
        router->CalculateRoute(routeCheckpoints, startDirection, opts.adjust_to_previous_route != 0, delegate, *route);

    *out_route = new MwmCoreRoute(result, std::move(route));
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

void MWMCORE_CALL mwmcore_route_destroy(MwmCoreRoute * route)
{
  delete route;
}

int32_t MWMCORE_CALL mwmcore_route_get_summary(MwmCoreRoute const * route, MwmCoreRouteSummary * out_summary)
{
  return Guard([&]
  {
    if (route == nullptr || out_summary == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "route and out_summary are required");

    MwmCoreRouteSummary out = {};
    out.router_result_code = static_cast<int32_t>(route->m_code);
    if (route->m_route)
    {
      out.total_distance_meters = route->m_route->GetTotalDistanceMeters();
      out.total_time_seconds = route->m_route->GetTotalTimeSec();
      out.point_count = route->m_route->GetPoly().GetSize();
      out.segment_count = route->m_route->GetRouteSegments().size();
      std::vector<routing::turns::TurnItem> turns;
      route->m_route->GetTurnsForTesting(turns);
      out.turn_count = turns.size();
      out.absent_country_count = route->m_route->GetAbsentCountries().size();
    }
    *out_summary = out;
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_route_for_each_point(MwmCoreRoute const * route, MwmCorePointCallback callback,
                                                 void * user_data)
{
  return Guard([&]
  {
    if (route == nullptr || route->m_route == nullptr || callback == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "route and callback are required");

    auto const & polyline = route->m_route->GetPoly();
    for (size_t i = 0; i < polyline.GetSize(); ++i)
    {
      auto point = ToPoint(polyline.GetPoint(i));
      if (callback(&point, user_data) == 0)
        break;
    }
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_route_for_each_segment(MwmCoreRoute const * route,
                                                   MwmCoreRouteSegmentCallback callback, void * user_data)
{
  return Guard([&]
  {
    if (route == nullptr || route->m_route == nullptr || callback == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "route and callback are required");

    auto const & segments = route->m_route->GetRouteSegments();
    for (size_t i = 0; i < segments.size(); ++i)
    {
      auto out = MakeRouteSegmentInfo(segments[i], i);
      if (callback(&out, user_data) == 0)
        break;
    }
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_route_for_each_absent_country(MwmCoreRoute const * route,
                                                          MwmCoreStringCallback callback, void * user_data)
{
  return Guard([&]
  {
    if (route == nullptr || route->m_route == nullptr || callback == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "route and callback are required");

    int32_t index = 0;
    for (auto const & country : route->m_route->GetAbsentCountries())
      if (callback(index++, country.c_str(), user_data) == 0)
        break;

    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_route_match_location(MwmCoreRoute * route, MwmCoreLatLon const * location,
                                                 double speed_mps, double bearing_degrees,
                                                 MwmCoreRoadProjection * out_projection)
{
  return Guard([&]
  {
    if (route == nullptr || route->m_route == nullptr || location == nullptr || out_projection == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "route, location and out_projection are required");

    location::GpsInfo gps;
    gps.m_source = location::EUser;
    gps.m_latitude = location->latitude;
    gps.m_longitude = location->longitude;
    gps.m_speed = speed_mps;
    gps.m_bearing = bearing_degrees;
    location::RouteMatchingInfo matchingInfo;

    route->m_route->MoveIterator(gps);
    bool const matched = route->m_route->MatchLocationToRoute(gps, matchingInfo);

    MwmCoreRoadProjection out = {};
    out.found = matched ? 1 : 0;
    if (matchingInfo.IsMatched())
    {
      out.road_segment_index = static_cast<uint32_t>(matchingInfo.GetIndexInRoute());
      out.point = ToPoint(matchingInfo.GetPosition());
    }
    *out_projection = out;
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_context_find_closest_road(MwmCoreContext * context, int32_t vehicle_type,
                                                      MwmCoreLatLon const * location,
                                                      MwmCoreLatLon const * direction, double radius_meters,
                                                      MwmCoreRoadProjection * out_projection)
{
  return Guard([&]
  {
    if (context == nullptr || location == nullptr || out_projection == nullptr)
      return Fail(MWMCORE_INVALID_ARGUMENT, "context, location and out_projection are required");

    auto router = context->MakeRouter(ToVehicleType(vehicle_type), false /* loadAltitudes */);
    auto const point = ToMercator(*location);
    m2::PointD directionVector = m2::PointD::Zero();
    if (direction != nullptr)
      directionVector = ToMercator(*direction) - point;

    routing::EdgeProj projection;
    MwmCoreRoadProjection out = {};
    if (router->FindClosestProjectionToRoad(point, directionVector, radius_meters, projection))
    {
      out = MakeRoadProjection(projection, context->MapIndexForId(projection.m_edge.GetFeatureId().m_mwmId));
    }
    *out_projection = out;
    return static_cast<int32_t>(MWMCORE_OK);
  });
}
