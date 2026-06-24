#include "mwmcore/mwmcore.h"

#include "coding/url.hpp"

#include "platform/downloader_utils.hpp"
#include "platform/http_client.hpp"
#include "platform/locale.hpp"
#include "platform/http_request.hpp"
#include "platform/platform.hpp"
#include "platform/servers_list.hpp"
#include "platform/settings.hpp"

#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

extern thread_local std::string g_mwmCoreLastError;

namespace
{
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

void CopyString(char * dest, size_t capacity, std::string const & value)
{
  if (dest == nullptr || capacity == 0)
    return;

  size_t const count = std::min(capacity - 1, value.size());
  std::memcpy(dest, value.data(), count);
  dest[count] = '\0';
}

int32_t CopyStringResult(std::string const & value, char * dest, size_t capacity, size_t * outRequired)
{
  if (outRequired)
    *outRequired = value.size() + 1;

  if (dest == nullptr || capacity == 0)
    return value.empty() ? static_cast<int32_t>(MWMCORE_OK) : static_cast<int32_t>(MWMCORE_BUFFER_TOO_SMALL);

  CopyString(dest, capacity, value);
  return capacity <= value.size() ? static_cast<int32_t>(MWMCORE_BUFFER_TOO_SMALL) : static_cast<int32_t>(MWMCORE_OK);
}

void FillHttpResponse(platform::HttpClient const & request, bool ok, size_t bodySize, MwmCoreHttpResponse * out)
{
  if (out == nullptr)
    return;

  out->ok = ok ? 1 : 0;
  out->status_code = request.ErrorCode();
  out->was_redirected = request.WasRedirected() ? 1 : 0;
  out->body_size = bodySize;
  CopyString(out->final_url, sizeof(out->final_url), request.UrlReceived());
}

std::vector<std::string> CopyUrls(char const * const * urls, size_t urlCount)
{
  std::vector<std::string> result;
  result.reserve(urlCount);
  for (size_t i = 0; i < urlCount; ++i)
  {
    if (!IsNullOrEmpty(urls[i]))
      result.emplace_back(urls[i]);
  }
  return result;
}

std::string GetAcceptLanguage()
{
  auto const locale = platform::GetCurrentLocale();
  return locale.m_language + "-" + locale.m_country;
}

downloader::MetaConfig LoadMetaConfigForAbi(int64_t dataVersion)
{
  Platform & platform = GetPlatform();

  auto const customServer = platform.CustomMapServerUrl();
  if (!customServer.empty())
    return downloader::MetaConfig{{customServer}, {}};

  std::string body;
  auto const metaServerUrl = url::Join(platform.MetaServerUrl(), "servers");
  if (!metaServerUrl.empty())
  {
    platform::HttpClient request(metaServerUrl);
    request.SetRawHeader("X-OM-DataVersion", std::to_string(dataVersion));
    request.SetRawHeader("X-OM-AppVersion", platform.Version());
    request.SetRawHeader("Accept-Language", GetAcceptLanguage());
    request.SetTimeout(10.0);
    request.RunHttpRequest(body);
  }

  auto metaConfig = downloader::ParseMetaConfig(body);
  if (!metaConfig)
    metaConfig = downloader::ParseMetaConfig(platform.DefaultUrlsJSON());

  if (!metaConfig)
    throw std::runtime_error("Unable to load or parse map server meta config");

  settings::Update(metaConfig->m_settings);
  return *metaConfig;
}
}  // namespace

