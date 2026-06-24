#pragma once

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#if defined(MWMCORE_EXPORTS)
#define MWMCORE_API __declspec(dllexport)
#else
#define MWMCORE_API __declspec(dllimport)
#endif
#define MWMCORE_CALL __cdecl
#else
#define MWMCORE_API
#define MWMCORE_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

enum MwmCoreResult
{
  MWMCORE_OK = 0,
  MWMCORE_INVALID_ARGUMENT = 1,
  MWMCORE_EXCEPTION = 2,
  MWMCORE_NOT_FOUND = 3,
  MWMCORE_UNSUPPORTED = 4,
  MWMCORE_BUFFER_TOO_SMALL = 5
};

enum MwmCoreDownloadStatus
{
  MWMCORE_DOWNLOAD_IN_PROGRESS = 0,
  MWMCORE_DOWNLOAD_COMPLETED = 1,
  MWMCORE_DOWNLOAD_FAILED = 2,
  MWMCORE_DOWNLOAD_FILE_NOT_FOUND = 3,
  MWMCORE_DOWNLOAD_FAILED_SHA = 4
};

enum MwmCoreGeomType
{
  MWMCORE_GEOM_UNDEFINED = 0,
  MWMCORE_GEOM_POINT = 1,
  MWMCORE_GEOM_LINE = 2,
  MWMCORE_GEOM_AREA = 3
};

enum MwmCoreVehicleType
{
  MWMCORE_VEHICLE_PEDESTRIAN = 0,
  MWMCORE_VEHICLE_BICYCLE = 1,
  MWMCORE_VEHICLE_CAR = 2,
  MWMCORE_VEHICLE_TRANSIT = 3
};

enum MwmCoreSearchMode
{
  MWMCORE_SEARCH_EVERYWHERE = 0,
  MWMCORE_SEARCH_VIEWPORT = 1
};

typedef struct MwmCoreContext MwmCoreContext;
typedef struct MwmCoreRoute MwmCoreRoute;

typedef struct MwmCoreLatLon
{
  double latitude;
  double longitude;
} MwmCoreLatLon;

typedef struct MwmCorePoint
{
  double latitude;
  double longitude;
  double mercator_x;
  double mercator_y;
} MwmCorePoint;

typedef struct MwmCoreLatLonRect
{
  double min_latitude;
  double min_longitude;
  double max_latitude;
  double max_longitude;
} MwmCoreLatLonRect;

typedef struct MwmCoreMercatorRect
{
  double min_x;
  double min_y;
  double max_x;
  double max_y;
} MwmCoreMercatorRect;

typedef struct MwmCoreSectionInfo
{
  char name[32];
  uint64_t offset;
  uint64_t size;
} MwmCoreSectionInfo;

typedef struct MwmCoreFeatureStats
{
  uint64_t total;
  uint64_t points;
  uint64_t lines;
  uint64_t areas;
} MwmCoreFeatureStats;

typedef struct MwmCoreFeature
{
  uint32_t index;
  int32_t geom_type;
  double latitude;
  double longitude;
  uint32_t type_count;
  uint32_t types[16];
} MwmCoreFeature;

typedef struct MwmCoreMapInfo
{
  uint32_t map_index;
  int64_t version;
  MwmCoreLatLonRect bounds;
  MwmCoreFeatureStats stats;
  char name[128];
  char path[260];
} MwmCoreMapInfo;

typedef struct MwmCoreFeatureDetails
{
  uint32_t map_index;
  uint32_t feature_index;
  int32_t geom_type;
  MwmCorePoint center;
  MwmCoreLatLonRect bounds;
  int32_t layer;
  uint32_t rank;
  uint64_t population;
  uint32_t type_count;
  uint32_t types[32];
  uint32_t name_count;
  uint32_t metadata_count;
  int32_t has_house_number;
  char house_number[64];
} MwmCoreFeatureDetails;

typedef struct MwmCoreRoutingSettings
{
  int32_t use_direction_for_route_building;
  int32_t match_route;
  int32_t sound_direction;
  double matching_threshold_m;
  int32_t show_turn_after_next;
  double min_speed_for_route_rebuild_mps;
  double finish_tolerance_m;
} MwmCoreRoutingSettings;

typedef struct MwmCoreRouteOptions
{
  int32_t vehicle_type;
  int32_t adjust_to_previous_route;
  int32_t load_altitudes;
  double start_direction_latitude;
  double start_direction_longitude;
} MwmCoreRouteOptions;

typedef struct MwmCoreRouteSummary
{
  int32_t router_result_code;
  double total_distance_meters;
  double total_time_seconds;
  size_t point_count;
  size_t segment_count;
  size_t turn_count;
  size_t absent_country_count;
} MwmCoreRouteSummary;

