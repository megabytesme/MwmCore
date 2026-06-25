#pragma once

#include <stdint.h>

#if defined(_WIN32)
#if defined(MWMRENDER_EXPORTS)
#define MWMRENDER_API __declspec(dllexport)
#else
#define MWMRENDER_API __declspec(dllimport)
#endif
#define MWMRENDER_CALL __cdecl
#else
#define MWMRENDER_API
#define MWMRENDER_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

enum MwmRenderResult
{
  MWMRENDER_OK = 0,
  MWMRENDER_INVALID_ARGUMENT = 1,
  MWMRENDER_EXCEPTION = 2,
  MWMRENDER_UNSUPPORTED = 3
};

enum MwmRenderTouchType
{
  MWMRENDER_TOUCH_NONE = 0,
  MWMRENDER_TOUCH_DOWN = 1,
  MWMRENDER_TOUCH_MOVE = 2,
  MWMRENDER_TOUCH_UP = 3,
  MWMRENDER_TOUCH_CANCEL = 4
};

typedef struct MwmRenderContext MwmRenderContext;

typedef struct MwmRenderD3D11Host
{
  void * device;
  void * device_context;
  void * swap_chain;
} MwmRenderD3D11Host;

typedef struct MwmRenderOpenGLESHost
{
  void * display;
  void * draw_surface;
  void * upload_surface;
  void * config;
  void * draw_context;
  void * upload_context;
} MwmRenderOpenGLESHost;

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_create(MwmRenderContext ** context);
MWMRENDER_API void MWMRENDER_CALL mwmrender_destroy(MwmRenderContext * context);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_attach_d3d11(
    MwmRenderContext * context, MwmRenderD3D11Host const * host);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_attach_opengles(
    MwmRenderContext * context, MwmRenderOpenGLESHost const * host);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_detach_graphics(MwmRenderContext * context);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_set_paths(
    MwmRenderContext * context, char const * resource_dir, char const * writable_dir);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_register_mwm(
    MwmRenderContext * context, char const * path, char const * name, uint64_t version);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_resize(
    MwmRenderContext * context, uint32_t width, uint32_t height, float dpi);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_set_view(
    MwmRenderContext * context, double latitude, double longitude, double zoom, double bearing);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_move(
    MwmRenderContext * context, double factor_x, double factor_y, uint8_t is_anim);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_scale(
    MwmRenderContext * context, double factor, double pixel_x, double pixel_y, uint8_t is_anim);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_rotate(
    MwmRenderContext * context, double azimuth, uint8_t is_anim);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_touch(
    MwmRenderContext * context, int32_t touch_type, uint8_t masked_pointer,
    int64_t first_id, float first_x, float first_y, float first_force,
    int64_t second_id, float second_x, float second_y, float second_force);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_set_kinetic_scroll_enabled(
    MwmRenderContext * context, uint8_t enabled);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_set_font_scale(
    MwmRenderContext * context, double scale_factor);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_render(MwmRenderContext * context);
MWMRENDER_API char const * MWMRENDER_CALL mwmrender_last_error(void);

#ifdef __cplusplus
}
#endif
