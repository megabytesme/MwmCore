#include "platform/http_request.hpp"
#include "platform/http_thread_callback.hpp"

#include "base/logging.hpp"

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Web.Http.Headers.h>
#include <winrt/Windows.Web.Http.h>
#include <winrt/base.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <winerror.h>

namespace
{
namespace wf = winrt::Windows::Foundation;
namespace wh = winrt::Windows::Web::Http;
namespace ws = winrt::Windows::Storage::Streams;

std::mutex g_callbackMutex;

void EnsureApartment()
{
  try
  {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
  }
  catch (winrt::hresult_error const & e)
  {
    if (e.code() != RPC_E_CHANGED_MODE)
      throw;
  }
}

ws::IBuffer MakeBuffer(std::string const & value)
{
  ws::DataWriter writer;
  if (!value.empty())
  {
    auto const * begin = reinterpret_cast<uint8_t const *>(value.data());
    writer.WriteBytes(winrt::array_view<uint8_t const>(begin, begin + value.size()));
  }
  return writer.DetachBuffer();
}

std::vector<uint8_t> ReadBuffer(ws::IBuffer const & buffer)
{
  std::vector<uint8_t> bytes(buffer.Length());
  if (bytes.empty())
    return bytes;

  auto reader = ws::DataReader::FromBuffer(buffer);
  reader.ReadBytes(winrt::array_view<uint8_t>(bytes.data(), bytes.data() + bytes.size()));
  return bytes;
}

struct RequestState
{
  RequestState(std::string url, downloader::IHttpThreadCallback & callback, int64_t begRange, int64_t endRange,
               int64_t expectedSize, std::string postBody)
    : m_url(std::move(url))
    , m_callback(callback)
    , m_begRange(begRange)
    , m_endRange(endRange)
    , m_expectedSize(expectedSize)
    , m_postBody(std::move(postBody))
  {}

  std::string m_url;
  downloader::IHttpThreadCallback & m_callback;
  int64_t m_begRange = 0;
  int64_t m_endRange = -1;
  int64_t m_expectedSize = -1;
  std::string m_postBody;
  std::atomic_bool m_cancelled = false;
};

long ValidateResponse(wh::HttpResponseMessage const & response, RequestState const & state)
{
  auto const status = static_cast<int>(response.StatusCode());
  bool const isChunk = !(state.m_begRange == 0 && state.m_endRange < 0);

  if (isChunk)
  {
    if (status != 206 && status != 200)
      return status;
  }
  else if (status < 200 || status >= 300)
  {
    return status;
  }

  return 200;
}

bool HasExpectedSize(RequestState const & state, std::vector<uint8_t> const & bytes)
{
  bool const isChunk = !(state.m_begRange == 0 && state.m_endRange < 0);
  if (isChunk && state.m_endRange >= state.m_begRange)
    return bytes.size() == static_cast<size_t>((state.m_endRange - state.m_begRange) + 1);

  if (!isChunk && state.m_expectedSize > 0)
    return bytes.size() == static_cast<size_t>(state.m_expectedSize);

  return true;
}

void NotifyWrite(std::shared_ptr<RequestState> const & state, std::vector<uint8_t> const & bytes)
{
  if (state->m_cancelled || bytes.empty())
    return;

  std::lock_guard lock(g_callbackMutex);
  if (state->m_cancelled)
    return;

  state->m_callback.OnWrite(state->m_begRange, bytes.data(), bytes.size());
}

void NotifyFinish(std::shared_ptr<RequestState> const & state, long code)
{
  if (state->m_cancelled)
    return;

  std::lock_guard lock(g_callbackMutex);
  if (state->m_cancelled)
    return;

  state->m_callback.OnFinish(code, state->m_begRange, state->m_endRange);
}

void RunRequest(std::shared_ptr<RequestState> state)
{
  long resultCode = downloader::non_http_error_code::kNonHttpResponse;

  try
  {
    EnsureApartment();

    wh::HttpClient client;
    auto const method = state->m_postBody.empty() ? wh::HttpMethod::Get() : wh::HttpMethod::Post();
    wh::HttpRequestMessage request(method, wf::Uri(winrt::to_hstring(state->m_url)));

    bool const isChunk = !(state->m_begRange == 0 && state->m_endRange < 0);
    if (isChunk)
    {
      std::wstring range = L"bytes=" + std::to_wstring(state->m_begRange) + L"-";
      if (state->m_endRange >= 0)
        range += std::to_wstring(state->m_endRange);
      request.Headers().TryAppendWithoutValidation(L"Range", winrt::hstring(range));
    }

    if (!state->m_postBody.empty())
    {
      request.Content(wh::HttpBufferContent(MakeBuffer(state->m_postBody)));
      request.Content().Headers().TryAppendWithoutValidation(L"Content-Type", L"application/json");
    }

    auto response = client.SendRequestAsync(request).get();
    resultCode = ValidateResponse(response, *state);

    if (resultCode == 200 && response.Content())
    {
      auto bytes = ReadBuffer(response.Content().ReadAsBufferAsync().get());
      if (HasExpectedSize(*state, bytes))
        NotifyWrite(state, bytes);
      else
        resultCode = downloader::non_http_error_code::kInconsistentFileSize;
    }
  }
  catch (winrt::hresult_error const & e)
  {
    resultCode = downloader::non_http_error_code::kNonHttpResponse;
    LOG(LWARNING, ("UWP chunk request failed:", state->m_url, winrt::to_string(e.message())));
  }
  catch (std::exception const & e)
  {
    resultCode = downloader::non_http_error_code::kNonHttpResponse;
    LOG(LWARNING, ("UWP chunk request failed:", state->m_url, e.what()));
  }

  NotifyFinish(state, resultCode);
}
}  // namespace

class HttpThread
{
public:
  HttpThread(std::string const & url, downloader::IHttpThreadCallback & callback, int64_t beg, int64_t end,
             int64_t expectedSize, std::string const & postBody)
    : m_state(std::make_shared<RequestState>(url, callback, beg, end, expectedSize, postBody))
  {
    std::thread([state = m_state] { RunRequest(state); }).detach();
  }

  ~HttpThread() { m_state->m_cancelled = true; }

private:
  std::shared_ptr<RequestState> m_state;
};

namespace downloader
{
HttpThread * CreateNativeHttpThread(std::string const & url, downloader::IHttpThreadCallback & cb, int64_t beg,
                                    int64_t end, int64_t size, std::string const & pb)
{
  return new HttpThread(url, cb, beg, end, size, pb);
}

void DeleteNativeHttpThread(HttpThread * request)
{
  delete request;
}
}  // namespace downloader
