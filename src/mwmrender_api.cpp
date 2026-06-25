#include "mwmrender/mwmrender.h"

#include "mwmrender_uwp_egl_context.hpp"

#include "drape/graphics_context_factory.hpp"
#include "drape_frontend/drape_engine.hpp"
#include "drape_frontend/map_data_provider.hpp"
#include "drape_frontend/visual_params.hpp"

#include "indexer/classificator_loader.hpp"
#include "indexer/data_source.hpp"
#include "indexer/feature_covering.hpp"

#include "platform/country_file.hpp"
#include "platform/local_country_file.hpp"
#include "platform/location.hpp"
#include "platform/platform.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"

#include <algorithm>
#include <exception>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

thread_local std::string g_mwmRenderLastError;

namespace
{
struct RegisteredMwm
{
  std::string path;
  std::string name;
  platform::LocalCountryFile localFile;
  MwmSet::MwmId mwmId;
  m2::RectD bounds;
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

std::string MapNameFromPath(char const * mwmPath, char const * requestedName)
{
  if (!IsNullOrEmpty(requestedName))
    return requestedName;
  return base::GetNameFromFullPathWithoutExt(mwmPath);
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

void ConfigurePlatformPaths(char const * resourceDir, char const * writableDir)
{
  Platform & platform = GetPlatform();

  auto const resources = DirectoryOrEmpty(resourceDir);
  if (!resources.empty())
    platform.SetResourceDir(resources);

  auto const writable = DirectoryOrEmpty(writableDir);
  if (!writable.empty())
  {
    platform.SetWritableDirForTests(writable);
    platform.SetSettingsDir(writable);
  }
}

double VisualScaleFromDpi(float dpi)
{
  auto const scale = std::max(1.0f, dpi / 96.0f);
  return std::min(static_cast<double>(scale), df::kMaxVisualScale);
}

df::TouchEvent::ETouchType ToDrapeTouchType(int32_t touchType)
{
  switch (touchType)
  {
  case MWMRENDER_TOUCH_DOWN: return df::TouchEvent::TOUCH_DOWN;
  case MWMRENDER_TOUCH_MOVE: return df::TouchEvent::TOUCH_MOVE;
  case MWMRENDER_TOUCH_UP: return df::TouchEvent::TOUCH_UP;
  case MWMRENDER_TOUCH_CANCEL: return df::TouchEvent::TOUCH_CANCEL;
  case MWMRENDER_TOUCH_NONE: return df::TouchEvent::TOUCH_NONE;
  default: throw std::runtime_error("Unsupported touch event type.");
  }
}

df::Touch MakeTouch(int64_t id, float x, float y, float force)
{
  df::Touch touch;
  touch.m_id = id;
  touch.m_location = m2::PointF(x, y);
  touch.m_force = std::clamp(force, 0.0f, 1.0f);
  return touch;
}

}  // namespace

struct MwmRenderContext
{
  std::mutex mutex;
  MwmRenderD3D11Host d3d11 = {};
  MwmRenderOpenGLESHost openGLES = {};
  std::string resourceDir;
  std::string writableDir;
  FrozenDataSource dataSource;
  std::vector<RegisteredMwm> maps;
  ViewState view;
  uint32_t width = 0;
  uint32_t height = 0;
  float dpi = 96.0f;
  bool pathsConfigured = false;
  bool classificatorLoaded = false;
  bool graphicsAttached = false;
  bool engineDirty = true;
  std::unique_ptr<dp::ThreadSafeFactory> contextFactory;
  std::unique_ptr<df::DrapeEngine> engine;

  void DestroyEngine()
  {
    engine.reset();
    contextFactory.reset();
    engineDirty = true;
  }

  bool HasRenderableSurface() const
  {
    return graphicsAttached && openGLES.display != nullptr && openGLES.draw_surface != nullptr &&
           openGLES.upload_surface != nullptr && openGLES.draw_context != nullptr && openGLES.upload_context != nullptr &&
           width > 0 && height > 0;
  }

  bool IsCountryLoadedByName(std::string_view countryFileName) const
  {
    if (countryFileName.empty())
      return !maps.empty();

    for (auto const & map : maps)
    {
      auto const & fileName = map.localFile.GetCountryFile().GetName();
      if (fileName == countryFileName || map.name == countryFileName)
        return true;
    }
    return false;
  }

  void EnsureClassificatorLoaded()
  {
    if (classificatorLoaded)
      return;
    classificator::Load();
    classificatorLoaded = true;
  }

