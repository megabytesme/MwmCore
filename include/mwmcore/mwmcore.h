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
  MWMCORE_EXCEPTION = 2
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

typedef int32_t(MWMCORE_CALL * MwmCoreFeatureCallback)(MwmCoreFeature const * feature, void * user_data);

MWMCORE_API char const * MWMCORE_CALL mwmcore_version(void);
MWMCORE_API char const * MWMCORE_CALL mwmcore_last_error(void);

MWMCORE_API int32_t MWMCORE_CALL mwmcore_set_paths(char const * resource_dir, char const * writable_dir,
                                                   char const * settings_dir);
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

#ifdef __cplusplus
}
#endif
