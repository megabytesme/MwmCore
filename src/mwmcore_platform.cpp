#include "platform/platform.hpp"

#include "base/file_name_utils.hpp"
#include "base/logging.hpp"

#include "coding/file_reader.hpp"

#include "platform/constants.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <system_error>

namespace
{
std::string EnsureTrailingSlash(std::filesystem::path path)
{
  auto value = path.lexically_normal().string();
  return base::AddSlashIfNeeded(value);
}

Platform::EError ToPlatformError(std::error_code const & ec)
{
  if (!ec)
    return Platform::ERR_OK;
  if (ec == std::errc::no_such_file_or_directory)
    return Platform::ERR_FILE_DOES_NOT_EXIST;
  if (ec == std::errc::permission_denied)
    return Platform::ERR_ACCESS_FAILED;
  if (ec == std::errc::directory_not_empty)
    return Platform::ERR_DIRECTORY_NOT_EMPTY;
  if (ec == std::errc::file_exists)
    return Platform::ERR_FILE_ALREADY_EXISTS;
  if (ec == std::errc::filename_too_long)
    return Platform::ERR_NAME_TOO_LONG;
  if (ec == std::errc::not_a_directory)
    return Platform::ERR_NOT_A_DIRECTORY;
  if (ec == std::errc::too_many_symbolic_link_levels)
    return Platform::ERR_SYMLINK_LOOP;
  if (ec == std::errc::io_error)
    return Platform::ERR_IO_ERROR;
  return Platform::ERR_UNKNOWN;
}
}  // namespace

Platform::Platform()
{
  auto const cwd = std::filesystem::current_path();
  m_resourcesDir = EnsureTrailingSlash("C:/dev/cloned/CoMaps/data");
  m_writableDir = EnsureTrailingSlash(cwd);
  m_settingsDir = m_writableDir;
  m_tmpDir = EnsureTrailingSlash(std::filesystem::temp_directory_path());
}

std::unique_ptr<ModelReader> Platform::GetReader(std::string const & file, std::string searchScope) const
{
  return std::make_unique<FileReader>(ReadPathForFile(file, std::move(searchScope)), READER_CHUNK_LOG_SIZE,
                                      READER_CHUNK_LOG_COUNT);
}

bool Platform::GetFileSizeByName(std::string const & fileName, uint64_t & size) const
{
  try
  {
    return GetFileSizeByFullPath(ReadPathForFile(fileName), size);
  }
  catch (RootException const &)
  {
    return false;
  }
}

bool Platform::IsFileExistsByFullPath(std::string const & filePath)
{
  std::error_code ec;
  return std::filesystem::exists(filePath, ec);
}

void Platform::DisableBackupForFile(std::string const &) {}

std::string Platform::GetCurrentWorkingDirectory() noexcept
{
  std::error_code ec;
  auto const path = std::filesystem::current_path(ec);
  return ec ? std::string() : path.string();
}

Platform::EError Platform::MkDir(std::string const & dirName)
{
  std::error_code ec;
  if (std::filesystem::exists(dirName, ec))
    return Platform::ERR_FILE_ALREADY_EXISTS;
  std::filesystem::create_directory(dirName, ec);
  return ToPlatformError(ec);
}

Platform::EError Platform::RmDir(std::string const & dirName)
{
  std::error_code ec;
  std::filesystem::remove(dirName, ec);
  return ToPlatformError(ec);
}

void Platform::GetFilesByRegExp(std::string const & directory, boost::regex const & regexp, FilesList & outFiles)
{
  std::error_code ec;
  for (auto const & entry : std::filesystem::directory_iterator(directory, ec))
  {
    auto name = entry.path().filename().string();
    if (boost::regex_search(name.begin(), name.end(), regexp))
      outFiles.push_back(std::move(name));
  }
}

void Platform::GetAllFiles(std::string const & directory, FilesList & outFiles)
{
  std::error_code ec;
  for (auto const & entry : std::filesystem::directory_iterator(directory, ec))
    outFiles.push_back(entry.path().filename().string());
}

bool Platform::IsDirectoryEmpty(std::string const & directory)
{
  std::error_code ec;
  return std::filesystem::is_empty(directory, ec);
}

Platform::EError Platform::GetFileType(std::string const & path, EFileType & type)
{
  std::error_code ec;
  auto const status = std::filesystem::status(path, ec);
  if (ec)
    return ToPlatformError(ec);

  if (std::filesystem::is_regular_file(status))
    type = EFileType::Regular;
  else if (std::filesystem::is_directory(status))
    type = EFileType::Directory;
  else
    type = EFileType::Unknown;
  return ERR_OK;
}

bool Platform::GetFileSizeByFullPath(std::string const & filePath, uint64_t & size)
{
  std::error_code ec;
  auto const value = std::filesystem::file_size(filePath, ec);
  if (ec)
    return false;
  size = value;
  return true;
}

time_t Platform::GetFileCreationTime(std::string const & path)
{
  return GetFileModificationTime(path);
}

time_t Platform::GetFileModificationTime(std::string const & path)
{
  std::error_code ec;
  auto const writeTime = std::filesystem::last_write_time(path, ec);
  if (ec)
    return 0;

  auto const sysTime = std::chrono::clock_cast<std::chrono::system_clock>(writeTime);
  return std::chrono::system_clock::to_time_t(sysTime);
}

Platform::TStorageStatus Platform::GetWritableStorageStatus(uint64_t neededSize) const
{
  std::error_code ec;
  auto const info = std::filesystem::space(m_writableDir, ec);
  if (ec)
    return STORAGE_DISCONNECTED;
  return info.available >= neededSize ? STORAGE_OK : NOT_ENOUGH_SPACE;
}

std::string Platform::DeviceName() const { return OMIM_OS_NAME; }
std::string Platform::DeviceModel() const { return {}; }
std::string Platform::Version() const { return "MwmCore UWP"; }
int32_t Platform::IntVersion() const { return 260624; }
Platform::EConnectionType Platform::ConnectionStatus() { return EConnectionType::CONNECTION_NONE; }
Platform::ChargingStatus Platform::GetChargingStatus() { return Platform::ChargingStatus::Unknown; }
uint8_t Platform::GetBatteryLevel() { return 100; }
void Platform::SetupMeasurementSystem() const {}
int Platform::VideoMemoryLimit() const { return 20 * 1024 * 1024; }
int Platform::PreCachingDepth() const { return 3; }
void Platform::GetSystemFontNames(FilesList &) const {}

Platform & GetPlatform()
{
  static Platform platform;
  return platform;
}
