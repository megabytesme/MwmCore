#include "platform/http_client.hpp"

#include "base/logging.hpp"

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Web.Http.Filters.h>
#include <winrt/Windows.Web.Http.Headers.h>
#include <winrt/Windows.Web.Http.h>
#include <winrt/base.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>
#include <winerror.h>

namespace
{
namespace wf = winrt::Windows::Foundation;
namespace wh = winrt::Windows::Web::Http;
namespace whf = winrt::Windows::Web::Http::Filters;
namespace ws = winrt::Windows::Storage::Streams;

std::string ToLowerAscii(std::string value)
{
  std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c)
  {
    return static_cast<char>(std::tolower(c));
  });
  return value;
}

bool IsContentHeader(std::string const & key)
{
  auto const lower = ToLowerAscii(key);
  return lower == "content-type" || lower == "content-encoding" || lower == "content-language" ||
         lower == "content-location" || lower == "content-md5" || lower == "content-range" ||
         lower == "expires" || lower == "last-modified";
}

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

std::vector<uint8_t> ReadBinaryFile(std::string const & path)
{
  std::ifstream stream(path, std::ios::binary);
  if (!stream)
    return {};

  stream.seekg(0, std::ios::end);
  auto const size = stream.tellg();
  if (size <= 0)
    return {};

  std::vector<uint8_t> bytes(static_cast<size_t>(size));
  stream.seekg(0, std::ios::beg);
  stream.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  if (!stream)
    bytes.clear();
  return bytes;
}

bool WriteBinaryFile(std::string const & path, std::vector<uint8_t> const & bytes)
{
  std::ofstream stream(path, std::ios::binary | std::ios::trunc);
  if (!stream)
    return false;

  if (!bytes.empty())
    stream.write(reinterpret_cast<char const *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  return static_cast<bool>(stream);
}

ws::IBuffer MakeBuffer(std::vector<uint8_t> const & bytes)
{
  ws::DataWriter writer;
  if (!bytes.empty())
    writer.WriteBytes(winrt::array_view<uint8_t const>(bytes.data(), bytes.data() + bytes.size()));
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

void AppendHeaders(platform::HttpClient::Headers & headers, wh::HttpResponseMessage const & response)
{
  for (auto const & header : response.Headers())
    headers.emplace(ToLowerAscii(winrt::to_string(header.Key())), winrt::to_string(header.Value()));

  if (response.Content())
  {
    for (auto const & header : response.Content().Headers())
      headers.emplace(ToLowerAscii(winrt::to_string(header.Key())), winrt::to_string(header.Value()));
  }
}
}  // namespace

namespace platform
{
bool HttpClient::RunHttpRequest()
{
  try
  {
    EnsureApartment();

    whf::HttpBaseProtocolFilter filter;
    filter.AllowAutoRedirect(m_followRedirects);
    wh::HttpClient client(filter);

    wh::HttpRequestMessage request(wh::HttpMethod(winrt::to_hstring(m_httpMethod)),
                                   wf::Uri(winrt::to_hstring(m_urlRequested)));

    std::vector<uint8_t> body;
    if (!m_inputFile.empty())
      body = ReadBinaryFile(m_inputFile);
    else if (!m_bodyData.empty())
      body.assign(m_bodyData.begin(), m_bodyData.end());

    if (!body.empty())
      request.Content(wh::HttpBufferContent(MakeBuffer(body)));

    if (!m_cookies.empty())
      request.Headers().TryAppendWithoutValidation(L"Cookie", winrt::to_hstring(m_cookies));

    for (auto const & header : m_headers)
    {
      if (request.Content() && IsContentHeader(header.first))
        request.Content().Headers().TryAppendWithoutValidation(winrt::to_hstring(header.first),
                                                               winrt::to_hstring(header.second));
      else
        request.Headers().TryAppendWithoutValidation(winrt::to_hstring(header.first), winrt::to_hstring(header.second));
    }

    auto response = client.SendRequestAsync(request).get();
    m_errorCode = static_cast<int>(response.StatusCode());
    m_urlReceived = winrt::to_string(response.RequestMessage().RequestUri().AbsoluteUri());
    if (m_urlReceived.empty())
      m_urlReceived = m_urlRequested;

    std::string serverCookies;
    m_headers.clear();
    for (auto const & header : response.Headers())
    {
      auto key = winrt::to_string(header.Key());
      auto value = winrt::to_string(header.Value());
      if (ToLowerAscii(key) == "set-cookie")
      {
        if (!serverCookies.empty())
          serverCookies.append(", ");
        serverCookies.append(value);
      }
      else
      {
        if (ToLowerAscii(key) == "location" && !value.empty())
          m_urlReceived = value;
      }
    }

    if (m_loadHeaders)
      AppendHeaders(m_headers, response);

    m_headers.emplace("Set-Cookie", NormalizeServerCookies(std::move(serverCookies)));

    std::vector<uint8_t> bytes;
    if (response.Content())
      bytes = ReadBuffer(response.Content().ReadAsBufferAsync().get());

    if (!m_outputFile.empty())
    {
      if (!WriteBinaryFile(m_outputFile, bytes))
        return false;
      m_serverResponse.clear();
    }
    else
    {
      m_serverResponse.assign(reinterpret_cast<char const *>(bytes.data()), bytes.size());
    }

    return true;
  }
  catch (winrt::hresult_error const & e)
  {
    m_errorCode = static_cast<int>(e.code());
    LOG(LWARNING, ("UWP HTTP request failed:", m_urlRequested, winrt::to_string(e.message())));
    return false;
  }
  catch (std::exception const & e)
  {
    m_errorCode = kNoError;
    LOG(LWARNING, ("UWP HTTP request failed:", m_urlRequested, e.what()));
    return false;
  }
}
}  // namespace platform