typedef struct MwmCoreRouteSegmentInfo
{
  uint32_t segment_index;
  uint32_t point_index;
  uint32_t feature_index;
  uint32_t road_segment_index;
  int32_t is_forward;
  int32_t car_turn;
  int32_t pedestrian_turn;
  uint32_t exit_number;
  double distance_from_beginning_meters;
  double time_from_beginning_seconds;
  uint32_t speed_limit;
  int32_t speed_limit_units;
  MwmCorePoint junction;
  char street_name[128];
  char street_ref[64];
  char destination[128];
  char destination_ref[64];
  char junction_ref[64];
} MwmCoreRouteSegmentInfo;

typedef struct MwmCoreRoadProjection
{
  int32_t found;
  uint32_t map_index;
  uint32_t feature_index;
  uint32_t road_segment_index;
  int32_t is_forward;
  MwmCorePoint point;
  MwmCorePoint edge_start;
  MwmCorePoint edge_end;
} MwmCoreRoadProjection;

typedef struct MwmCoreSearchOptions
{
  int32_t mode;
  char const * locale;
  size_t max_results;
  int32_t has_position;
  MwmCoreLatLon position;
  int32_t has_viewport;
  MwmCoreLatLonRect viewport;
  int32_t need_address;
  int32_t need_highlighting;
  int32_t suggests_enabled;
  uint32_t timeout_seconds;
} MwmCoreSearchOptions;

typedef struct MwmCoreSearchResult
{
  int32_t result_type;
  uint32_t map_index;
  uint32_t feature_index;
  uint32_t feature_type;
  MwmCorePoint center;
  char name[256];
  char address[256];
  char description[256];
} MwmCoreSearchResult;

typedef struct MwmCoreHttpResponse
{
  int32_t ok;
  int32_t status_code;
  int32_t was_redirected;
  size_t body_size;
  char final_url[512];
} MwmCoreHttpResponse;

typedef int32_t(MWMCORE_CALL * MwmCoreFeatureCallback)(MwmCoreFeature const * feature, void * user_data);
typedef int32_t(MWMCORE_CALL * MwmCoreFeatureDetailsCallback)(MwmCoreFeatureDetails const * feature,
                                                             void * user_data);
typedef int32_t(MWMCORE_CALL * MwmCorePointCallback)(MwmCorePoint const * point, void * user_data);
typedef int32_t(MWMCORE_CALL * MwmCoreTriangleCallback)(MwmCorePoint const * a, MwmCorePoint const * b,
                                                       MwmCorePoint const * c, void * user_data);
typedef int32_t(MWMCORE_CALL * MwmCoreStringCallback)(int32_t key, char const * value, void * user_data);
typedef int32_t(MWMCORE_CALL * MwmCoreSearchResultCallback)(MwmCoreSearchResult const * result, void * user_data);
typedef void(MWMCORE_CALL * MwmCoreRoutingProgressCallback)(float progress, void * user_data);
typedef int32_t(MWMCORE_CALL * MwmCoreRouteSegmentCallback)(MwmCoreRouteSegmentInfo const * segment,
                                                           void * user_data);
typedef int32_t(MWMCORE_CALL * MwmCoreKeyValueCallback)(char const * key, char const * value, void * user_data);
typedef int32_t(MWMCORE_CALL * MwmCoreDownloadProgressCallback)(int64_t downloaded_bytes, int64_t total_bytes,
                                                                void * user_data);
typedef void(MWMCORE_CALL * MwmCoreLogCallback)(char const * message, void * user_data);

MWMCORE_API char const * MWMCORE_CALL mwmcore_version(void);
MWMCORE_API char const * MWMCORE_CALL mwmcore_last_error(void);
MWMCORE_API void MWMCORE_CALL mwmcore_set_log_callback(MwmCoreLogCallback callback, void * user_data);

MWMCORE_API int32_t MWMCORE_CALL mwmcore_set_paths(char const * resource_dir, char const * writable_dir,
                                                   char const * settings_dir);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_set_custom_map_server_url(char const * url);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_load_classificator(void);

MWMCORE_API int32_t MWMCORE_CALL mwmcore_get_section_count(char const * mwm_path, size_t * out_count);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_read_sections(char const * mwm_path, MwmCoreSectionInfo * out_sections,
                                                       size_t capacity, size_t * out_written);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_has_section(char const * mwm_path, char const * section_name,
                                                     int32_t * out_has_section);

MWMCORE_API int32_t MWMCORE_CALL mwmcore_count_features(char const * mwm_path, MwmCoreFeatureStats * out_stats);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_for_each_feature(char const * mwm_path, MwmCoreFeatureCallback callback,
                                                         void * user_data);

MWMCORE_API int32_t MWMCORE_CALL mwmcore_get_routing_settings(int32_t vehicle_type,
                                                             MwmCoreRoutingSettings * out_settings);