extern "C"
{
int32_t MWMCORE_CALL mwmcore_set_custom_map_server_url(char const * url)
{
  return Guard([&]
  {
    std::string value = url ? url : "";
    GetPlatform().SetCustomMapServerUrl(value);
    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_get_meta_server_url(char * out_url, size_t capacity, size_t * out_required)
{
  return Guard([&] { return CopyStringResult(GetPlatform().MetaServerUrl(), out_url, capacity, out_required); });
}

int32_t MWMCORE_CALL mwmcore_get_default_urls_json(char * out_json, size_t capacity, size_t * out_required)
{
  return Guard([&] { return CopyStringResult(GetPlatform().DefaultUrlsJSON(), out_json, capacity, out_required); });
}

int32_t MWMCORE_CALL mwmcore_load_meta_config(int64_t data_version, MwmCoreStringCallback server_callback,
                                             void * server_user_data,
                                             MwmCoreKeyValueCallback setting_callback, void * setting_user_data)
{
  return Guard([&]
  {
    auto const metaConfig = LoadMetaConfigForAbi(data_version);

    if (server_callback)
    {
      for (size_t i = 0; i < metaConfig.m_serversList.size(); ++i)
      {
        if (server_callback(static_cast<int32_t>(i), metaConfig.m_serversList[i].c_str(), server_user_data) != 0)
          break;
      }
    }

    if (setting_callback)
    {
      for (auto const & setting : metaConfig.m_settings)
      {
        if (setting_callback(setting.first.c_str(), setting.second.c_str(), setting_user_data) != 0)
          break;
      }
    }

    return static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_make_map_download_url(char const * file_name, int64_t data_version,
                                                  uint64_t diff_version, char * out_url, size_t capacity,
                                                  size_t * out_required)
{
  return Guard([&]
  {
    if (IsNullOrEmpty(file_name) || data_version <= 0)
      return Fail(MWMCORE_INVALID_ARGUMENT, "file_name and data_version are required");

    auto const value = downloader::GetFileDownloadUrl(file_name, data_version, diff_version);
    return CopyStringResult(value, out_url, capacity, out_required);
  });
}

int32_t MWMCORE_CALL mwmcore_http_request(char const * url, char const * method, char const * body,
                                         char const * content_type, char * out_body, size_t capacity,
                                         size_t * out_required, MwmCoreHttpResponse * out_response)
{
  return Guard([&]
  {
    if (IsNullOrEmpty(url))
      return Fail(MWMCORE_INVALID_ARGUMENT, "url is required");

    platform::HttpClient request(url);
    if (!IsNullOrEmpty(method))
      request.SetHttpMethod(method);

    if (body != nullptr)
    {
      auto const effectiveContentType = IsNullOrEmpty(content_type) ? "application/octet-stream" : content_type;
      auto const effectiveMethod = IsNullOrEmpty(method) ? "POST" : method;
      request.SetBodyData(std::string(body), effectiveContentType, effectiveMethod);
    }

    bool const ok = request.RunHttpRequest();
    auto const & response = request.ServerResponse();
    FillHttpResponse(request, ok, response.size(), out_response);

    if (out_required)
      *out_required = response.size();

    if (out_body == nullptr || capacity == 0)
      return response.empty() ? static_cast<int32_t>(MWMCORE_OK) : static_cast<int32_t>(MWMCORE_BUFFER_TOO_SMALL);

    size_t const count = std::min(capacity, response.size());
    if (count > 0)
      std::memcpy(out_body, response.data(), count);

    return capacity < response.size() ? static_cast<int32_t>(MWMCORE_BUFFER_TOO_SMALL)
                                      : static_cast<int32_t>(MWMCORE_OK);
  });
}

int32_t MWMCORE_CALL mwmcore_http_download(char const * url, char const * file_path,
                                          MwmCoreHttpResponse * out_response)
{
  return Guard([&]
  {
    if (IsNullOrEmpty(url) || IsNullOrEmpty(file_path))
      return Fail(MWMCORE_INVALID_ARGUMENT, "url and file_path are required");

    platform::HttpClient request(url);
    request.SetReceivedFile(file_path);
    bool const ok = request.RunHttpRequest();
    FillHttpResponse(request, ok, 0, out_response);
    return ok ? static_cast<int32_t>(MWMCORE_OK) : static_cast<int32_t>(MWMCORE_EXCEPTION);
  });
}

int32_t MWMCORE_CALL mwmcore_download_file(char const * const * urls, size_t url_count, char const * file_path,
                                          int64_t file_size, int64_t chunk_size, int32_t clean_on_cancel,
                                          MwmCoreDownloadProgressCallback progress_callback,
                                          void * progress_user_data, int32_t * out_download_status)
{
  return Guard([&]
  {
    if (urls == nullptr || url_count == 0 || IsNullOrEmpty(file_path) || file_size <= 0)
      return Fail(MWMCORE_INVALID_ARGUMENT, "urls, file_path and positive file_size are required");

    auto urlList = CopyUrls(urls, url_count);
    if (urlList.empty())
      return Fail(MWMCORE_INVALID_ARGUMENT, "at least one non-empty url is required");

    std::mutex mutex;
    std::condition_variable cv;
    bool done = false;
    auto status = downloader::DownloadStatus::Failed;

    std::unique_ptr<downloader::HttpRequest> request(downloader::HttpRequest::GetFile(
        urlList, file_path, file_size,
        [&](downloader::HttpRequest & completed)
        {
          {
            std::lock_guard lock(mutex);
            status = completed.GetStatus();
            done = true;
          }
          cv.notify_one();
        },
        [&](downloader::HttpRequest & progress)
        {
          if (progress_callback)
          {
            auto const & p = progress.GetProgress();
            progress_callback(p.m_bytesDownloaded, p.m_bytesTotal, progress_user_data);
          }
        },
        chunk_size, clean_on_cancel != 0));

    if (!request)
      return Fail(MWMCORE_EXCEPTION, "Failed to create download request");

    {
      std::unique_lock lock(mutex);
      cv.wait(lock, [&] { return done; });
    }

    if (out_download_status)
      *out_download_status = static_cast<int32_t>(status);

    return static_cast<int32_t>(MWMCORE_OK);
  });
}
}  // extern "C"
