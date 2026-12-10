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

#include <dali-test-suite-utils.h>
#include <dali/devel-api/text-abstraction/font-client.h>
#include <dali/integration-api/adaptor-framework/locale-context.h>
#include <dali/integration-api/adaptor-framework/localization/translation.h>
#include <dali/integration-api/debug.h>
#include <dali/internal/localization/common/mo-catalog.h>

#include <libintl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <clocale>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

using namespace std::string_literals;
using Dali::Integration::Translation::GetPluralText;
using Dali::Integration::Translation::GetText;
using Dali::Internal::Adaptor::Translation::GetCatalogNames;
using Dali::Internal::Adaptor::Translation::MoCatalog;
using Dali::Internal::Adaptor::Translation::PluralRule;

namespace
{
using Entries = std::vector<std::pair<std::string, std::string>>;

constexpr uint32_t MO_MAGIC    = 0x950412de;
const char* const  UTF8_HEADER = "Content-Type: text/plain; charset=UTF-8\n";
const char* const  RUSSIAN_RULE =
  "nplurals=3; plural=(n%10==1 && n%100!=11 ? 0 : n%10>=2 && n%10<=4 && (n%100<10 || n%100>=20) ? 1 : 2);";
const std::string NOT_FOUND_RESULT("<NOT_FOUND>");
const std::string FAILED_RESULT("<FAILED>");
const std::string EUC_KR_GA("\xB0\xA1");    ///< U+AC00 in EUC-KR
const std::string EUC_KR_GAK("\xB0\xA2");   ///< U+AC01 in EUC-KR
const std::string UTF8_GA("\xEA\xB0\x80");  ///< U+AC00 in UTF-8
const std::string UTF8_GAK("\xEA\xB0\x81"); ///< U+AC01 in UTF-8

void PutUint32(std::vector<char>& data, std::size_t position, uint32_t value, bool bigEndian = false)
{
  for(uint32_t i = 0u; i < 4u; ++i)
  {
    const uint32_t shift = bigEndian ? (24u - 8u * i) : (8u * i);
    data[position + i]   = static_cast<char>((value >> shift) & 0xffu);
  }
}

/**
 * Builds a .mo file: the header (28 bytes, or 48 with zeroed
 * system-dependent fields for a minor revision), the original table, the translation table,
 * no hash table, then the strings, each followed by a NUL.
 */
std::vector<char> BuildMo(const Entries& entries, const char* header, bool bigEndian = false, uint32_t revision = 0u, bool sortEntries = true)
{
  Entries items(entries);
  if(header != nullptr)
  {
    items.emplace_back(std::string(), std::string(header));
  }
  if(sortEntries)
  {
    std::sort(items.begin(), items.end(), [](const auto& lhs, const auto& rhs)
    { return lhs.first < rhs.first; });
  }

  const uint32_t count            = static_cast<uint32_t>(items.size());
  const uint32_t originalTable    = (revision & 0xffffu) ? 48u : 28u;
  const uint32_t translationTable = originalTable + 8u * count;
  const uint32_t stringsOffset    = translationTable + 8u * count;

  std::vector<char> data(stringsOffset, '\0');
  PutUint32(data, 0u, MO_MAGIC, bigEndian);
  PutUint32(data, 4u, revision, bigEndian);
  PutUint32(data, 8u, count, bigEndian);
  PutUint32(data, 12u, originalTable, bigEndian);
  PutUint32(data, 16u, translationTable, bigEndian);
  PutUint32(data, 20u, 0u, bigEndian); // Hash table size
  PutUint32(data, 24u, stringsOffset, bigEndian);

  const auto append = [&data, bigEndian](uint32_t descriptor, const std::string& bytes)
  {
    PutUint32(data, descriptor, static_cast<uint32_t>(bytes.size()), bigEndian);
    PutUint32(data, descriptor + 4u, static_cast<uint32_t>(data.size()), bigEndian);
    data.insert(data.end(), bytes.begin(), bytes.end());
    data.push_back('\0');
  };
  for(uint32_t i = 0u; i < count; ++i)
  {
    append(originalTable + 8u * i, items[i].first);
  }
  for(uint32_t i = 0u; i < count; ++i)
  {
    append(translationTable + 8u * i, items[i].second);
  }
  return data;
}

/**
 * Appends a zeroed hash table of @a tableSize entries and points the header at it.
 */
void AddHashTable(std::vector<char>& data, uint32_t tableSize)
{
  const uint32_t tableOffset = static_cast<uint32_t>(data.size());
  data.resize(data.size() + 4u * tableSize, '\0');
  PutUint32(data, 20u, tableSize);
  PutUint32(data, 24u, tableOffset);
}

/**
 * Returns a sum of @a terms ones, "1+1+...+1", whose expression tree is @a terms high.
 */
std::string SumOfOnes(uint32_t terms)
{
  std::string sum("1");
  for(uint32_t i = 1u; i < terms; ++i)
  {
    sum += "+1";
  }
  return sum;
}

/**
 * Returns the header with the given Plural-Forms value.
 */
std::string PluralHeader(const std::string& pluralForms)
{
  return UTF8_HEADER + "Plural-Forms: "s + pluralForms + "\n";
}

/**
 * Returns a header that gives the charset.
 */
std::string CharsetHeader(const std::string& charset)
{
  return "Content-Type: text/plain; charset=" + charset + "\n";
}

/**
 * Returns the forms "F0", "F1", ... separated by NULs, as a translation with plural forms.
 */
std::string PluralForms(uint32_t formCount)
{
  std::string forms;
  for(uint32_t i = 0u; i < formCount; ++i)
  {
    forms += (i > 0u ? "\0F"s : "F"s) + std::to_string(i);
  }
  return forms;
}

std::string FindText(const MoCatalog& catalog, const std::string& msgid)
{
  std::string found;
  return catalog.Find(msgid, found) == MoCatalog::Result::FOUND ? found : NOT_FOUND_RESULT;
}

std::string FindForm(const MoCatalog& catalog, const std::string& msgid, unsigned long n)
{
  std::string found;
  switch(catalog.FindPlural(msgid, n, found))
  {
    case MoCatalog::Result::FOUND:
    {
      return found;
    }
    case MoCatalog::Result::NOT_FOUND:
    {
      return NOT_FOUND_RESULT;
    }
    case MoCatalog::Result::FAILED:
    {
      break;
    }
  }
  return FAILED_RESULT;
}

std::string JoinNames(const std::vector<std::string>& names)
{
  std::string joined;
  for(const std::string& name : names)
  {
    joined += (joined.empty() ? "" : ",") + name;
  }
  return joined;
}

/**
 * A temporary directory of catalogs, <root>/<name>/LC_MESSAGES/<domain>.mo, removed with its contents.
 */
class CatalogDirectory
{
public:
  CatalogDirectory()
  {
    char path[] = "/tmp/dali-translation-XXXXXX";
    if(mkdtemp(path) != nullptr)
    {
      mRoot = path;
    }
  }

  ~CatalogDirectory()
  {
    if(!mRoot.empty())
    {
      std::error_code error;
      std::filesystem::remove_all(mRoot, error);
    }
  }

  CatalogDirectory(const CatalogDirectory&)            = delete;
  CatalogDirectory& operator=(const CatalogDirectory&) = delete;

  const std::string& GetRoot() const
  {
    return mRoot;
  }

  std::string GetPath(const std::string& domain, const std::string& name) const
  {
    return mRoot + '/' + name + "/LC_MESSAGES/" + domain + ".mo";
  }

  bool Write(const std::string& domain, const std::string& name, const std::vector<char>& data) const
  {
    // Without a temporary directory nothing is written, so that nothing lands under "/".
    if(mRoot.empty())
    {
      return false;
    }

    std::error_code error;
    std::filesystem::create_directories(mRoot + '/' + name + "/LC_MESSAGES", error);
    std::ofstream file(GetPath(domain, name), std::ios::binary | std::ios::trunc);
    file.write(data.data(), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(file);
  }

private:
  std::string mRoot;
};

void BindDomain(const std::string& domain, const CatalogDirectory& directory)
{
  bindtextdomain(domain.c_str(), directory.GetRoot().c_str());
}

/**
 * Sets LC_MESSAGES to "C" and restores it. Under "C" gettext returns the message ID without reading
 * LANGUAGE, so every application-language result in these cases is the untranslated text.
 */
class MessagesLocaleGuard
{
public:
  MessagesLocaleGuard()
  {
    const char* current = setlocale(LC_MESSAGES, nullptr);
    mSaved              = current ? current : "C";
    setlocale(LC_MESSAGES, "C");
  }

  ~MessagesLocaleGuard()
  {
    setlocale(LC_MESSAGES, mSaved.c_str());
  }

  MessagesLocaleGuard(const MessagesLocaleGuard&)            = delete;
  MessagesLocaleGuard& operator=(const MessagesLocaleGuard&) = delete;

private:
  std::string mSaved;
};

class LanguageEnvironmentGuard
{
public:
  explicit LanguageEnvironmentGuard(const char* language)
  {
    if(const char* current = getenv("LANGUAGE"))
    {
      mSaved = current;
    }
    setenv("LANGUAGE", language, 1);
  }

  ~LanguageEnvironmentGuard()
  {
    if(mSaved)
    {
      setenv("LANGUAGE", mSaved->c_str(), 1);
    }
    else
    {
      unsetenv("LANGUAGE");
    }
  }

  LanguageEnvironmentGuard(const LanguageEnvironmentGuard&)            = delete;
  LanguageEnvironmentGuard& operator=(const LanguageEnvironmentGuard&) = delete;

private:
  std::optional<std::string> mSaved;
};

struct LocaleRestore
{
  LocaleRestore()
  : localeName(Dali::TextAbstraction::GetLocaleFull())
  {
    // Both stored values are prefixes of the same input; the longer one restores both.
    const auto& language = Dali::TextAbstraction::GetLocale();
    if(language.size() > localeName.size())
    {
      localeName = language;
    }
  }

  ~LocaleRestore()
  {
    Dali::TextAbstraction::SetLocale(localeName);
  }

  std::string localeName;
};

/**
 * The setup of the integration cases: the application language "en_US.UTF-8"
 * (LocaleContext::GetLocaleName() is "en_US") and LC_MESSAGES "C", both restored at the end.
 */
struct ApplicationLanguageGuard
{
  ApplicationLanguageGuard()
  {
    Dali::TextAbstraction::SetLocale("en_US.UTF-8");
  }