MWMCORE_API int32_t MWMCORE_CALL mwmcore_get_meta_server_url(char * out_url, size_t capacity, size_t * out_required);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_get_default_urls_json(char * out_json, size_t capacity,
                                                              size_t * out_required);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_load_meta_config(int64_t data_version,
                                                         MwmCoreStringCallback server_callback,
                                                         void * server_user_data,
                                                         MwmCoreKeyValueCallback setting_callback,
                                                         void * setting_user_data);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_make_map_download_url(char const * file_name, int64_t data_version,
                                                              uint64_t diff_version, char * out_url,
                                                              size_t capacity, size_t * out_required);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_http_request(char const * url, char const * method, char const * body,
                                                     char const * content_type, char * out_body, size_t capacity,
                                                     size_t * out_required, MwmCoreHttpResponse * out_response);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_http_download(char const * url, char const * file_path,
                                                      MwmCoreHttpResponse * out_response);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_download_file(char const * const * urls, size_t url_count,
                                                      char const * file_path, int64_t file_size,
                                                      int64_t chunk_size, int32_t clean_on_cancel,
                                                      MwmCoreDownloadProgressCallback progress_callback,
                                                      void * progress_user_data, int32_t * out_download_status);

MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_create(MwmCoreContext ** out_context);
MWMCORE_API void MWMCORE_CALL mwmcore_context_destroy(MwmCoreContext * context);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_register_map(MwmCoreContext * context, char const * mwm_path,
                                                             char const * map_name, int64_t version,
                                                             uint32_t * out_map_index);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_clear(MwmCoreContext * context);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_get_map_count(MwmCoreContext const * context, size_t * out_count);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_get_map_info(MwmCoreContext const * context, uint32_t map_index,
                                                             MwmCoreMapInfo * out_info);

MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_for_each_feature(MwmCoreContext * context, uint32_t map_index,
                                                                 MwmCoreFeatureDetailsCallback callback,
                                                                 void * user_data);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_for_each_feature_in_rect(
    MwmCoreContext * context, MwmCoreLatLonRect const * rect, int32_t scale, MwmCoreFeatureDetailsCallback callback,
    void * user_data);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_read_feature(MwmCoreContext * context, uint32_t map_index,
                                                             uint32_t feature_index,
                                                             MwmCoreFeatureDetails * out_feature);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_feature_for_each_point(MwmCoreContext * context, uint32_t map_index,
                                                                       uint32_t feature_index, int32_t scale,
                                                                       MwmCorePointCallback callback,
                                                                       void * user_data);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_feature_for_each_triangle(
    MwmCoreContext * context, uint32_t map_index, uint32_t feature_index, int32_t scale,
    MwmCoreTriangleCallback callback, void * user_data);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_feature_for_each_name(MwmCoreContext * context, uint32_t map_index,
                                                                      uint32_t feature_index,
                                                                      MwmCoreStringCallback callback,
                                                                      void * user_data);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_feature_for_each_metadata(MwmCoreContext * context,
                                                                          uint32_t map_index,
                                                                          uint32_t feature_index,
                                                                          MwmCoreStringCallback callback,
                                                                          void * user_data);

MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_search(MwmCoreContext * context, char const * query,
                                                       MwmCoreSearchOptions const * options,
                                                       MwmCoreSearchResultCallback callback, void * user_data);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_prepare_search(MwmCoreContext * context, char const * locale);

MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_calculate_route(
    MwmCoreContext * context, MwmCoreLatLon const * points, size_t point_count, MwmCoreRouteOptions const * options,
    MwmCoreRoutingProgressCallback progress_callback, void * progress_user_data, MwmCoreRoute ** out_route);
MWMCORE_API void MWMCORE_CALL mwmcore_route_destroy(MwmCoreRoute * route);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_route_get_summary(MwmCoreRoute const * route,
                                                          MwmCoreRouteSummary * out_summary);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_route_for_each_point(MwmCoreRoute const * route,
                                                             MwmCorePointCallback callback, void * user_data);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_route_for_each_segment(MwmCoreRoute const * route,
                                                               MwmCoreRouteSegmentCallback callback,
                                                               void * user_data);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_route_for_each_absent_country(MwmCoreRoute const * route,
                                                                      MwmCoreStringCallback callback,
                                                                      void * user_data);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_route_match_location(MwmCoreRoute * route, MwmCoreLatLon const * location,
                                                             double speed_mps, double bearing_degrees,
                                                             MwmCoreRoadProjection * out_projection);
MWMCORE_API int32_t MWMCORE_CALL mwmcore_context_find_closest_road(
    MwmCoreContext * context, int32_t vehicle_type, MwmCoreLatLon const * location, MwmCoreLatLon const * direction,
    double radius_meters, MwmCoreRoadProjection * out_projection);

#ifdef __cplusplus
}
#endif
