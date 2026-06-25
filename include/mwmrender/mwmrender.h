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

typedef struct MwmRenderContext MwmRenderContext;

typedef struct MwmRenderD3D11Host
{
  void * device;
  void * device_context;
  void * swap_chain;
} MwmRenderD3D11Host;

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_create(MwmRenderContext ** context);
MWMRENDER_API void MWMRENDER_CALL mwmrender_destroy(MwmRenderContext * context);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_attach_d3d11(
    MwmRenderContext * context, MwmRenderD3D11Host const * host);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_set_paths(
    MwmRenderContext * context, char const * resource_dir, char const * writable_dir);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_register_mwm(
    MwmRenderContext * context, char const * path, char const * name, uint64_t version);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_resize(
    MwmRenderContext * context, uint32_t width, uint32_t height, float dpi);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_set_view(
    MwmRenderContext * context, double latitude, double longitude, double zoom, double bearing);

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_render(MwmRenderContext * context);
MWMRENDER_API char const * MWMRENDER_CALL mwmrender_last_error(void);

#ifdef __cplusplus
}
#endif