  LocaleRestore       localeRestore;
  MessagesLocaleGuard messagesLocale;
};

/**
 * Restores the default text domain.
 */
class TextDomainRestore
{
public:
  TextDomainRestore()
  {
    const char* current = textdomain(nullptr);
    mSaved              = current ? current : "messages";
  }

  ~TextDomainRestore()
  {
    textdomain(mSaved.c_str());
  }

  TextDomainRestore(const TextDomainRestore&)            = delete;
  TextDomainRestore& operator=(const TextDomainRestore&) = delete;

private:
  std::string mSaved;
};

uint32_t gErrorLogCount = 0u;

void CountErrorLog(Dali::Integration::Log::DebugPriority priority, std::string& /* message */)
{
  if(priority == Dali::Integration::Log::ERROR)
  {
    ++gErrorLogCount;
  }
}

/**
 * Counts the error logs of this thread while it exists.
 */
struct ErrorLogCounter
{
  ErrorLogCounter()
  {
    gErrorLogCount = 0u;
    Dali::Integration::Log::InstallLogFunction(&CountErrorLog);
  }

  ~ErrorLogCounter()
  {
    Dali::Integration::Log::UninstallLogFunction();
  }
};

/**
 * Makes a file unreadable (mode 000) and restores its mode (0644).
 */
class UnreadableFile
{
public:
  explicit UnreadableFile(const std::string& path)
  : mPath(path),
    mChanged(chmod(path.c_str(), 0) == 0)
  {
  }

  ~UnreadableFile()
  {
    if(mChanged)
    {
      chmod(mPath.c_str(), 0644);
    }
  }

  UnreadableFile(const UnreadableFile&)            = delete;
  UnreadableFile& operator=(const UnreadableFile&) = delete;

  bool IsChanged() const
  {
    return mChanged;
  }

private:
  std::string mPath;
  bool        mChanged;
};

} // unnamed namespace

void utc_dali_translation_startup(void)
{
  test_return_value = TET_UNDEF;
}

void utc_dali_translation_cleanup(void)
{
  test_return_value = TET_PASS;
}

int UtcDaliTranslationMoCatalogLittleEndian(void)
{
  const auto catalog = MoCatalog::Create(BuildMo({{"Hello", "Annyeong"}, {"World", "Segye"}}, UTF8_HEADER));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), "Annyeong"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "World"), "Segye"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "Missing"), NOT_FOUND_RESULT, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationMoCatalogBigEndian(void)
{
  const auto catalog = MoCatalog::Create(BuildMo({{"Hello", "Annyeong"}, {"World", "Segye"}}, UTF8_HEADER, true));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), "Annyeong"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "World"), "Segye"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "Missing"), NOT_FOUND_RESULT, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationMoCatalogRevision(void)
{
  // Minor revision 1 has the 48-byte header with system-dependent string tables, which are ignored, like its hash table:
  // unlike with gettext, which needs a hash table of more than 2 entries there, the messages are found without one, and
  // whatever the hash table holds, here only empty entries.
  const std::vector<char> minorRevision = BuildMo({{"Hello", "Annyeong"}}, UTF8_HEADER, false, 0x00000001u);
  auto                    catalog       = MoCatalog::Create(minorRevision);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), "Annyeong"s, TEST_LOCATION);

  std::vector<char> withHashTable = minorRevision;
  AddHashTable(withHashTable, 3u);
  catalog = MoCatalog::Create(withHashTable);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), "Annyeong"s, TEST_LOCATION);

  std::vector<char> smallHashTable = minorRevision;
  AddHashTable(smallHashTable, 2u);
  catalog = MoCatalog::Create(smallHashTable);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), "Annyeong"s, TEST_LOCATION);

  std::vector<char> hashTablePastEnd = withHashTable;
  PutUint32(hashTablePastEnd, 24u, static_cast<uint32_t>(hashTablePastEnd.size() - 8u)); // 3 entries need 12 bytes
  catalog = MoCatalog::Create(hashTablePastEnd);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), "Annyeong"s, TEST_LOCATION);

  // Major revision 1 with minor revision 0.
  catalog = MoCatalog::Create(BuildMo({{"Hello", "Annyeong"}}, UTF8_HEADER, false, 0x00010000u));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), "Annyeong"s, TEST_LOCATION);

  // Major revision 2 is unknown.
  DALI_TEST_CHECK(!MoCatalog::Create(BuildMo({{"Hello", "Annyeong"}}, UTF8_HEADER, false, 0x00020000u)));

  // A minor revision without entries needs only the fixed header of 28 bytes too.
  std::vector<char> shortHeader = BuildMo({}, nullptr);
  DALI_TEST_EQUALS(shortHeader.size(), static_cast<std::size_t>(28u), TEST_LOCATION);
  PutUint32(shortHeader, 4u, 0x00000001u);
  catalog = MoCatalog::Create(shortHeader);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), NOT_FOUND_RESULT, TEST_LOCATION);

  // Revision 0 without entries is an empty catalog.
  catalog = MoCatalog::Create(BuildMo({}, nullptr));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), NOT_FOUND_RESULT, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationMoCatalogInvalidData(void)
{
  const std::vector<char> valid = BuildMo({{"Hello", "Annyeong"}}, UTF8_HEADER);
  const uint32_t          size  = static_cast<uint32_t>(valid.size());
  DALI_TEST_CHECK(MoCatalog::Create(valid));

  std::vector<char> data = valid;
  PutUint32(data, 0u, 0x12345678u);
  DALI_TEST_CHECK(!MoCatalog::Create(data));

  data = valid;
  data.resize(20u);
  DALI_TEST_CHECK(!MoCatalog::Create(data));

  data = valid;
  PutUint32(data, 12u, size); // The original table starts at the end
  DALI_TEST_CHECK(!MoCatalog::Create(data));

  data = valid;
  PutUint32(data, 16u, size); // The translation table starts at the end
  DALI_TEST_CHECK(!MoCatalog::Create(data));

  data = valid;
  PutUint32(data, 8u, 0x20000000u); // The descriptor table size would wrap in 32-bit arithmetic
  DALI_TEST_CHECK(!MoCatalog::Create(data));
  END_TEST;
}

