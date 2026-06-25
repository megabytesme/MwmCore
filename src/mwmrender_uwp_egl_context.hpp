#pragma once

#include "drape/gl_includes.hpp"
#include "drape/graphics_context_factory.hpp"
#include "drape/oglcontext.hpp"

#include <condition_variable>
#include <mutex>

namespace mwmrender
{
class UwpEGLContext : public dp::OGLContext
{
public:
  UwpEGLContext(EGLDisplay display, EGLSurface surface, EGLContext context);

  void MakeCurrent() override;
  void DoneCurrent() override;
  void Present() override;
  void SetFramebuffer(ref_ptr<dp::BaseFramebuffer> framebuffer) override;
  void SetRenderingEnabled(bool enabled) override;
  void SetPresentAvailable(bool available) override;
  bool Validate() override;

  void SetSurface(EGLSurface surface);
  void ResetSurface();

private:
  EGLDisplay m_display = EGL_NO_DISPLAY;
  EGLSurface m_surface = EGL_NO_SURFACE;
  EGLContext m_context = EGL_NO_CONTEXT;
  bool m_presentAvailable = true;
};

class UwpEGLContextFactory : public dp::GraphicsContextFactory
{
public:
  UwpEGLContextFactory(EGLDisplay display, EGLSurface drawSurface, EGLSurface uploadSurface,
                       EGLContext drawContext, EGLContext uploadContext);
  ~UwpEGLContextFactory() override;

  bool IsValid() const;

  dp::GraphicsContext * GetDrawContext() override;
  dp::GraphicsContext * GetResourcesUploadContext() override;
  bool IsDrawContextCreated() const override;
  bool IsUploadContextCreated() const override;
  void WaitForInitialization(dp::GraphicsContext * context) override;
  void SetPresentAvailable(bool available) override;

  void SetDrawSurface(EGLSurface surface);

private:
  UwpEGLContext * m_drawContext = nullptr;
  UwpEGLContext * m_uploadContext = nullptr;
  EGLDisplay m_display = EGL_NO_DISPLAY;
  EGLSurface m_drawSurface = EGL_NO_SURFACE;
  EGLSurface m_uploadSurface = EGL_NO_SURFACE;
  EGLContext m_nativeDrawContext = EGL_NO_CONTEXT;
  EGLContext m_nativeUploadContext = EGL_NO_CONTEXT;

  bool m_isInitialized = false;
  size_t m_initializationCounter = 0;
  std::condition_variable m_initializationCondition;
  std::mutex m_initializationMutex;
};
}  // namespace mwmrender
