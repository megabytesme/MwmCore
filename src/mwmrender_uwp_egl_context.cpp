#include "mwmrender_uwp_egl_context.hpp"

#include "base/assert.hpp"

namespace mwmrender
{
namespace
{
size_t constexpr kGLThreadsCount = 2;
}  // namespace

UwpEGLContext::UwpEGLContext(EGLDisplay display, EGLSurface surface, EGLContext context)
  : m_display(display)
  , m_surface(surface)
  , m_context(context)
{}

void UwpEGLContext::MakeCurrent()
{
  ASSERT(m_display != EGL_NO_DISPLAY, ());
  ASSERT(m_surface != EGL_NO_SURFACE, ());
  ASSERT(m_context != EGL_NO_CONTEXT, ());
  CHECK(eglMakeCurrent(m_display, m_surface, m_surface, m_context) == EGL_TRUE, ());
}

void UwpEGLContext::DoneCurrent()
{
  if (m_display != EGL_NO_DISPLAY)
    CHECK(eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT) == EGL_TRUE, ());
}

void UwpEGLContext::Present()
{
  if (!m_presentAvailable || m_display == EGL_NO_DISPLAY || m_surface == EGL_NO_SURFACE)
    return;

  CHECK(eglSwapBuffers(m_display, m_surface) == EGL_TRUE, ());
}

void UwpEGLContext::SetFramebuffer(ref_ptr<dp::BaseFramebuffer> framebuffer)
{
  if (framebuffer)
    framebuffer->Bind();
  else
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void UwpEGLContext::SetRenderingEnabled(bool enabled)
{
  if (enabled)
    MakeCurrent();
  else
    DoneCurrent();
}

void UwpEGLContext::SetPresentAvailable(bool available)
{
  m_presentAvailable = available;
}

bool UwpEGLContext::Validate()
{
  if (!m_presentAvailable)
    return false;
  return eglGetCurrentDisplay() != EGL_NO_DISPLAY && eglGetCurrentSurface(EGL_DRAW) != EGL_NO_SURFACE &&
         eglGetCurrentContext() != EGL_NO_CONTEXT;
}

void UwpEGLContext::SetSurface(EGLSurface surface)
{
  m_surface = surface;
  ASSERT(m_surface != EGL_NO_SURFACE, ());
}

void UwpEGLContext::ResetSurface()
{
  m_surface = EGL_NO_SURFACE;
}

UwpEGLContextFactory::UwpEGLContextFactory(EGLDisplay display, EGLSurface drawSurface, EGLSurface uploadSurface,
                                           EGLContext drawContext, EGLContext uploadContext)
  : m_display(display)
  , m_drawSurface(drawSurface)
  , m_uploadSurface(uploadSurface)
  , m_nativeDrawContext(drawContext)
  , m_nativeUploadContext(uploadContext)
{}

UwpEGLContextFactory::~UwpEGLContextFactory()
{
  delete m_drawContext;
  delete m_uploadContext;
}

bool UwpEGLContextFactory::IsValid() const
{
  return m_display != EGL_NO_DISPLAY && m_drawSurface != EGL_NO_SURFACE && m_uploadSurface != EGL_NO_SURFACE &&
         m_nativeDrawContext != EGL_NO_CONTEXT && m_nativeUploadContext != EGL_NO_CONTEXT;
}

dp::GraphicsContext * UwpEGLContextFactory::GetDrawContext()
{
  ASSERT(IsValid(), ());
  if (m_drawContext == nullptr)
    m_drawContext = new UwpEGLContext(m_display, m_drawSurface, m_nativeDrawContext);
  return m_drawContext;
}

dp::GraphicsContext * UwpEGLContextFactory::GetResourcesUploadContext()
{
  ASSERT(IsValid(), ());
  if (m_uploadContext == nullptr)
    m_uploadContext = new UwpEGLContext(m_display, m_uploadSurface, m_nativeUploadContext);
  return m_uploadContext;
}

bool UwpEGLContextFactory::IsDrawContextCreated() const
{
  return m_drawContext != nullptr;
}

bool UwpEGLContextFactory::IsUploadContextCreated() const
{
  return m_uploadContext != nullptr;
}

void UwpEGLContextFactory::WaitForInitialization(dp::GraphicsContext *)
{
  std::unique_lock<std::mutex> lock(m_initializationMutex);
  if (m_isInitialized)
    return;

  ++m_initializationCounter;
  if (m_initializationCounter >= kGLThreadsCount)
  {
    m_isInitialized = true;
    m_initializationCondition.notify_all();
  }
  else
  {
    m_initializationCondition.wait(lock, [this] { return m_isInitialized; });
  }
}

void UwpEGLContextFactory::SetPresentAvailable(bool available)
{
  if (m_drawContext != nullptr)
    m_drawContext->SetPresentAvailable(available);
}

void UwpEGLContextFactory::SetDrawSurface(EGLSurface surface)
{
  {
    std::unique_lock<std::mutex> lock(m_initializationMutex);
    if (m_initializationCounter > 0 && m_initializationCounter < kGLThreadsCount)
      m_initializationCondition.wait(lock, [this] { return m_isInitialized; });
    m_initializationCounter = 0;
    m_isInitialized = false;
  }

  m_drawSurface = surface;
  if (m_drawContext != nullptr)
    m_drawContext->SetSurface(surface);
}
}  // namespace mwmrender