int UtcDaliTranslationMoCatalogBrokenEntries(void)
{
  // The header, "Hello" and "World" in both tables, then the originals and the translations, each followed by a NUL.
  const std::vector<char> valid             = BuildMo({{"Hello", "Annyeong"}, {"World", "Segye"}}, UTF8_HEADER);
  const uint32_t          size              = static_cast<uint32_t>(valid.size());
  constexpr uint32_t      ORIGINAL_TABLE    = 28u;
  constexpr uint32_t      TRANSLATION_TABLE = 28u + 3u * 8u;
  DALI_TEST_CHECK(MoCatalog::Create(valid));

  // A message whose original or translation does not lie inside the file, followed by a NUL, is left out, and the other
  // messages are used; gettext would read past the file.
  std::vector<char> data = valid;
  PutUint32(data, TRANSLATION_TABLE + 8u + 4u, size); // The translation of "Hello" starts at the end
  auto catalog = MoCatalog::Create(data);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), NOT_FOUND_RESULT, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "World"), "Segye"s, TEST_LOCATION);

  data = valid;
  PutUint32(data, TRANSLATION_TABLE + 8u + 4u, UINT32_MAX); // Adding the length would wrap in 32 bits
  catalog = MoCatalog::Create(data);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), NOT_FOUND_RESULT, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "World"), "Segye"s, TEST_LOCATION);

  data = valid;
  PutUint32(data, ORIGINAL_TABLE + 16u, 1000u); // The original of "World" is longer than the file
  catalog = MoCatalog::Create(data);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), "Annyeong"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "World"), NOT_FOUND_RESULT, TEST_LOCATION);

  data        = valid;
  data.back() = 'x'; // The NUL after the last translation, of "World"
  catalog     = MoCatalog::Create(data);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), "Annyeong"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "World"), NOT_FOUND_RESULT, TEST_LOCATION);

  // A truncated file loses its last translation, of which gettext would return what is left.
  data = valid;
  data.resize(data.size() - 3u);
  catalog = MoCatalog::Create(data);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), "Annyeong"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "World"), NOT_FOUND_RESULT, TEST_LOCATION);

  // Without its header, the charset and the plural rule of the catalog are unknown, so no translation is used: neither
  // when the translation of "" does not lie inside the file, nor when an original does not and no "" is found, as that
  // original may be "".
  data = valid;
  PutUint32(data, TRANSLATION_TABLE + 4u, size); // The header starts at the end
  DALI_TEST_CHECK(!MoCatalog::Create(data));
  data = valid;
  PutUint32(data, ORIGINAL_TABLE + 4u, size); // The original of the header, "", starts at the end
  DALI_TEST_CHECK(!MoCatalog::Create(data));

  // Wherever the header is in the tables, also when the file does not sort them: here "c", "a", "b", then the header.
  const std::vector<char> unsorted = BuildMo({{"c", "C"}, {"a", "A"}, {"b", "B"}}, UTF8_HEADER, false, 0u, false);
  data                             = unsorted;
  PutUint32(data, 28u + 3u * 8u + 4u, static_cast<uint32_t>(data.size())); // The original of the header starts at the end
  DALI_TEST_CHECK(!MoCatalog::Create(data));

  // With "" found, an original that does not lie inside the file is not the header's, so its message alone is left out.
  data = unsorted;
  PutUint32(data, 28u + 4u, static_cast<uint32_t>(data.size())); // The original of "c", the first message, starts at the end
  catalog = MoCatalog::Create(data);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "c"), NOT_FOUND_RESULT, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "a"), "A"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "b"), "B"s, TEST_LOCATION);

  // The messages that are left are found, also when the file does not sort them.
  data = unsorted;
  PutUint32(data, 28u + 4u * 8u + 8u + 4u, static_cast<uint32_t>(data.size())); // The translation of "a" starts at the end
  catalog = MoCatalog::Create(data);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "a"), NOT_FOUND_RESULT, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "b"), "B"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "c"), "C"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationMoCatalogSmallFile(void)
{
  // Only the fixed header of 28 bytes is needed, so a catalog can be smaller than the 48 bytes that gettext requires.
  // Here "a" and its translation "b" take 44 bytes: the strings are in the offset of the hash table, which a catalog
  // without a hash table does not use.
  std::vector<char> data(44u, '\0');
  PutUint32(data, 0u, MO_MAGIC);
  PutUint32(data, 8u, 1u);   // One message
  PutUint32(data, 12u, 28u); // The original table
  PutUint32(data, 16u, 36u); // The translation table
  PutUint32(data, 28u, 1u);  // "a" at 24
  PutUint32(data, 32u, 24u);
  PutUint32(data, 36u, 1u); // "b" at 26
  PutUint32(data, 40u, 26u);
  data[24]     = 'a';
  data[26]     = 'b';
  auto catalog = MoCatalog::Create(data);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "a"), "b"s, TEST_LOCATION);

  // So can a catalog of a minor revision, whose header has more fields, for the system-dependent strings, which are not
  // read.
  PutUint32(data, 4u, 1u);
  catalog = MoCatalog::Create(data);
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "a"), "b"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationMoCatalogUnsorted(void)
{
  const auto catalog = MoCatalog::Create(BuildMo({{"b", "B"}, {"a", "A"}}, UTF8_HEADER, false, 0u, false));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "a"), "A"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "b"), "B"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationMoCatalogCharset(void)
{
  // Like gettext, a catalog in UTF-8, or with no charset name, is used as it is, without a check. So is a catalog with a
  // name that normalises to UTF-8, which glibc does not know.
  const char* const unconvertedHeaders[] = {
    "Content-Type: text/plain; charset=UTF-8\n",
    "Content-Type: text/plain; charset=utf8\n",
    "Content-Type: text/plain; charset=UTF8\n",
    "Content-Type: text/plain; charset=Utf-8\n",
    "Content-Type: text/plain; charset=UTF-8\r\n",
    "Content-Type: text/plain; charset=UTF-8//TRANSLIT\n",
    "Content-Type: text/plain; charset=iso-ir-193\n",
    "Content-Type: text/plain; charset=OSF05010001\n",
    "Content-Type: text/plain; charset=ISO-10646/UTF8/\n",
    "Content-Type: text/plain; charset=UTF_8\n",
    "Content-Type: text/plain; charset=U.T.F.8\n",
    "Content-Type: text/plain; charset=utf_8//TRANSLIT\n",
    "Content-Type: text/plain; charset=\n",
    "Project-Id-Version: test\n",
    nullptr};
  for(const char* header : unconvertedHeaders)
  {
    const auto catalog = MoCatalog::Create(BuildMo({{"Hello", "Annyeong"}, {"Bytes", "\xFF\xFE"}}, header));
    DALI_TEST_CHECK(catalog);
    DALI_TEST_EQUALS(FindText(*catalog, "Hello"), "Annyeong"s, TEST_LOCATION);
    DALI_TEST_EQUALS(FindText(*catalog, "Bytes"), "\xFF\xFE"s, TEST_LOCATION);
  }

  // Any other charset is converted, ASCII too, so that a byte outside ASCII leaves the message out, like with gettext.
  // Every name that normalises to one of glibc's names of ASCII is ASCII, also one that glibc does not know.
  const char* const asciiCharsets[] = {"US-ASCII", "ANSI_X3.4-1968", "us_ascii", "usascii", "Ascii//TRANSLIT"};
  for(const char* charset : asciiCharsets)
  {
    tet_printf("Charset: %s\n", charset);
    const auto asciiCatalog = MoCatalog::Create(BuildMo({{"Hello", "Annyeong"}, {"Bytes", "Caf\xC3\xA9"}}, CharsetHeader(charset).c_str()));
    DALI_TEST_CHECK(asciiCatalog);
    DALI_TEST_EQUALS(FindText(*asciiCatalog, "Hello"), "Annyeong"s, TEST_LOCATION);
    DALI_TEST_EQUALS(FindText(*asciiCatalog, "Bytes"), NOT_FOUND_RESULT, TEST_LOCATION);
  }
  auto catalog = MoCatalog::Create(BuildMo({{"Hello", "Caf\xE9"}}, CharsetHeader("ISO-8859-1").c_str()));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), "Caf\xC3\xA9"s, TEST_LOCATION);

  // A charset that iconv does not know leaves the whole catalog out, like with gettext, also a name close to one of
  // UTF-8 or ASCII that does not normalise to it.
  const char* const unknownCharsets[] = {"CHARSET", "FOO-8", "UTF-8/TRANSLIT", "UTF-8X", "ASCII-X"};
  for(const char* charset : unknownCharsets)
  {
    tet_printf("Charset: %s\n", charset);
    DALI_TEST_CHECK(!MoCatalog::Create(BuildMo({{"Hello", "Annyeong"}}, CharsetHeader(charset).c_str())));
  }
  END_TEST;
}

int UtcDaliTranslationMoCatalogConversion(void)
{
  // Like gettext, the translations are converted to UTF-8, the plural forms of a message together.
  const std::string header  = CharsetHeader("EUC-KR") + "Plural-Forms: nplurals=2; plural=n != 1;\n";
  auto              catalog = MoCatalog::Create(BuildMo({{"Hello", EUC_KR_GA},
                                                         {"one\0many"s, EUC_KR_GA + '\0' + EUC_KR_GAK},
                                                         {"Empty", ""},
                                                         {"Invalid", std::string(512u, 'A') + "\xFF\xFF"},
                                                         {"Incomplete", "A\xB0"},
                                                         {"bad\0bads"s, EUC_KR_GA + "\0\xFF\xFF"s}},
                                                        header.c_str()));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), UTF8_GA, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "one"), UTF8_GA, TEST_LOCATION);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 1u), UTF8_GA, TEST_LOCATION);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 2u), UTF8_GAK, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "Empty"), ""s, TEST_LOCATION);

  // A translation with an invalid or incomplete sequence is left out, and so is a message with such a plural form.
  DALI_TEST_EQUALS(FindText(*catalog, "Invalid"), NOT_FOUND_RESULT, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "Incomplete"), NOT_FOUND_RESULT, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "bad"), NOT_FOUND_RESULT, TEST_LOCATION);
  DALI_TEST_EQUALS(FindForm(*catalog, "bad", 1u), NOT_FOUND_RESULT, TEST_LOCATION);

  // The charset and the plural rule are read from the header as it is: a byte of the header that cannot be converted
  // changes nothing, and the charset ends at a space.
  const std::string noteHeader = CharsetHeader("EUC-KR") + "X-Note: \xFF\nPlural-Forms: nplurals=2; plural=n == 1;\n";
  catalog                      = MoCatalog::Create(BuildMo({{"one\0many"s, EUC_KR_GA + '\0' + EUC_KR_GAK}}, noteHeader.c_str()));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 1u), UTF8_GAK, TEST_LOCATION);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 2u), UTF8_GA, TEST_LOCATION);
  catalog = MoCatalog::Create(BuildMo({{"Hello", EUC_KR_GA}}, "Content-Type: text/plain; charset=EUC-KR more\n"));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Hello"), UTF8_GA, TEST_LOCATION);

  // The converted TIS-620 text spans multiple UTF-8 output chunks.
  const std::string thai(100u, '\xA1'); // U+0E01
  std::string       thaiUtf8;
  for(uint32_t i = 0u; i < 100u; ++i)
  {
    thaiUtf8 += "\xE0\xB8\x81";
  }
  catalog = MoCatalog::Create(BuildMo({{"Thai", thai}}, CharsetHeader("TIS-620").c_str()));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Thai"), thaiUtf8, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationMoCatalogWideCharsets(void)
{
  // A translation is converted without the NUL that follows it, so it is used in a charset of 16 or 32 bits and when it
  // ends in a shift state. gettext converts the NUL too, which fails there, and leaves such a translation out.
  const std::pair<const char*, std::string> translations[] = {
    {"UTF-16BE", "\xAC\x00"s},
    {"UTF-16LE", "\x00\xAC"s},
    {"UTF-16", "\xFE\xFF\xAC\x00"s}, // With a byte order mark
    {"UCS-2BE", "\xAC\x00"s},
    {"UTF-32BE", "\x00\x00\xAC\x00"s},
    {"ISO-2022-KR", "\x1B$)C\x0E\x30\x21"s}, // Ends after the shift to KS X 1001
  };
  for(const auto& [charset, translation] : translations)
  {
    tet_printf("Charset: %s\n", charset);
    const auto catalog = MoCatalog::Create(BuildMo({{"Hello", translation}}, CharsetHeader(charset).c_str()));
    DALI_TEST_CHECK(catalog);
    DALI_TEST_EQUALS(FindText(*catalog, "Hello"), UTF8_GA, TEST_LOCATION);
  }
  END_TEST;
}

