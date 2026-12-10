/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 */

// FUNCTION HEADER
#include <dali/internal/localization/common/translation-backend.h>

// EXTERNAL INCLUDES
#include <dali/integration-api/debug.h>
#include <libintl.h> // glibc on Linux, libintl of windows-dependencies on Windows
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// INTERNAL INCLUDES
#include <dali/internal/localization/common/mo-catalog.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
namespace Translation
{
namespace
{
constexpr uint32_t MAX_CACHED_CATALOGS   = 32u;  ///< Loaded catalogs
constexpr uint32_t MAX_CACHED_MISSES     = 512u; ///< Missing and invalid files
constexpr uint32_t MAX_UNOPENED_CATALOGS = 512u; ///< Catalogs that exist but could not be opened, as logged

/**
 * The characters that separate directories in a path: a '/', and on Windows a '\\' too. Elsewhere a '\\' is an
 * ordinary character of a file or a directory name, which gettext reads as such.
 */
#if defined(_WIN32)
constexpr char DIRECTORY_SEPARATORS[] = "/\\";
#else
constexpr char DIRECTORY_SEPARATORS[] = "/";
#endif

/**
 * The state of a catalog file. Like gettext, the search skips a file that is not LOADED.
 */
enum class CatalogState
{
  MISSING, ///< The file does not exist, a part of its path is not a directory, or its name is too long
  INVALID, ///< The file was opened but cannot be read, is not a catalog, or has a charset that is not UTF-8 and that iconv does not know
  LOADED
};

struct CachedCatalog
{
  CatalogState               state{CatalogState::MISSING};
  std::unique_ptr<MoCatalog> catalog;                    ///< Set when LOADED
  bool                       pluralFailureLogged{false}; ///< Whether a division by zero of its plural rule was logged
};

/**
 * Catalogs by full path. Rebinding a domain changes the path, so the new binding is used at once.
 * A file is read once: its catalog or its state is kept, and so is a missing file, so that the many
 * missing files of the candidate names are not looked for at every lookup. A file that exists but
 * cannot be opened, for example without permission, is not kept: each lookup opens it again, so it is
 * used once it can be read, and it is logged once. Loaded catalogs, missing and invalid files, and the
 * logged files that cannot be opened are bounded separately, so that the many missing files never
 * evict the others. A full record is cleared before it grows.
 */
struct CatalogCache
{
  std::mutex                                     mutex;
  std::unordered_map<std::string, CachedCatalog> catalogs;           ///< LOADED entries
  std::unordered_map<std::string, CachedCatalog> misses;             ///< MISSING and INVALID entries
  std::unordered_set<std::string>                unopenedPaths;      ///< Catalogs that exist but could not be opened, as logged
  std::string                                    lastLoggedDomain;   ///< Of the last unusable request logged
  std::string                                    lastLoggedLanguage; ///< Of the last unusable request logged
};

CatalogCache& GetCache()
{
  static CatalogCache cache;
  return cache;
}

/**
 * Whether @a domain followed by ".mo" is a file name: not empty, no directory separator (a '/', or on Windows a '\\'
 * too), and no NUL, at which the path that is opened would end. Like with gettext, "." and ".." are domains too, whose
 * files are "..mo" and "...mo", and so is "x\\t" outside Windows, whose file is "x\\t.mo".
 */
bool IsSafeDomain(const std::string& domain)
{
  return !domain.empty() && domain.find_first_of(DIRECTORY_SEPARATORS) == std::string::npos && domain.find('\0') == std::string::npos;
}

/**
 * Whether @a name can be one directory name under the bound directory: not empty, no directory separator (a '/', or on
 * Windows a '\\' too), not "." or "..", and no NUL, at which the path that is opened would end.
 */
bool IsSafeDirectoryName(const std::string& name)
{
  return !name.empty() && name.find_first_of(DIRECTORY_SEPARATORS) == std::string::npos && name.find('\0') == std::string::npos && name != "." && name != "..";
}

/**
 * Whether the language is "C" or "POSIX", also with a codeset or a modifier such as "C.UTF-8" or "C@x". These give the
 * untranslated message on Tizen too, where gettext does not translate "C", "C.<codeset>" and "POSIX". A name with a
 * territory, such as "C_US", is looked up like any other, as gettext does.
 */
bool IsCLocale(const std::string& language)
{
  const std::string base = language.substr(0u, language.find_first_of(".@"));
  return base == "C" || base == "POSIX";
}

/**
 * Loads the catalog of @a path into @a entry.
 * @return false if the file exists but cannot be opened, for example without permission; @a entry is then not set
 */
bool LoadCatalog(const std::string& path, CachedCatalog& entry)
{
  // Opening a special file such as a FIFO can block.
  std::error_code                    error;
  const std::filesystem::file_status status = std::filesystem::status(path, error);
  if(status.type() == std::filesystem::file_type::not_found || error == std::errc::no_such_file_or_directory ||
     error == std::errc::not_a_directory || error == std::errc::filename_too_long)
  {
    entry.state = CatalogState::MISSING;
    return true;
  }
  if(error)
  {
    return false;
  }
  if(!std::filesystem::is_regular_file(status))
  {
    DALI_LOG_ERROR("Catalog \"%s\" is not a regular file; it is skipped\n", path.c_str());
    entry.state = CatalogState::INVALID;
    return true;
  }

  std::ifstream file(path, std::ios::in | std::ios::binary | std::ios::ate);
  if(!file.is_open())
  {
    return false;
  }

  // Check both the stream and buffer limits before converting the file size.
  const std::streamoff fileSize = file.tellg();
  const bool           readable = fileSize >= 0 && fileSize <= std::numeric_limits<std::streamsize>::max() &&
                        static_cast<std::uintmax_t>(fileSize) <= std::vector<char>().max_size();
  std::vector<char> data(readable ? static_cast<std::size_t>(fileSize) : 0u);
  if(!readable || !file.seekg(0).read(data.data(), static_cast<std::streamsize>(fileSize)))
  {
    DALI_LOG_ERROR("Cannot read the catalog \"%s\"; it is skipped\n", path.c_str());
    entry.state = CatalogState::INVALID;
    return true;
  }

  entry.catalog = MoCatalog::Create(std::move(data));
  if(!entry.catalog)
  {
    DALI_LOG_ERROR("Invalid catalog \"%s\", or iconv does not know its charset; it is skipped\n", path.c_str());
    entry.state = CatalogState::INVALID;
    return true;
  }
  entry.state = CatalogState::LOADED;
  return true;
}

/**
 * Logs a catalog that exists but cannot be opened, once per path.
 */
void LogUnopenedCatalog(CatalogCache& cache, const std::string& path)
{
  if(cache.unopenedPaths.find(path) != cache.unopenedPaths.end())
  {
    return;
  }
  if(cache.unopenedPaths.size() >= MAX_UNOPENED_CATALOGS)
  {
    cache.unopenedPaths.clear();
  }
  cache.unopenedPaths.insert(path);
  DALI_LOG_ERROR("Cannot open the catalog \"%s\"; it is skipped\n", path.c_str());
}

/**
 * Returns the cached entry of @a path, loading the file on the first request, or nullptr when the file
 * exists but cannot be opened; such a file is opened again at the next request.
 * A full class of entries, loaded or not, is cleared before an entry of that class is added.
 * The entry is valid until the next call. Nothing is cached when loading throws.
 */
CachedCatalog* GetCatalog(CatalogCache& cache, const std::string& path)
{
  const auto loadedEntry = cache.catalogs.find(path);
  if(loadedEntry != cache.catalogs.end())
  {
    return &loadedEntry->second;
  }
  const auto missedEntry = cache.misses.find(path);
  if(missedEntry != cache.misses.end())
  {
    return &missedEntry->second;
  }

  CachedCatalog entry;
  if(!LoadCatalog(path, entry))
  {
    LogUnopenedCatalog(cache, path);
    return nullptr;
  }
  const bool isLoaded = (entry.state == CatalogState::LOADED);
  auto&      entries  = isLoaded ? cache.catalogs : cache.misses;
  if(entries.size() >= (isLoaded ? MAX_CACHED_CATALOGS : MAX_CACHED_MISSES))
  {
    entries.clear();
  }
  return &entries.emplace(path, std::move(entry)).first->second;
}
} // unnamed namespace

std::string TranslateInLanguage(const char* domain, const char* resourceId, const char* pluralResourceId, uint32_t quantity, const std::string& language)
{
  CatalogCache&               cache = GetCache();
  std::lock_guard<std::mutex> lock(cache.mutex);

  // Resolve the default domain for the catalog filename.
  const char*       selectedDomain = domain[0] == '\0' ? textdomain(nullptr) : domain;
  const std::string resolvedDomain = selectedDomain ? selectedDomain : "";

  // Require the domain and language to be individual path components.
  if(!IsSafeDomain(resolvedDomain) || !IsSafeDirectoryName(language))
  {
    // Log once for consecutive requests with the same invalid pair.
    if(resolvedDomain != cache.lastLoggedDomain || language != cache.lastLoggedLanguage)
    {
      cache.lastLoggedDomain   = resolvedDomain;
      cache.lastLoggedLanguage = language;
      DALI_LOG_ERROR("Cannot translate domain \"%s\" in \"%s\"; the message is not translated\n", resolvedDomain.c_str(), language.c_str());
    }
    return GetUntranslatedText(resourceId, pluralResourceId, quantity);
  }
  if(IsCLocale(language))
  {
    return GetUntranslatedText(resourceId, pluralResourceId, quantity);
  }

  const char* boundDirectory = bindtextdomain(resolvedDomain.c_str(), nullptr);
  if(boundDirectory == nullptr)
  {
    DALI_LOG_ERROR("No catalog directory for domain \"%s\"; the message is not translated\n", resolvedDomain.c_str()); // LCOV_EXCL_LINE
    return GetUntranslatedText(resourceId, pluralResourceId, quantity);                                                // LCOV_EXCL_LINE
  }

  try
  {
    // Try less specific catalogs after a miss or an unusable catalog.
    const std::string directory(boundDirectory);
    const std::string messageId(resourceId);
    for(const std::string& name : GetCatalogNames(language))
    {
      // A derived name can be unsafe, such as ".." from "..@x".
      if(!IsSafeDirectoryName(name))
      {
        continue;
      }

      const std::string path  = directory + '/' + name + "/LC_MESSAGES/" + resolvedDomain + ".mo";
      CachedCatalog*    entry = GetCatalog(cache, path);
      if(entry == nullptr || entry->state != CatalogState::LOADED)
      {
        continue;
      }

      std::string             text;
      const MoCatalog::Result result = pluralResourceId ? entry->catalog->FindPlural(messageId, quantity, text)
                                                        : entry->catalog->Find(messageId, text);
      if(result == MoCatalog::Result::FOUND)
      {
        return text;
      }
      if(result == MoCatalog::Result::FAILED && !entry->pluralFailureLogged)
      {
        entry->pluralFailureLogged = true;
        DALI_LOG_ERROR("The plural rule of \"%s\" divides by zero; its plural forms are skipped\n", path.c_str());
      }
    }
  }
  catch(const std::bad_alloc& exception)
  {
    // A failed allocation leaves the catalog load retryable.
    DALI_LOG_ERROR("Out of memory while translating in \"%s\": %s; the message is not translated\n", language.c_str(), exception.what()); // LCOV_EXCL_LINE
  }
  catch(const std::exception& exception)
  {
    // No other exception leaves the lookup either. On Windows, for example, a catalog path that the code page cannot
    // convert throws std::system_error when it becomes a std::filesystem::path. Like an unusable request, it is logged
    // once for consecutive requests with the same domain and language.
    if(resolvedDomain != cache.lastLoggedDomain || language != cache.lastLoggedLanguage) // LCOV_EXCL_LINE
    {
      cache.lastLoggedDomain   = resolvedDomain;                                                                                                                   // LCOV_EXCL_LINE
      cache.lastLoggedLanguage = language;                                                                                                                         // LCOV_EXCL_LINE
      DALI_LOG_ERROR("Cannot translate domain \"%s\" in \"%s\": %s; the message is not translated\n", resolvedDomain.c_str(), language.c_str(), exception.what()); // LCOV_EXCL_LINE
    }
  }
  return GetUntranslatedText(resourceId, pluralResourceId, quantity);
}

} // namespace Translation
} // namespace Adaptor
} // namespace Internal
} // namespace DALI_NAMESPACE
