#include "mwmrender/mwmrender.h"

#include <exception>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

thread_local std::string g_mwmRenderLastError;

namespace
{
struct RegisteredMwm
{
  std::string path;
  std::string name;
  uint64_t version = 0;
};

struct ViewState
{
  double latitude = 0.0;
  double longitude = 0.0;
  double zoom = 1.0;
  double bearing = 0.0;
};

std::string SafeString(char const * value)
{
  return value == nullptr ? std::string() : std::string(value);
}

int32_t Fail(MwmRenderResult result, std::string error)
{
  g_mwmRenderLastError = std::move(error);
  return static_cast<int32_t>(result);
}

void ClearLastError()
{
  g_mwmRenderLastError.clear();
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
    return Fail(MWMRENDER_EXCEPTION, ex.what());
  }
  catch (...)
  {
    return Fail(MWMRENDER_EXCEPTION, "Unknown native renderer exception.");
  }
}
}  // namespace

struct MwmRenderContext
{
  std::mutex mutex;
  MwmRenderD3D11Host d3d11 = {};
  std::string resourceDir;
  std::string writableDir;
  std::vector<RegisteredMwm> maps;
  ViewState view;
  uint32_t width = 0;
  uint32_t height = 0;
  float dpi = 96.0f;
};

extern "C"
{
MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_create(MwmRenderContext ** context)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Context output pointer is null.");

    *context = new MwmRenderContext();
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API void MWMRENDER_CALL mwmrender_destroy(MwmRenderContext * context)
{
  delete context;
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_attach_d3d11(
    MwmRenderContext * context, MwmRenderD3D11Host const * host)
{
  return Guard([&] {
    if (context == nullptr || host == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context and D3D11 host are required.");

    std::lock_guard<std::mutex> lock(context->mutex);
    context->d3d11 = *host;
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_set_paths(
    MwmRenderContext * context, char const * resource_dir, char const * writable_dir)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context is required.");

    std::lock_guard<std::mutex> lock(context->mutex);
    context->resourceDir = SafeString(resource_dir);
    context->writableDir = SafeString(writable_dir);
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_register_mwm(
    MwmRenderContext * context, char const * path, char const * name, uint64_t version)
{
  return Guard([&] {
    if (context == nullptr || path == nullptr || path[0] == '\0')
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context and MWM path are required.");

    RegisteredMwm map;
    map.path = SafeString(path);
    map.name = SafeString(name);
    map.version = version;

    std::lock_guard<std::mutex> lock(context->mutex);
    context->maps.push_back(std::move(map));
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_resize(
    MwmRenderContext * context, uint32_t width, uint32_t height, float dpi)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context is required.");

    std::lock_guard<std::mutex> lock(context->mutex);
    context->width = width;
    context->height = height;
    context->dpi = dpi <= 0.0f ? 96.0f : dpi;
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_set_view(
    MwmRenderContext * context, double latitude, double longitude, double zoom, double bearing)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context is required.");

    std::lock_guard<std::mutex> lock(context->mutex);
    context->view.latitude = latitude;
    context->view.longitude = longitude;
    context->view.zoom = zoom;
    context->view.bearing = bearing;
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_render(MwmRenderContext * context)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context is required.");

    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API char const * MWMRENDER_CALL mwmrender_last_error(void)
{
  return g_mwmRenderLastError.c_str();
}
}