int UtcDaliTranslationMoCatalogContextEntry(void)
{
  auto catalog = MoCatalog::Create(BuildMo({{"menu\004Open", "X"}, {"Open", "Y"}}, UTF8_HEADER));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Open"), "Y"s, TEST_LOCATION);

  catalog = MoCatalog::Create(BuildMo({{"menu\004Open", "X"}}, UTF8_HEADER));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "Open"), NOT_FOUND_RESULT, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationMoCatalogPluralEntry(void)
{
  auto catalog = MoCatalog::Create(BuildMo({{"one\0many"s, "F0\0F1"s}}, UTF8_HEADER));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindText(*catalog, "one"), "F0"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 1u), "F0"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 2u), "F1"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 0u), "F1"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindForm(*catalog, "many", 2u), NOT_FOUND_RESULT, TEST_LOCATION);

  // A plural lookup of a message without plural forms gives its only form.
  catalog = MoCatalog::Create(BuildMo({{"one", "S0"}}, UTF8_HEADER));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 2u), "S0"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationPluralRuleForms(void)
{
  struct Case
  {
    std::string                                        pluralForms;
    uint32_t                                           formCount;
    std::vector<std::pair<unsigned long, std::string>> expected;
  };
  const Case cases[] = {
    {RUSSIAN_RULE, 3u, {{1u, "F0"}, {2u, "F1"}, {5u, "F2"}, {11u, "F2"}, {21u, "F0"}, {22u, "F1"}, {25u, "F2"}, {111u, "F2"}, {112u, "F2"}}},
    {"nplurals=6; plural=n==0 ? 0 : n==1 ? 1 : n==2 ? 2 : n%100>=3 && n%100<=10 ? 3 : n%100>=11 ? 4 : 5;", 6u, {{0u, "F0"}, {1u, "F1"}, {2u, "F2"}, {3u, "F3"}, {11u, "F4"}, {100u, "F5"}, {103u, "F3"}, {111u, "F4"}}},
    {"nplurals=1; plural=0;", 1u, {{1u, "F0"}, {7u, "F0"}}},
    {"nplurals=2; plural=!n;", 2u, {{0u, "F1"}, {1u, "F0"}}},
    {"nplurals=2; plural=n>1 ;", 2u, {{0u, "F0"}, {1u, "F0"}, {2u, "F1"}}},
    {"nplurals=3; plural=(n*2+1-1)/2 <= 1 ? 0 : (n%3 == 0 || n > 100) && n != 999 ? 1 : 2;", 3u, {{0u, "F0"}, {1u, "F0"}, {2u, "F2"}, {3u, "F1"}, {4u, "F2"}, {101u, "F1"}, {999u, "F2"}}},
    {"nplurals=2; plural=n < 5 && n >= 2;", 2u, {{1u, "F0"}, {2u, "F1"}, {4u, "F1"}, {5u, "F0"}}},
    {"nplurals=3; plural=n==1 ? 0 : n==2 ? 1 : 2;", 3u, {{1u, "F0"}, {2u, "F1"}, {3u, "F2"}}},
    {"nplurals=3; plural=" + std::string(50u, '(') + "n" + std::string(50u, ')') + ";", 3u, {{0u, "F0"}, {1u, "F1"}, {2u, "F2"}}},
    // The index 100 is past nplurals, so the first form is used.
    {"nplurals=3; plural=" + SumOfOnes(100u) + ";", 3u, {{1u, "F0"}, {2u, "F0"}}},
    // Precedence and associativity of gettext's grammar.
    {"nplurals=3; plural=n-1-1;", 3u, {{2u, "F0"}, {3u, "F1"}, {4u, "F2"}}},
    {"nplurals=3; plural=!n+1;", 3u, {{0u, "F2"}, {1u, "F1"}}},
    {"nplurals=2; plural=n==1 || n==2 && n==3;", 2u, {{1u, "F1"}, {2u, "F0"}, {3u, "F0"}}},
    {"nplurals=2; plural=n<5<1;", 2u, {{3u, "F0"}, {7u, "F1"}}},
    {"nplurals=2; plural=n ? 0 : 0 || 1;", 2u, {{0u, "F1"}, {5u, "F0"}}},
    {"nplurals=3; plural=n>1 ? n>5 ? 2 : 1 : 0;", 3u, {{1u, "F0"}, {3u, "F1"}, {6u, "F2"}}},
  };
  for(const Case& item : cases)
  {
    tet_printf("Plural-Forms: %s\n", item.pluralForms.c_str());
    const auto catalog = MoCatalog::Create(BuildMo({{"one\0many"s, PluralForms(item.formCount)}}, PluralHeader(item.pluralForms).c_str()));
    DALI_TEST_CHECK(catalog);
    for(const auto& [quantity, form] : item.expected)
    {
      DALI_TEST_EQUALS(FindForm(*catalog, "one", quantity), form, TEST_LOCATION);
    }
  }
  END_TEST;
}

int UtcDaliTranslationPluralRuleInvalid(void)
{
  // Each header falls back to gettext's default rule, n != 1 with two forms.
  const std::string headers[] = {
    PluralHeader("nplurals=3; plural=n ==;"),
    PluralHeader("nplurals=x; plural=n!=1;"),
    PluralHeader("nplurals=x; plural=n==1;"),
    PluralHeader("nplurals=2;"),
    PluralHeader("plural=n!=1;"),
    PluralHeader("plural=n==1;"),
    PluralHeader("nplurals=3; plural=n=1;"),
    PluralHeader("nplurals=3; plural=n & 1;"),
    PluralHeader("nplurals=3; plural=n | 1;"),
    PluralHeader("nplurals=3; plural=n != 1 x;"),
    PluralHeader("nplurals=3; plural=n == 1 x;"),
    PluralHeader("nplurals=3; plural=n # 1;"),
    PluralHeader("nplurals=3; plural=(n;"),
    PluralHeader("nplurals=3; plural=n ? 0 1;"),
    PluralHeader("nplurals=3; plural=n ? 0;"),
    PluralHeader("nplurals=3; plural=n : 1;"),
    PluralHeader("nplurals=3; plural=n ? 0 : 1 : 2;"),
    PluralHeader("nplurals=3; plural=(n ? 0) : 1;"),
    PluralHeader("nplurals=3; plural=n);"),
    PluralHeader("nplurals=3; plural=();"),
    PluralHeader("nplurals=3; plural=;"),
    PluralHeader("nplurals=3; plural=!;"),
  };
  for(const std::string& header : headers)
  {
    tet_printf("Header: %s", header.c_str());
    const auto catalog = MoCatalog::Create(BuildMo({{"one\0many"s, PluralForms(3u)}}, header.c_str()));
    DALI_TEST_CHECK(catalog);
    DALI_TEST_EQUALS(FindForm(*catalog, "one", 1u), "F0"s, TEST_LOCATION);
    DALI_TEST_EQUALS(FindForm(*catalog, "one", 2u), "F1"s, TEST_LOCATION);
    DALI_TEST_EQUALS(FindForm(*catalog, "one", 0u), "F1"s, TEST_LOCATION);
  }
  END_TEST;
}