  void EnsureEngine()
  {
    if (engine != nullptr && !engineDirty)
      return;

    if (!HasRenderableSurface())
      throw std::runtime_error("OpenGL ES host and non-zero renderer size are required before starting Drape.");

    if (!pathsConfigured)
      throw std::runtime_error("Renderer resource and writable paths must be configured before starting Drape.");

    EnsureClassificatorLoaded();
    DestroyEngine();

    auto * factory = new mwmrender::UwpEGLContextFactory(
        static_cast<EGLDisplay>(openGLES.display), static_cast<EGLSurface>(openGLES.draw_surface),
        static_cast<EGLSurface>(openGLES.upload_surface), static_cast<EGLContext>(openGLES.draw_context),
        static_cast<EGLContext>(openGLES.upload_context));

    if (!factory->IsValid())
    {
      delete factory;
      throw std::runtime_error("OpenGL ES host contains invalid EGL handles.");
    }

    contextFactory = std::make_unique<dp::ThreadSafeFactory>(factory);

    auto idReadFn = [this](df::MapDataProvider::TReadCallback<FeatureID const> const & fn, m2::RectD const & r,
                           int scale)
    { dataSource.ForEachFeatureIDInRect(fn, r, scale, covering::LowLevelsOnly); };

    auto featureReadFn = [this](df::MapDataProvider::TReadCallback<FeatureType> const & fn,
                                std::vector<FeatureID> const & ids) { dataSource.ReadFeatures(fn, ids); };

    auto isCountryLoadedByNameFn = [this](std::string_view name) { return IsCountryLoadedByName(name); };
    auto updateCurrentCountryFn = [](m2::PointD const &, int) {};
    auto myPositionModeChangedFn = [](location::EMyPositionMode, bool) {};
    auto overlaysShowStatsFn = [](std::list<df::OverlayShowEvent> &&) {};
    auto onGraphicsContextInitialized = []() {};

    df::Hints hints;
    gui::TWidgetsInitInfo widgets;
    df::DrapeEngine::Params params(
        dp::ApiVersion::OpenGLES3, make_ref(contextFactory.get()), dp::Viewport(0, 0, width, height),
        df::MapDataProvider(std::move(idReadFn), std::move(featureReadFn), std::move(isCountryLoadedByNameFn),
                            std::move(updateCurrentCountryFn)),
        hints, VisualScaleFromDpi(dpi), 1.0 /* fontsScaleFactor */, std::move(widgets),
        std::move(myPositionModeChangedFn), true /* allow3dBuildings */, false /* trafficEnabled */,
        false /* isolinesEnabled */, false /* blockTapEvents */, false /* showChoosePositionMark */,
        {} /* boundAreaTriangles */, false /* isRoutingActive */, false /* isAutozoomEnabled */,
        false /* simplifiedTrafficColors */, std::nullopt /* arrow3dCustomDecl */, std::move(overlaysShowStatsFn),
        std::move(onGraphicsContextInitialized), nullptr /* renderInjectionHandler */);

    engine = std::make_unique<df::DrapeEngine>(std::move(params));
    engineDirty = false;
    ApplyView();
  }

  void ApplyView()
  {
    if (engine == nullptr)
      return;

    auto const center = mercator::FromLatLon(view.latitude, view.longitude);
    auto const zoom = static_cast<int>(std::clamp(view.zoom, 1.0, 20.0));
    engine->SetModelViewCenter(center, zoom, false /* isAnim */, true /* trackVisibleViewport */);
    if (view.bearing != 0.0)
      engine->Rotate(view.bearing, false /* isAnim */);
    engine->Invalidate();
  }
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
    return static_cast<int32_t>(MWMRENDER_UNSUPPORTED);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_attach_opengles(
    MwmRenderContext * context, MwmRenderOpenGLESHost const * host)
{
  return Guard([&] {
    if (context == nullptr || host == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context and OpenGL ES host are required.");

    if (host->display == nullptr || host->draw_surface == nullptr || host->upload_surface == nullptr ||
        host->draw_context == nullptr || host->upload_context == nullptr)
    {
      return Fail(MWMRENDER_INVALID_ARGUMENT,
                  "OpenGL ES display, draw/upload surfaces, and draw/upload contexts are required.");
    }

    std::lock_guard<std::mutex> lock(context->mutex);
    context->DestroyEngine();
    context->openGLES = *host;
    context->graphicsAttached = true;
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_detach_graphics(MwmRenderContext * context)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context is required.");

    std::lock_guard<std::mutex> lock(context->mutex);
    context->DestroyEngine();
    context->openGLES = {};
    context->graphicsAttached = false;
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_set_paths(
    MwmRenderContext * context, char const * resource_dir, char const * writable_dir)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context is required.");

    if (IsNullOrEmpty(resource_dir) || IsNullOrEmpty(writable_dir))
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer resource and writable directories are required.");

    std::lock_guard<std::mutex> lock(context->mutex);
    context->DestroyEngine();
    context->resourceDir = SafeString(resource_dir);
    context->writableDir = SafeString(writable_dir);
    ConfigurePlatformPaths(resource_dir, writable_dir);
    context->pathsConfigured = true;
    context->EnsureClassificatorLoaded();
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_register_mwm(
    MwmRenderContext * context, char const * path, char const * name, uint64_t version)
{
  return Guard([&] {
    if (context == nullptr || path == nullptr || path[0] == '\0')
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context and MWM path are required.");

    std::lock_guard<std::mutex> lock(context->mutex);
    context->DestroyEngine();

    std::string mapPath = path;
    std::string fileCountryName = base::GetNameFromFullPathWithoutExt(mapPath);
    std::string displayName = MapNameFromPath(path, name);
    std::string directory = base::GetDirectory(mapPath);
    if (directory == ".")
      directory.clear();

    platform::LocalCountryFile localFile(base::AddSlashIfNeeded(directory), platform::CountryFile(fileCountryName),
                                         static_cast<int64_t>(version));
    localFile.SyncWithDisk();
    if (!localFile.OnDisk(MapFileType::Map))
      return Fail(MWMRENDER_INVALID_ARGUMENT, "MWM file was not found on disk: " + mapPath);

    auto [mwmId, result] = context->dataSource.RegisterMap(localFile);
    if (!mwmId.IsAlive() || result == MwmSet::RegResult::BadFile || result == MwmSet::RegResult::UnsupportedFileFormat)
      return Fail(MWMRENDER_EXCEPTION, "CoMaps rejected MWM registration: " + DebugPrint(result));

    RegisteredMwm map;
    map.path = std::move(mapPath);
    map.name = std::move(displayName);
    map.localFile = std::move(localFile);
    map.mwmId = mwmId;
    map.bounds = mwmId.GetInfo()->m_bordersRect;
    map.version = version;
    context->maps.push_back(std::move(map));
    context->engineDirty = true;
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
    if (context->engine != nullptr)
    {
      context->engine->Resize(static_cast<int>(width), static_cast<int>(height));
      context->engine->Invalidate();
    }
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
    context->ApplyView();
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_move(
    MwmRenderContext * context, double factor_x, double factor_y, uint8_t is_anim)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context is required.");

    std::lock_guard<std::mutex> lock(context->mutex);
    context->EnsureEngine();
    context->engine->Move(factor_x, factor_y, is_anim != 0);
    context->engine->MakeFrameActive();
    context->engine->Invalidate();
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_scale(
    MwmRenderContext * context, double factor, double pixel_x, double pixel_y, uint8_t is_anim)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context is required.");

    if (factor <= 0.0)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Scale factor must be greater than zero.");

    std::lock_guard<std::mutex> lock(context->mutex);
    context->EnsureEngine();
    context->engine->Scale(factor, m2::PointD(pixel_x, pixel_y), is_anim != 0);
    context->engine->MakeFrameActive();
    context->engine->Invalidate();
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_rotate(
    MwmRenderContext * context, double azimuth, uint8_t is_anim)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context is required.");

    std::lock_guard<std::mutex> lock(context->mutex);
    context->EnsureEngine();
    context->engine->Rotate(azimuth, is_anim != 0);
    context->engine->MakeFrameActive();
    context->engine->Invalidate();
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_touch(
    MwmRenderContext * context, int32_t touch_type, uint8_t masked_pointer,
    int64_t first_id, float first_x, float first_y, float first_force,
    int64_t second_id, float second_x, float second_y, float second_force)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context is required.");

    df::TouchEvent event;
    event.SetTouchType(ToDrapeTouchType(touch_type));
    event.SetFirstMaskedPointer(masked_pointer);

    event.SetFirstTouch(MakeTouch(first_id, first_x, first_y, first_force));
    event.SetSecondTouch(MakeTouch(second_id, second_x, second_y, second_force));

    std::lock_guard<std::mutex> lock(context->mutex);
    context->EnsureEngine();
    context->engine->AddTouchEvent(event);
    context->engine->MakeFrameActive();
    context->engine->Invalidate();
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_set_kinetic_scroll_enabled(
    MwmRenderContext * context, uint8_t enabled)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context is required.");

    std::lock_guard<std::mutex> lock(context->mutex);
    context->EnsureEngine();
    context->engine->SetKineticScrollEnabled(enabled != 0);
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_set_font_scale(
    MwmRenderContext * context, double scale_factor)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context is required.");

    std::lock_guard<std::mutex> lock(context->mutex);
    if (context->engine != nullptr)
    {
      context->engine->SetFontScaleFactor(scale_factor);
      context->engine->Invalidate();
    }
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API int32_t MWMRENDER_CALL mwmrender_render(MwmRenderContext * context)
{
  return Guard([&] {
    if (context == nullptr)
      return Fail(MWMRENDER_INVALID_ARGUMENT, "Renderer context is required.");

    std::lock_guard<std::mutex> lock(context->mutex);
    context->EnsureEngine();
    context->engine->MakeFrameActive();
    context->engine->Invalidate();
    return static_cast<int32_t>(MWMRENDER_OK);
  });
}

MWMRENDER_API char const * MWMRENDER_CALL mwmrender_last_error(void)
{
  return g_mwmRenderLastError.c_str();
}
}