int UtcDaliTranslationPluralRuleDeepNesting(void)
{
  // Any nesting is evaluated, and so is a long chain of operators. gettext gives up on more than 9995 nested parentheses
  // or a few thousand nested operators, and then uses its default rule, n != 1.
  std::string nestedConditionals;
  std::string nestedSums;
  std::string longSum("n%3");
  for(uint32_t i = 0u; i < 10000u; ++i)
  {
    nestedConditionals += "n==1000 ? 0 : ";
    nestedSums += "0+(";
  }
  for(uint32_t i = 0u; i < 100000u; ++i)
  {
    longSum += "+0";
  }
  const std::string rules[] = {
    std::string(20000u, '(') + "n%3" + std::string(20000u, ')'),
    nestedConditionals + "n%3",
    nestedSums + "n%3" + std::string(10000u, ')'), // Keeps 10001 values at once
    longSum,
  };
  for(const std::string& rule : rules)
  {
    tet_printf("Rule of %u characters\n", static_cast<uint32_t>(rule.size()));
    const auto catalog = MoCatalog::Create(BuildMo({{"one\0many"s, PluralForms(3u)}}, PluralHeader("nplurals=3; plural=" + rule + ";").c_str()));
    DALI_TEST_CHECK(catalog);
    DALI_TEST_EQUALS(FindForm(*catalog, "one", 0u), "F0"s, TEST_LOCATION);
    DALI_TEST_EQUALS(FindForm(*catalog, "one", 1u), "F1"s, TEST_LOCATION);
    DALI_TEST_EQUALS(FindForm(*catalog, "one", 2u), "F2"s, TEST_LOCATION);
    DALI_TEST_EQUALS(FindForm(*catalog, "one", 4u), "F1"s, TEST_LOCATION);
  }

  // An even number of '!' gives 1 when n%3 is not 0.
  const auto notCatalog = MoCatalog::Create(BuildMo({{"one\0many"s, PluralForms(3u)}}, PluralHeader("nplurals=3; plural=" + std::string(20000u, '!') + "(n%3);").c_str()));
  DALI_TEST_CHECK(notCatalog);
  DALI_TEST_EQUALS(FindForm(*notCatalog, "one", 1u), "F1"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindForm(*notCatalog, "one", 2u), "F1"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindForm(*notCatalog, "one", 3u), "F0"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationPluralRuleLazyEvaluation(void)
{
  // Like gettext, ?: evaluates only the operand that its condition selects, and && and || evaluate their right operand
  // only when the left one does not decide, so an operand that would divide by zero but is not evaluated does not fail.
  struct Case
  {
    const char*                                        rule;
    std::vector<std::pair<unsigned long, std::string>> expected;
  };
  const Case cases[] = {
    {"n==0 ? 0 : 10/n", {{0u, "F0"}, {5u, "F2"}, {20u, "F0"}}},
    {"n!=0 && 10/n>1", {{0u, "F0"}, {2u, "F1"}, {20u, "F0"}}},
    {"n==0 || 10/n>1", {{0u, "F1"}, {2u, "F1"}, {20u, "F0"}}},
    {"n ? 10%n : 1", {{0u, "F1"}, {2u, "F0"}, {3u, "F1"}}},
    {"n==0 ? (n==0 ? 0 : 1/n) : (n==0 ? 1/n : 2)", {{0u, "F0"}, {1u, "F2"}}},
    {"n<3 || 10/(n-2)>1", {{2u, "F1"}, {3u, "F1"}, {20u, "F0"}}},
    {"n>2 && 10/(n-2)>1 && 1", {{2u, "F0"}, {3u, "F1"}, {20u, "F0"}}},
    // A division by zero that the evaluation reaches fails.
    {"n==0 ? 1/n : 0", {{0u, FAILED_RESULT}, {1u, "F0"}}},
  };
  for(const Case& item : cases)
  {
    tet_printf("Rule: %s\n", item.rule);
    const auto catalog = MoCatalog::Create(BuildMo({{"one\0many"s, PluralForms(3u)}}, PluralHeader("nplurals=3; plural="s + item.rule + ";").c_str()));
    DALI_TEST_CHECK(catalog);
    for(const auto& [quantity, form] : item.expected)
    {
      DALI_TEST_EQUALS(FindForm(*catalog, "one", quantity), form, TEST_LOCATION);
    }
  }
  END_TEST;
}

int UtcDaliTranslationPluralRuleIndexBounds(void)
{
  // An index of nplurals or more selects the first form.
  auto catalog = MoCatalog::Create(BuildMo({{"one\0many"s, PluralForms(2u)}}, PluralHeader("nplurals=2; plural=n==1 ? 0 : 5;").c_str()));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 2u), "F0"s, TEST_LOCATION);

  // So does an index past the last form of the message.
  catalog = MoCatalog::Create(BuildMo({{"one\0many"s, PluralForms(2u)}}, PluralHeader("nplurals=3; plural=n==1 ? 0 : 2;").c_str()));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 1u), "F0"s, TEST_LOCATION);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 2u), "F0"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationPluralRuleDivisionByZero(void)
{
  auto catalog = MoCatalog::Create(BuildMo({{"one\0many"s, PluralForms(2u)}}, PluralHeader("nplurals=2; plural=n/0;").c_str()));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 2u), FAILED_RESULT, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "one"), "F0"s, TEST_LOCATION);

  catalog = MoCatalog::Create(BuildMo({{"one\0many"s, PluralForms(2u)}}, PluralHeader("nplurals=2; plural=n%(n-n);").c_str()));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 2u), FAILED_RESULT, TEST_LOCATION);
  DALI_TEST_EQUALS(FindText(*catalog, "one"), "F0"s, TEST_LOCATION);

  // A division by zero in an operand fails the whole rule.
  const char* const failingRules[] = {"!(n/0)", "(n/0) || 1", "0 || n/0", "(n/0) && 1", "1 && n/0", "(n/0)+1", "(n/0) ? 0 : 1"};
  for(const char* rule : failingRules)
  {
    const std::string header = PluralHeader("nplurals=2; plural="s + rule + ";");
    tet_printf("Rule: %s\n", rule);
    unsigned long index = 0u;
    DALI_TEST_CHECK(!PluralRule::FromHeader(header.c_str()).Evaluate(2u, index));
    const auto ruleCatalog = MoCatalog::Create(BuildMo({{"one\0many"s, PluralForms(2u)}}, header.c_str()));
    DALI_TEST_CHECK(ruleCatalog);
    DALI_TEST_EQUALS(FindForm(*ruleCatalog, "one", 2u), FAILED_RESULT, TEST_LOCATION);
  }

  // An operand that || or && does not evaluate cannot fail.
  catalog = MoCatalog::Create(BuildMo({{"one\0many"s, PluralForms(2u)}}, PluralHeader("nplurals=2; plural=1 || n/0;").c_str()));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 2u), "F1"s, TEST_LOCATION);
  catalog = MoCatalog::Create(BuildMo({{"one\0many"s, PluralForms(2u)}}, PluralHeader("nplurals=2; plural=0 && n/0;").c_str()));
  DALI_TEST_CHECK(catalog);
  DALI_TEST_EQUALS(FindForm(*catalog, "one", 2u), "F0"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationCatalogNames(void)
{
  const std::string koKr = "ko_KR.UTF-8,ko_KR.utf8,ko_KR,ko.UTF-8,ko.utf8,ko";
  DALI_TEST_EQUALS(JoinNames(GetCatalogNames("ko_KR")), koKr, TEST_LOCATION);
  DALI_TEST_EQUALS(JoinNames(GetCatalogNames("ko_KR.UTF-8")), koKr, TEST_LOCATION);
  DALI_TEST_EQUALS(JoinNames(GetCatalogNames("ko")), "ko.UTF-8,ko.utf8,ko"s, TEST_LOCATION);
  DALI_TEST_EQUALS(JoinNames(GetCatalogNames("ko.utf8")), "ko.utf8,ko"s, TEST_LOCATION);
  DALI_TEST_EQUALS(JoinNames(GetCatalogNames("sr_RS.UTF-8@latin")),
                   "sr_RS.UTF-8@latin,sr_RS.utf8@latin,sr_RS@latin,sr.UTF-8@latin,sr.utf8@latin,sr@latin,"
                   "sr_RS.UTF-8,sr_RS.utf8,sr_RS,sr.UTF-8,sr.utf8,sr"s,
                   TEST_LOCATION);

  // Like app-core, ".UTF-8" goes before the modifier of a name without a codeset, so the names are those of
  // "sr_RS.UTF-8@latin", in the same order as gettext searches them. "C" and "POSIX" stay as they are.
  DALI_TEST_EQUALS(JoinNames(GetCatalogNames("sr_RS@latin")),
                   "sr_RS.UTF-8@latin,sr_RS.utf8@latin,sr_RS@latin,sr.UTF-8@latin,sr.utf8@latin,sr@latin,"
                   "sr_RS.UTF-8,sr_RS.utf8,sr_RS,sr.UTF-8,sr.utf8,sr"s,
                   TEST_LOCATION);
  DALI_TEST_EQUALS(JoinNames(GetCatalogNames("sr@latin")), "sr.UTF-8@latin,sr.utf8@latin,sr@latin,sr.UTF-8,sr.utf8,sr"s, TEST_LOCATION);
  DALI_TEST_EQUALS(JoinNames(GetCatalogNames("C")), "C"s, TEST_LOCATION);
  DALI_TEST_EQUALS(JoinNames(GetCatalogNames("POSIX")), "POSIX"s, TEST_LOCATION);
  DALI_TEST_EQUALS(JoinNames(GetCatalogNames("C@x")), "C.UTF-8@x,C.utf8@x,C@x,C.UTF-8,C.utf8,C"s, TEST_LOCATION);

  DALI_TEST_EQUALS(JoinNames(GetCatalogNames("de_DE.ISO-8859-1")), "de_DE.ISO-8859-1,de_DE.iso88591,de_DE,de.ISO-8859-1,de.iso88591,de"s, TEST_LOCATION);
  DALI_TEST_EQUALS(JoinNames(GetCatalogNames("xx.1234")), "xx.1234,xx.iso1234,xx"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextLanguageNames(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-language-names");
  DALI_TEST_CHECK(directory.Write(domain, "bound/ko_KR", BuildMo({{"Hello", "KO-KR-Hello"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write(domain, "bound/ko-KR", BuildMo({{"Hello", "KO-DASH-Hello"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write(domain, "bound/ko\\x", BuildMo({{"Hello", "KO-BACKSLASH-Hello"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write(domain, ".", BuildMo({{"Hello", "OUTSIDE-Hello"}}, UTF8_HEADER)));   // <root>/LC_MESSAGES
  DALI_TEST_CHECK(directory.Write(domain, "bound", BuildMo({{"Hello", "BOUND-Hello"}}, UTF8_HEADER))); // Reached only by an empty name
  bindtextdomain(domain.c_str(), (directory.GetRoot() + "/bound").c_str());

  // The Integration API sends equivalent spellings to the language-territory catalog.
  for(const char* name : {"ko_KR", "ko_KR.UTF-8", "ko_KR.utf8", "ko-KR", "KO-kr.uTf-8"})
  {
    DALI_TEST_EQUALS(GetText("Hello", domain, name), "KO-KR-Hello"s, TEST_LOCATION);
  }
  DALI_TEST_CHECK(directory.Write(domain, "bound/sr-Latn-RS", BuildMo({{"Hello", "SR-SCRIPT-Hello"}}, UTF8_HEADER)));
  DALI_TEST_EQUALS(GetText("Hello", domain, "sr-Latn-RS"), "SR-SCRIPT-Hello"s, TEST_LOCATION);
  DALI_TEST_CHECK(directory.Write(domain, "bound/de_DE.ISO-8859-1", BuildMo({{"Hello", "DE-EXPLICIT-CODESET"}}, UTF8_HEADER)));
  DALI_TEST_EQUALS(GetText("Hello", domain, "de-DE.ISO-8859-1"), "DE-EXPLICIT-CODESET"s, TEST_LOCATION);

  // A '\\' is an ordinary character of a directory name, except on Windows, where it separates directories too: here,
  // where these cases run, "ko\\x" is one directory.
  DALI_TEST_EQUALS(GetText("Hello", domain, "ko\\x"), "KO-BACKSLASH-Hello"s, TEST_LOCATION);

  // Other malformed names have no catalog, so the message is untranslated.
  const char* const malformedLanguages[] = {"ko:en", ".ko", "@x", "ko_KR_x"};
  for(const char* language : malformedLanguages)
  {
    tet_printf("Language: %s\n", language);
    DALI_TEST_EQUALS(GetText("Hello", domain, language), "Hello"s, TEST_LOCATION);
  }

  // A language that could take the path out of the bound directory gives the untranslated message: "../bound/ko_KR"
  // would reach the ko_KR catalog, and "..@x", whose names include "..", would reach <root>/LC_MESSAGES.
  DALI_TEST_EQUALS(JoinNames(GetCatalogNames("..@x")), "..@x,.iso@x,@x,..,.iso,"s, TEST_LOCATION);
  const std::string unsafeLanguages[] = {".", "..", "ko/x", "../bound/ko_KR", "..@x"};
  for(const std::string& language : unsafeLanguages)
  {
    tet_printf("Language: %s\n", language.c_str());
    DALI_TEST_EQUALS(GetText("Hello", domain, language), "Hello"s, TEST_LOCATION);
  }

  // A language ends at its first NUL, so this one is "ko_KR".
  const std::string nulLanguage("ko_KR\0x", 7u);
  DALI_TEST_EQUALS(GetText("Hello", domain, nulLanguage), "KO-KR-Hello"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextExplicitLanguage(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-explicit");
  DALI_TEST_CHECK(directory.Write(domain, "ko", BuildMo({{"Hello", "KO-Hello"}}, UTF8_HEADER)));
  BindDomain(domain, directory);

  DALI_TEST_EQUALS(GetText("Hello", domain, "ko_KR"), "KO-Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("Hello", domain, "ko"), "KO-Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("Hello", domain, "ko.UTF-8"), "KO-Hello"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextSearchOrder(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-order");
  DALI_TEST_CHECK(directory.Write(domain, "ko_KR.UTF-8", BuildMo({{"A", "1"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write(domain, "ko_KR.utf8", BuildMo({{"A", "ALT-1"}, {"E", "ALT-E"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write(domain, "ko_KR", BuildMo({{"A", "2"}, {"B", "2B"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write(domain, "ko", BuildMo({{"A", "3"}, {"B", "3B"}, {"C", "3C"}}, UTF8_HEADER)));
  BindDomain(domain, directory);

  // A message missing in a catalog is looked up in the less specific ones.
  DALI_TEST_EQUALS(GetText("A", domain, "ko_KR"), "1"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("B", domain, "ko_KR"), "2B"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("C", domain, "ko_KR"), "3C"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("D", domain, "ko_KR"), "D"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("A", domain, "ko_KR.UTF-8"), "1"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("A", domain, "ko_KR.utf8"), "1"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("E", domain, "ko_KR.UTF-8"), "ALT-E"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextModifierLanguage(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-modifier");
  DALI_TEST_CHECK(directory.Write(domain, "sr.UTF-8@latin", BuildMo({{"Hello", "SR-UTF8-LATIN-Hello"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write(domain, "sr_RS.UTF-8", BuildMo({{"Hello", "SR-RS-UTF8-Hello"}, {"World", "SR-RS-UTF8-World"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write(domain, "sr", BuildMo({{"Hello", "SR-Hello"}, {"World", "SR-World"}, {"Bye", "SR-Bye"}}, UTF8_HEADER)));
  BindDomain(domain, directory);

  // Like gettext with the locale "sr_RS.UTF-8@latin" that app-core creates for "sr_RS@latin": the catalogs of the names
  // with ".UTF-8" come first, so each message is found in the first of them that has it.
  DALI_TEST_EQUALS(GetText("Hello", domain, "sr_RS@latin"), "SR-UTF8-LATIN-Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("Hello", domain, "sr_RS.utf8@latin"), "SR-UTF8-LATIN-Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("World", domain, "sr_RS@latin"), "SR-RS-UTF8-World"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("Bye", domain, "sr_RS@latin"), "SR-Bye"s, TEST_LOCATION);

  // So does a name without a territory, as "sr.UTF-8@latin".
  DALI_TEST_EQUALS(GetText("Hello", domain, "sr@latin"), "SR-UTF8-LATIN-Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("World", domain, "sr@latin"), "SR-World"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextNotFound(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-not-found");
  BindDomain(domain, directory);

  DALI_TEST_EQUALS(GetText("Hello", domain, "fr_FR"), "Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("one", "many", 1u, domain, "fr"), "one"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("one", "many", 2u, domain, "fr"), "many"s, TEST_LOCATION);

  // A catalog name too long for the file system is absent, like for gettext. The directory of the
  // catalog exists, so opening it fails with ENAMETOOLONG rather than ENOENT.
  std::error_code error;
  std::filesystem::create_directories(directory.GetRoot() + "/ko/LC_MESSAGES", error);
  DALI_TEST_CHECK(!error);
  const std::string longDomain(300u, 'd');
  BindDomain(longDomain, directory);
  DALI_TEST_EQUALS(GetText("Hello", longDomain, "ko"), "Hello"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextEmptyLanguageUsesGettext(void)
{
  ApplicationLanguageGuard guard;
  LanguageEnvironmentGuard language("en_US");
  // gettext reads LANGUAGE only when LC_MESSAGES is not the C locale, which "C.<codeset>" is too from glibc 2.39. So an
  // installed locale is tried first, and the expected texts are those that gettext itself gives here.
  DALI_TEST_CHECK(setlocale(LC_MESSAGES, "en_US.UTF-8") || setlocale(LC_MESSAGES, "C.UTF-8") || setlocale(LC_MESSAGES, "C.utf8"));
  CatalogDirectory directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-application");
  const auto        header = PluralHeader("nplurals=2; plural=n != 1;");
  DALI_TEST_CHECK(directory.Write(domain, "en_US", BuildMo({{"Hello", "EN-Hello"}, {"one\0many"s, "EN-ONE\0EN-MANY"s}}, header.c_str())));
  DALI_TEST_CHECK(directory.Write(domain, "ko_KR", BuildMo({{"Hello", "KO-Hello"}, {"one\0many"s, "KO-ONE\0KO-MANY"s}}, header.c_str())));
  BindDomain(domain, directory);

  TextDomainRestore defaultDomain;
  textdomain(domain.c_str());
  const std::string gettextHello(dgettext(nullptr, "Hello"));
  const std::string gettextMany(dngettext(nullptr, "one", "many", 2u));
  tet_printf("gettext gives \"%s\" and \"%s\" under LC_MESSAGES \"%s\"\n", gettextHello.c_str(), gettextMany.c_str(), setlocale(LC_MESSAGES, nullptr));
  DALI_TEST_EQUALS(GetText("Hello", "", ""), gettextHello, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("one", "many", 2u, "", ""), gettextMany, TEST_LOCATION);

  // An explicit language is honored even when it matches the adaptor locale, which differs from LANGUAGE here.
  Dali::TextAbstraction::SetLocale("ko_KR.UTF-8");
  DALI_TEST_EQUALS(GetText("Hello", domain, "ko_KR.UTF-8"), "KO-Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("one", "many", 2u, domain, "ko-KR"), "KO-MANY"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("Hello", domain, ""), gettextHello, TEST_LOCATION);
  const char* languageAfterLookup = getenv("LANGUAGE");
  DALI_TEST_CHECK(languageAfterLookup && std::string_view(languageAfterLookup) == "en_US");
  END_TEST;
}

int UtcDaliTranslationGetTextApplicationLanguageChange(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-application-change");
  DALI_TEST_CHECK(directory.Write(domain, "en_US", BuildMo({{"Hello", "EN-Hello"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write(domain, "ko_KR", BuildMo({{"Hello", "KO-KR-Hello"}}, UTF8_HEADER)));
  BindDomain(domain, directory);
  DALI_TEST_EQUALS(Dali::Integration::LocaleContext::GetLocaleName(), "en_US"s, TEST_LOCATION);

  // LC_MESSAGES is "C", but explicit requests use their catalogs even when they match the adaptor locale.
  DALI_TEST_EQUALS(GetText("Hello", domain, "ko_KR"), "KO-KR-Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("Hello", domain, "en_US"), "EN-Hello"s, TEST_LOCATION);

  // The application language becomes ko_KR; the guard restores it at the end.
  Dali::TextAbstraction::SetLocale("ko_KR.UTF-8");
  DALI_TEST_EQUALS(Dali::Integration::LocaleContext::GetLocaleName(), "ko_KR"s, TEST_LOCATION);

  DALI_TEST_EQUALS(GetText("Hello", domain, "ko_KR"), "KO-KR-Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("Hello", domain, "en_US"), "EN-Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("Hello", domain, ""), "Hello"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextSkipsUnusableCatalog(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-skip");

  std::vector<char> badMagic = BuildMo({{"Hello", "BAD-Hello"}}, UTF8_HEADER);
  PutUint32(badMagic, 0u, 0x12345678u);
  DALI_TEST_CHECK(directory.Write(domain, "ko_KR", badMagic));
  DALI_TEST_CHECK(directory.Write(domain, "ko", BuildMo({{"Hello", "KO-Hello"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write(domain, "de_DE", BuildMo({{"Hello", "DE-DE-Hello"}}, CharsetHeader("FOO-8").c_str())));
  DALI_TEST_CHECK(directory.Write(domain, "de", BuildMo({{"Hello", "DE-Hello"}}, UTF8_HEADER)));
  std::error_code error;
  std::filesystem::create_directories(directory.GetPath(domain, "it_IT"), error); // A directory instead of a file
  DALI_TEST_CHECK(!error);
  DALI_TEST_CHECK(directory.Write(domain, "it", BuildMo({{"Hello", "IT-Hello"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write(domain, "ja", badMagic));
  DALI_TEST_CHECK(directory.Write(domain, "fr", BuildMo({{"Hello", "FR-Hello"}}, CharsetHeader("FOO-8").c_str())));
  BindDomain(domain, directory);

  // Like gettext, an invalid catalog, a catalog of a charset that iconv does not know, and a directory are skipped:
  // the less specific catalog gives the translation.
  const std::pair<const char*, const char*> skippedCatalogs[] = {{"ko_KR", "KO-Hello"}, {"de_DE", "DE-Hello"}, {"it_IT", "IT-Hello"}};
  for(const auto& [language, translation] : skippedCatalogs)
  {
    tet_printf("Language: %s\n", language);
    DALI_TEST_EQUALS(GetText("Hello", domain, language), std::string(translation), TEST_LOCATION);
  }

  // Without another catalog, the message is not translated.
  const char* const unusableLanguages[] = {"ja", "fr"};
  for(const char* language : unusableLanguages)
  {
    tet_printf("Language: %s\n", language);
    DALI_TEST_EQUALS(GetText("Hello", domain, language), "Hello"s, TEST_LOCATION);
    DALI_TEST_EQUALS(GetPluralText("one", "many", 2u, domain, language), "many"s, TEST_LOCATION);
  }

  // A catalog without the message, before an invalid one, leaves the message untranslated.
  const std::string chainDomain("utc-translation-skip-chain");
  DALI_TEST_CHECK(directory.Write(chainDomain, "ko_KR", BuildMo({{"Other", "KO-KR-Other"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write(chainDomain, "ko", badMagic));
  BindDomain(chainDomain, directory);
  DALI_TEST_EQUALS(GetText("Hello", chainDomain, "ko_KR"), "Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("Other", chainDomain, "ko_KR"), "KO-KR-Other"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextLargeCatalog(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-large");
  DALI_TEST_CHECK(directory.Write(domain, "ja", BuildMo({{"Hello", "JA-Hello"}}, UTF8_HEADER)));
  std::error_code error;
  std::filesystem::resize_file(directory.GetPath(domain, "ja"), 33u * 1024u * 1024u, error); // 33 MiB, zeros after the strings
  DALI_TEST_CHECK(!error);
  BindDomain(domain, directory);

  // Like gettext, a catalog is read whatever its size.
  DALI_TEST_EQUALS(GetText("Hello", domain, "ja"), "JA-Hello"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextUnsafeDomain(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());

  // gettext would open <root>/ko/LC_MESSAGES/x/t.mo for the domain "x/t", and <root>/ko/t.mo for "../t". A domain with a
  // '/' has no catalog, so that no path leaves the bound directory: the message is not translated.
  std::error_code error;
  std::filesystem::create_directories(directory.GetRoot() + "/ko/LC_MESSAGES/x", error);
  DALI_TEST_CHECK(!error);
  DALI_TEST_CHECK(directory.Write("x/t", "ko", BuildMo({{"Hello", "X-T-Hello"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write("../t", "ko", BuildMo({{"Hello", "UP-T-Hello"}}, UTF8_HEADER)));
  const char* const unsafeDomains[] = {"x/t", "../t"};
  for(const char* unsafeDomain : unsafeDomains)
  {
    tet_printf("Domain: %s\n", unsafeDomain);
    BindDomain(unsafeDomain, directory);
    DALI_TEST_EQUALS(GetText("Hello", unsafeDomain, "ko"), "Hello"s, TEST_LOCATION);
    DALI_TEST_EQUALS(GetPluralText("one", "many", 2u, unsafeDomain, "ko"), "many"s, TEST_LOCATION);
  }

  // With ".mo" added, the domains "." and ".." are file names, "..mo" and "...mo", which gettext reads too. So is "x\\t",
  // whose file is "x\\t.mo": a '\\' is an ordinary character of a file name, except on Windows, where it separates
  // directories too and such a domain has no catalog.
  DALI_TEST_CHECK(directory.Write(".", "ko", BuildMo({{"Hello", "DOT-Hello"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write("..", "ko", BuildMo({{"Hello", "DOT-DOT-Hello"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write("x\\t", "ko", BuildMo({{"Hello", "BACKSLASH-Hello"}}, UTF8_HEADER)));
  const std::pair<const char*, const char*> fileDomains[] = {{".", "DOT-Hello"}, {"..", "DOT-DOT-Hello"}, {"x\\t", "BACKSLASH-Hello"}};
  for(const auto& [fileDomain, translation] : fileDomains)
  {
    tet_printf("Domain: %s\n", fileDomain);
    BindDomain(fileDomain, directory);
    DALI_TEST_EQUALS(GetText("Hello", fileDomain, "ko"), std::string(translation), TEST_LOCATION);
  }
  END_TEST;
}

int UtcDaliTranslationGetTextConvertedCatalog(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-converted");
  const std::string eucKrHeader = CharsetHeader("EUC-KR") + "Plural-Forms: nplurals=2; plural=n != 1;\n";
  DALI_TEST_CHECK(directory.Write(domain, "ko", BuildMo({{"Hello", EUC_KR_GA}, {"one\0many"s, EUC_KR_GA + '\0' + EUC_KR_GAK}, {"Invalid", "\xFF\xFF"}}, eucKrHeader.c_str())));
  BindDomain(domain, directory);

  // Like gettext, a catalog that is not UTF-8 is converted to UTF-8.
  DALI_TEST_EQUALS(GetText("Hello", domain, "ko"), UTF8_GA, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("one", "many", 1u, domain, "ko"), UTF8_GA, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("one", "many", 2u, domain, "ko"), UTF8_GAK, TEST_LOCATION);

  // A translation that cannot be converted is not used: without another catalog, the message is not translated.
  DALI_TEST_EQUALS(GetText("Invalid", domain, "ko"), "Invalid"s, TEST_LOCATION);

  // With another catalog, that one gives the translation, while the catalog that cannot convert it still gives the others.
  const std::string fallbackDomain("utc-translation-converted-fallback");
  DALI_TEST_CHECK(directory.Write(fallbackDomain, "ko_KR", BuildMo({{"Hello", "\xFF\xFF"}, {"World", EUC_KR_GA}}, eucKrHeader.c_str())));
  DALI_TEST_CHECK(directory.Write(fallbackDomain, "ko", BuildMo({{"Hello", "KO-Hello"}}, UTF8_HEADER)));
  BindDomain(fallbackDomain, directory);
  DALI_TEST_EQUALS(GetText("Hello", fallbackDomain, "ko_KR"), "KO-Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("World", fallbackDomain, "ko_KR"), UTF8_GA, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetPluralTextDivisionByZero(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-division");
  const std::string divisionByZero = PluralHeader("nplurals=2; plural=n/0;");
  DALI_TEST_CHECK(directory.Write(domain, "ru_RU", BuildMo({{"one\0many"s, "R0\0R1"s}}, divisionByZero.c_str())));
  DALI_TEST_CHECK(directory.Write(domain, "ru", BuildMo({{"one\0many"s, PluralForms(2u)}}, PluralHeader("nplurals=2; plural=n != 1;").c_str())));
  DALI_TEST_CHECK(directory.Write(domain, "uk", BuildMo({{"one\0many"s, "U0\0U1"s}}, divisionByZero.c_str())));
  BindDomain(domain, directory);

  // gettext would raise SIGFPE. The plural forms of such a catalog are skipped: the less specific catalog gives them.
  const std::string many("many");
  DALI_TEST_EQUALS(GetPluralText("one", many, 1u, domain, "ru_RU"), "F0"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("one", many, 2u, domain, "ru_RU"), "F1"s, TEST_LOCATION);

  // A singular lookup does not evaluate the rule, so it gives the first form, like gettext.
  DALI_TEST_EQUALS(GetText("one", domain, "ru_RU"), "R0"s, TEST_LOCATION);

  // Without another catalog, the message is not translated.
  DALI_TEST_EQUALS(GetPluralText("one", many, 1u, domain, "uk"), "one"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("one", many, 2u, domain, "uk"), "many"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextEmptyIds(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-empty");
  DALI_TEST_CHECK(directory.Write(domain, "ko", BuildMo({{"Hello", "KO-Hello"}}, UTF8_HEADER)));
  BindDomain(domain, directory);

  // Not the catalog header, which is the translation of "".
  DALI_TEST_EQUALS(GetText("", domain, "ko"), ""s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("", domain, ""), ""s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("", "many", 2u, domain, "ko"), ""s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("one", "", 2u, domain, "ko"), ""s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextEndsStringsAtNul(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-nul");
  DALI_TEST_CHECK(directory.Write(domain, "ko_KR", BuildMo({{"Hello", "KO-KR-Hello"}, {"one\0many"s, "KO-ONE\0KO-MANY"s}}, PluralHeader("nplurals=2; plural=n != 1;").c_str())));
  BindDomain(domain, directory);

  // Like gettext and app-core, which take C strings, every string ends at its first NUL.
  const std::string tail("\0x", 2u);
  DALI_TEST_EQUALS(GetText("Hello" + tail, domain + tail, "ko_KR" + tail), "KO-KR-Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("one" + tail, "many" + tail, 1u, domain + tail, "ko_KR" + tail), "KO-ONE"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("one" + tail, "many" + tail, 2u, domain + tail, "ko_KR" + tail), "KO-MANY"s, TEST_LOCATION);

  // So does the untranslated message.
  DALI_TEST_EQUALS(GetText("Bye" + tail, domain, "ko_KR"), "Bye"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("x" + tail, "xs" + tail, 1u, domain, "ko_KR"), "x"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("x" + tail, "xs" + tail, 2u, domain, "ko_KR"), "xs"s, TEST_LOCATION);

  // An ID that starts with a NUL is empty.
  DALI_TEST_EQUALS(GetText(tail + "Hello", domain, "ko_KR"), ""s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("one", tail + "many", 2u, domain, "ko_KR"), ""s, TEST_LOCATION);

  {
    // A language that starts with a NUL is empty, so the application language is used. The backend, which logs a
    // language with a NUL, is not asked.
    ErrorLogCounter counter;
    DALI_TEST_EQUALS(GetText("Hello", domain, tail + "ko_KR"), "Hello"s, TEST_LOCATION);
    DALI_TEST_EQUALS(GetPluralText("one", "many", 2u, domain, tail + "ko_KR"), "many"s, TEST_LOCATION);
    DALI_TEST_EQUALS(gErrorLogCount, 0u, TEST_LOCATION);
  }

  END_TEST;
}

int UtcDaliTranslationGetTextDefaultDomain(void)
{
  ApplicationLanguageGuard guard;
  TextDomainRestore        textDomainRestore;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-default-domain");
  DALI_TEST_CHECK(directory.Write(domain, "ko", BuildMo({{"Hello", "KO-Hello"}}, UTF8_HEADER)));
  BindDomain(domain, directory);
  textdomain(domain.c_str());

  DALI_TEST_EQUALS(GetText("Hello", "", "ko"), "KO-Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("Hello", "", ""), "Hello"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextOffMainThread(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-thread");
  DALI_TEST_CHECK(directory.Write(domain, "ko", BuildMo({{"Hello", "KO-Hello"}}, UTF8_HEADER)));
  BindDomain(domain, directory);

  // The thread does not choose how a message is translated: from another thread, the .mo files are read too.
  std::string threadText;
  std::thread worker([&threadText, &domain]()
  { threadText = GetText("Hello", domain, "ko"); });
  worker.join();
  DALI_TEST_EQUALS(threadText, "KO-Hello"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetText("Hello", domain, "ko"), "KO-Hello"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetPluralTextExplicitLanguage(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-plural");
  DALI_TEST_CHECK(directory.Write(domain, "ru", BuildMo({{"file\0files"s, PluralForms(3u)}}, PluralHeader(RUSSIAN_RULE).c_str())));
  BindDomain(domain, directory);

  DALI_TEST_EQUALS(GetPluralText("file", "files", 1u, domain, "ru"), "F0"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("file", "files", 2u, domain, "ru"), "F1"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("file", "files", 5u, domain, "ru"), "F2"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("file", "files", 21u, domain, "ru"), "F0"s, TEST_LOCATION);

  // Without a translation, the ID that the quantity selects.
  DALI_TEST_EQUALS(GetPluralText("x", "xs", 1u, domain, "ru"), "x"s, TEST_LOCATION);
  DALI_TEST_EQUALS(GetPluralText("x", "xs", 5u, domain, "ru"), "xs"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextCache(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         first;
  CatalogDirectory         second;
  DALI_TEST_CHECK(!first.GetRoot().empty() && !second.GetRoot().empty());
  const std::string domain("utc-translation-cache");
  DALI_TEST_CHECK(first.Write(domain, "ko", BuildMo({{"Hello", "v1"}}, UTF8_HEADER)));
  BindDomain(domain, first);
  DALI_TEST_EQUALS(GetText("Hello", domain, "ko"), "v1"s, TEST_LOCATION);

  // A loaded catalog is not read again.
  DALI_TEST_CHECK(first.Write(domain, "ko", BuildMo({{"Hello", "v2"}}, UTF8_HEADER)));
  DALI_TEST_EQUALS(GetText("Hello", domain, "ko"), "v1"s, TEST_LOCATION);

  // Rebinding the domain changes the paths.
  DALI_TEST_CHECK(second.Write(domain, "ko", BuildMo({{"Hello", "v3"}}, UTF8_HEADER)));
  BindDomain(domain, second);
  DALI_TEST_EQUALS(GetText("Hello", domain, "ko"), "v3"s, TEST_LOCATION);

  // 522 missing files (6 names for each of 87 domains) overflow the 512 entries for missing and invalid
  // files, which are cleared; the loaded catalogs stay, so the rewritten file is still not read.
  for(uint32_t i = 0u; i < 87u; ++i)
  {
    const std::string unusedDomain = "utc-translation-cache-unused-" + std::to_string(i);
    BindDomain(unusedDomain, second);
    DALI_TEST_EQUALS(GetText("Hello", unusedDomain, "ko_KR"), "Hello"s, TEST_LOCATION);
  }
  BindDomain(domain, first);
  DALI_TEST_EQUALS(GetText("Hello", domain, "ko"), "v1"s, TEST_LOCATION);

  // 32 more loaded catalogs overflow the 32 entries for loaded catalogs, which are cleared,
  // so the rewritten file is read again.
  for(uint32_t i = 0u; i < 32u; ++i)
  {
    const std::string loadedDomain = "utc-translation-cache-loaded-" + std::to_string(i);
    DALI_TEST_CHECK(second.Write(loadedDomain, "ko", BuildMo({{"Hello", "loaded"}}, UTF8_HEADER)));
    BindDomain(loadedDomain, second);
    DALI_TEST_EQUALS(GetText("Hello", loadedDomain, "ko"), "loaded"s, TEST_LOCATION);
  }
  DALI_TEST_EQUALS(GetText("Hello", domain, "ko"), "v2"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextCacheManyLanguages(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-cache-languages");
  const char* const languages[] = {"aa_AA", "bb_BB", "cc_CC", "dd_DD", "ee_EE", "ff_FF"};
  const auto        writeAll    = [&directory, &domain, &languages](const std::string& version)
  {
    bool written = true;
    for(const char* name : languages)
    {
      const std::string base(name, 2u);
      written = directory.Write(domain, base, BuildMo({{"Hello", version + "-" + base}}, UTF8_HEADER)) && written;
    }
    return written;
  };
  DALI_TEST_CHECK(writeAll("v1"));
  BindDomain(domain, directory);
  for(const char* language : languages)
  {
    DALI_TEST_EQUALS(GetText("Hello", domain, language), "v1-" + std::string(language, 2u), TEST_LOCATION);
  }

  // Each language misses five candidate names before its catalog; those entries do not evict the catalogs,
  // so the rewritten files are not read.
  DALI_TEST_CHECK(writeAll("v2"));
  for(const char* language : languages)
  {
    DALI_TEST_EQUALS(GetText("Hello", domain, language), "v1-" + std::string(language, 2u), TEST_LOCATION);
  }
  END_TEST;
}

int UtcDaliTranslationGetTextUnreadableCatalog(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-unreadable");
  DALI_TEST_CHECK(directory.Write(domain, "ko", BuildMo({{"Hello", "KO-Hello"}}, UTF8_HEADER)));
  BindDomain(domain, directory);

  // A link to itself exists but cannot be opened, also by root.
  const std::string loopPath = directory.GetPath(domain, "ko_KR");
  std::error_code   error;
  std::filesystem::create_directories(directory.GetRoot() + "/ko_KR/LC_MESSAGES", error);
  std::filesystem::create_symlink(loopPath, loopPath, error);
  DALI_TEST_CHECK(!error);
  {
    ErrorLogCounter counter;
    const uint32_t  logged = Dali::Integration::Log::IsLogDisabled() ? 0u : 1u;

    // Like gettext, a catalog that exists but cannot be opened is skipped: the less specific catalog gives the
    // translation. It is tried at each lookup, and logged once.
    DALI_TEST_EQUALS(GetText("Hello", domain, "ko_KR"), "KO-Hello"s, TEST_LOCATION);
    DALI_TEST_EQUALS(gErrorLogCount, logged * 1u, TEST_LOCATION);
  }

  // Unlike gettext, which does not open it again, it is used once it is a catalog that can be read.
  std::filesystem::remove(loopPath, error);
  DALI_TEST_CHECK(!error);
  DALI_TEST_CHECK(directory.Write(domain, "ko_KR", BuildMo({{"Hello", "KO-KR-Hello"}}, UTF8_HEADER)));
  DALI_TEST_EQUALS(GetText("Hello", domain, "ko_KR"), "KO-KR-Hello"s, TEST_LOCATION);

  // So is a catalog that cannot be read for lack of permission; until then, without another catalog, the message is not
  // translated.
  DALI_TEST_CHECK(directory.Write(domain, "ja", BuildMo({{"Hello", "JA-Hello"}}, UTF8_HEADER)));
  const std::string jaPath = directory.GetPath(domain, "ja");
  {
    UnreadableFile unreadable(jaPath);
    DALI_TEST_CHECK(unreadable.IsChanged());
    if(access(jaPath.c_str(), R_OK) == 0)
    {
      tet_printf("Note: %s is still readable (running as root?), so the unreadable-catalog check is skipped\n", jaPath.c_str());
    }
    else
    {
      DALI_TEST_EQUALS(GetText("Hello", domain, "ja"), "Hello"s, TEST_LOCATION);
    }
  }
  DALI_TEST_EQUALS(GetText("Hello", domain, "ja"), "JA-Hello"s, TEST_LOCATION);

  // A catalog that does not exist leaves the message untranslated too.
  DALI_TEST_EQUALS(GetText("Hello", domain, "fr"), "Hello"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextLinkedCatalog(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-linked");
  DALI_TEST_CHECK(directory.Write(domain, "ko", BuildMo({{"Hello", "KO-Hello"}}, UTF8_HEADER)));
  DALI_TEST_CHECK(directory.Write(domain, "target", BuildMo({{"Hello", "JA-Hello"}}, UTF8_HEADER)));
  BindDomain(domain, directory);

  std::error_code error;
  std::filesystem::create_directories(directory.GetRoot() + "/ko_KR/LC_MESSAGES", error);
  std::filesystem::create_symlink("/dev/null", directory.GetPath(domain, "ko_KR"), error);
  DALI_TEST_CHECK(!error);
  std::filesystem::create_directories(directory.GetRoot() + "/ja/LC_MESSAGES", error);
  std::filesystem::create_symlink(directory.GetPath(domain, "target"), directory.GetPath(domain, "ja"), error);
  DALI_TEST_CHECK(!error);

  {
    // A link to a special file is skipped and logged once.
    ErrorLogCounter counter;
    const uint32_t  logged = Dali::Integration::Log::IsLogDisabled() ? 0u : 1u;
    DALI_TEST_EQUALS(GetText("Hello", domain, "ko_KR"), "KO-Hello"s, TEST_LOCATION);
    DALI_TEST_EQUALS(gErrorLogCount, logged * 1u, TEST_LOCATION);
  }

  // A link to a catalog is read as that catalog.
  DALI_TEST_EQUALS(GetText("Hello", domain, "ja"), "JA-Hello"s, TEST_LOCATION);
  END_TEST;
}

int UtcDaliTranslationGetTextCLocale(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-c-locale");
  DALI_TEST_CHECK(directory.Write(domain, "C", BuildMo({{"Hello", "C-Hello"}}, UTF8_HEADER)));
  BindDomain(domain, directory);

  // As on Tizen, "C" and "POSIX" give the untranslated message, also with a codeset or a modifier.
  const char* const languages[] = {"C", "POSIX", "C.UTF-8", "C.utf8", "C@x", "POSIX.UTF-8"};
  for(const char* language : languages)
  {
    tet_printf("Language: %s\n", language);
    DALI_TEST_EQUALS(GetText("Hello", domain, language), "Hello"s, TEST_LOCATION);
  }

  // A name with a territory is looked up like any other, as gettext does, so its less specific names reach "C".
  const char* const territoryLanguages[] = {"C_US", "C_US.UTF-8"};
  for(const char* language : territoryLanguages)
  {
    tet_printf("Language: %s\n", language);
    DALI_TEST_EQUALS(GetText("Hello", domain, language), "C-Hello"s, TEST_LOCATION);
  }
  END_TEST;
}

int UtcDaliTranslationGetTextFailureLogging(void)
{
  ApplicationLanguageGuard guard;
  CatalogDirectory         directory;
  DALI_TEST_CHECK(!directory.GetRoot().empty());
  const std::string domain("utc-translation-logging");
  std::vector<char> badMagic = BuildMo({{"Hello", "KO-Hello"}}, UTF8_HEADER);
  PutUint32(badMagic, 0u, 0x12345678u);
  DALI_TEST_CHECK(directory.Write(domain, "ko", badMagic));
  DALI_TEST_CHECK(directory.Write(domain, "ru", BuildMo({{"one\0many"s, PluralForms(2u)}}, PluralHeader("nplurals=2; plural=n/0;").c_str())));
  BindDomain(domain, directory);

  ErrorLogCounter counter;
  // With DALI_LOG_DISABLE set, no log arrives at all.
  const uint32_t logged = Dali::Integration::Log::IsLogDisabled() ? 0u : 1u;

  // An unusable request logs when (domain, language) differs from the last pair logged, not once per text.
  GetText("Hello", domain, "ko/KR");
  GetText("Hello", domain, "ko/KR");
  GetText("World", domain, "ko/KR");
  DALI_TEST_EQUALS(gErrorLogCount, logged * 1u, TEST_LOCATION);
  GetText("Hello", domain, "ja/JP");
  DALI_TEST_EQUALS(gErrorLogCount, logged * 2u, TEST_LOCATION);
  GetText("Hello", "a/b", "ja/JP");
  DALI_TEST_EQUALS(gErrorLogCount, logged * 3u, TEST_LOCATION);
  GetText("Hello", domain, "ko/KR");
  DALI_TEST_EQUALS(gErrorLogCount, logged * 4u, TEST_LOCATION);

  // An invalid catalog logs when it is loaded; its state is cached.
  GetText("Hello", domain, "ko");
  GetText("World", domain, "ko");
  DALI_TEST_EQUALS(gErrorLogCount, logged * 5u, TEST_LOCATION);

  // A plural rule that divides by zero logs once for its catalog.
  DALI_TEST_EQUALS(GetPluralText("one", "many", 2u, domain, "ru"), "many"s, TEST_LOCATION);
  GetPluralText("one", "many", 5u, domain, "ru");
  GetPluralText("one", "many", 2u, domain, "ru");
  DALI_TEST_EQUALS(gErrorLogCount, logged * 6u, TEST_LOCATION);
  END_TEST;
}
