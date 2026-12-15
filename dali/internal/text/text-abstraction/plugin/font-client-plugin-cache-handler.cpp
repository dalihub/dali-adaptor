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

// CLASS HEADER
#include <dali/internal/text/text-abstraction/plugin/font-client-plugin-cache-handler.h>

// EXTERNAL INCLUDES
#include <dali/integration-api/debug.h>
#include <dali/integration-api/string-utils.h>
#include <fontconfig/fontconfig.h>
#include <algorithm>
#include <cstdlib>
#include <limits>
#include <memory>
#include <new>
#include <string_view>
#include <utility>

// Legacy fcfreetype.h does not declare C linkage.
extern "C" {
#include <fontconfig/fcfreetype.h>
}

// INTERNAL INCLUDES
#include <dali/devel-api/adaptor-framework/environment-variable.h>
#include <dali/devel-api/text-abstraction/shaping.h>
#include <dali/internal/system/common/environment-variables.h>
#include <dali/internal/text/text-abstraction/font-client-impl.h>
#include <dali/internal/text/text-abstraction/font-client-log.h>
#include <dali/internal/text/text-abstraction/plugin/font-client-plugin-impl.h>
#include <dali/internal/text/text-abstraction/plugin/font-client-utils.h>
#include <dali/public-api/adaptor-framework/image-loading.h>

#if defined(DEBUG_ENABLED)
extern Dali::Integration::Log::Filter* gFontClientLogFilter;

#define FONT_LOG_DESCRIPTION(fontDescription, prefix)                                                                            \
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, #prefix "  description; family : [%s]\n", fontDescription.family.c_str()); \
  DALI_LOG_INFO(gFontClientLogFilter, Debug::Verbose,                                                                            \
                "                 path : [%s]\n"                                                                                 \
                "                width : [%s]\n"                                                                                 \
                "               weight : [%s]\n"                                                                                 \
                "                slant : [%s]\n\n",                                                                              \
                fontDescription.path.c_str(),                                                                                    \
                FontWidth::Name[fontDescription.width],                                                                          \
                FontWeight::Name[fontDescription.weight],                                                                        \
                FontSlant::Name[fontDescription.slant])

#else

#define FONT_LOG_DESCRIPTION(fontDescription, prefix)

#endif

namespace
{
/**
 * @brief Maximum size of face size cache.
 */
constexpr std::size_t DEFAULT_FACE_SIZE_CACHE_MAX         = 256u;
constexpr std::size_t MINIMUM_SIZE_OF_FACE_SIZE_CACHE_MAX = 3u;

/**
 * @brief Maximum size of glyph cache per each font face.
 */
constexpr std::size_t DEFAULT_GLYPH_CACHE_MAX         = 128u;
constexpr std::size_t MINIMUM_SIZE_OF_GLYPH_CACHE_MAX = 3u;

constexpr std::size_t DEFAULT_DESCRIPTION_CACHE_MAX         = 1024u;
constexpr std::size_t MINIMUM_SIZE_OF_DESCRIPTION_CACHE_MAX = 3u;

/**
 * @brief Get maximum size of face size cache size from environment.
 * If not settuped, default as 256.
 * @note This value fixed when we call it first time.
 * @return The max size of face size cache.
 */
inline size_t GetMaxNumberOfFaceSizeCache()
{
  static auto numberString = Dali::EnvironmentVariable::GetEnvironmentVariable(DALI_ENV_MAX_NUMBER_OF_FACE_SIZE_CACHE);
  static auto number       = numberString ? std::strtoul(numberString, nullptr, 10) : DEFAULT_FACE_SIZE_CACHE_MAX;
  return (number < MINIMUM_SIZE_OF_FACE_SIZE_CACHE_MAX) ? MINIMUM_SIZE_OF_FACE_SIZE_CACHE_MAX : number;
}

/**
 * @brief Get maximum size of glyph cache size from environment.
 * If not settuped, default as 128.
 * @note This value fixed when we call it first time.
 * @return The max size of glyph cache.
 */
inline size_t GetMaxNumberOfGlyphCache()
{
  static auto numberString = Dali::EnvironmentVariable::GetEnvironmentVariable(DALI_ENV_MAX_NUMBER_OF_GLYPH_CACHE);
  static auto number       = numberString ? std::strtoul(numberString, nullptr, 10) : DEFAULT_GLYPH_CACHE_MAX;
  return (number < MINIMUM_SIZE_OF_GLYPH_CACHE_MAX) ? MINIMUM_SIZE_OF_GLYPH_CACHE_MAX : number;
}

inline size_t GetMaxNumberOfDescriptionCache()
{
  static auto numberString = Dali::EnvironmentVariable::GetEnvironmentVariable(DALI_ENV_MAX_NUMBER_OF_DESCRIPTION_CACHE);
  static auto number       = numberString ? std::strtoul(numberString, nullptr, 10) : DEFAULT_DESCRIPTION_CACHE_MAX;
  return (number < MINIMUM_SIZE_OF_DESCRIPTION_CACHE_MAX) ? MINIMUM_SIZE_OF_DESCRIPTION_CACHE_MAX : number;
}

} // namespace

namespace DALI_NAMESPACE::TextAbstraction::Internal
{
namespace
{
/**
 * @brief Free the resources allocated by the FcCharSet objects.
 *
 * @param[in] characterSets The vector of character sets.
 */
void DestroyCharacterSets(CharacterSetList& characterSets)
{
  for(auto& item : characterSets)
  {
    if(item)
    {
      FcCharSetDestroy(item);
    }
  }
}

/**
 * @brief Retrieves the fonts present in the platform.
 *
 * @note Need to call FcFontSetDestroy to free the allocated resources.
 * @param[in] fontConfig A handle to a FontConfig library instance.
 * @return A font fonfig data structure with the platform's fonts.
 */
_FcFontSet* GetFcFontSet(FcConfig* fontConfig)
{
  FcFontSet* fontset = nullptr;

  // create a new pattern.
  // a pattern holds a set of names, each name refers to a property of the font
  FcPattern* pattern = FcPatternCreate();

  if(nullptr != pattern)
  {
    // create an object set used to define which properties are to be returned in the patterns from FcFontList.
    FcObjectSet* objectSet = FcObjectSetCreate();

    if(nullptr != objectSet)
    {
      // build an object set from a list of property names
      FcObjectSetAdd(objectSet, FC_FILE);
      FcObjectSetAdd(objectSet, FC_FAMILY);
      FcObjectSetAdd(objectSet, FC_WIDTH);
      FcObjectSetAdd(objectSet, FC_WEIGHT);
      FcObjectSetAdd(objectSet, FC_SLANT);

      // get a list of fonts
      // creates patterns from those fonts containing only the objects in objectSet and returns the set of unique such patterns
      fontset = FcFontList(fontConfig, pattern, objectSet); // Creates a FcFontSet that needs to be destroyed by calling FcFontSetDestroy.

      // clear up the object set
      FcObjectSetDestroy(objectSet);
    }

    // clear up the pattern
    FcPatternDestroy(pattern);
  }

  return fontset;
}

// Preserve the public FontDescription contract while moving its members.
void SwapDescriptions(FontDescription& left, FontDescription& right) noexcept
{
  left.path.swap(right.path);
  left.family.swap(right.family);
  std::swap(left.width, right.width);
  std::swap(left.weight, right.weight);
  std::swap(left.slant, right.slant);
  std::swap(left.type, right.type);
}

void RegisterCustomFontDirectories(FcConfig* config, const FontPathList& customFontDirectories)
{
  for(const auto& path : customFontDirectories)
  {
    // Legacy records unsuccessful registrations too. A failed directory must
    // not make all other fonts unavailable in this configuration.
    if(!FcConfigAppFontAddDir(config, reinterpret_cast<const FcChar8*>(path.c_str())))
    {
      DALI_LOG_ERROR("Could not register custom font directory in font config: %s\n", path.c_str());
    }
  }
}

/**
 * @brief Loads the existing configuration with request-language substitution before its rules.
 * @param[in] customFontDirectories Registered application font directories.
 * @return An owned configuration, or null on failure.
 */
FcConfig* CreateFontConfig(const FontPathList& customFontDirectories)
{
#if FC_VERSION >= 21205
  // The explicit-language marker selects requests whose dali_language replaces
  // the entire lang (font matching) and namelang (localized names) preferences.
  // Register this rule first so platform rules see the requested language after
  // Fontconfig merges process defaults. System-default requests bypass this rule.
  static const FcChar8 normalization[] = R"XML(<?xml version="1.0"?>
<fontconfig><match target="pattern">
  <test name="dali_explicit_language" compare="eq"><bool>true</bool></test>
  <edit name="lang" mode="assign_replace"><name>dali_language</name></edit>
  <edit name="namelang" mode="assign_replace"><name>dali_language</name></edit>
</match></fontconfig>)XML";
#endif
  FcConfig* config = FcConfigCreate();
  if(!config)
  {
    return nullptr;
  }
  bool loaded =
#if FC_VERSION >= 21205
    FcConfigParseAndLoadFromMemory(config, normalization, FcTrue) &&
#endif
    FcConfigParseAndLoad(config, nullptr, FcTrue);
  RegisterCustomFontDirectories(config, customFontDirectories);
  if(!loaded || !FcConfigBuildFonts(config))
  {
    FcConfigDestroy(config);
    return nullptr;
  }
  return config;
}

} // namespace

FontClient::Plugin::CacheHandler::FallbackCandidate::~FallbackCandidate()
{
  if(characterSet)
  {
    FcCharSetDestroy(characterSet);
  }
}

FontClient::Plugin::CacheHandler::FallbackCandidate::FallbackCandidate(FallbackCandidate&& other) noexcept
{
  *this = std::move(other);
}

FontClient::Plugin::CacheHandler::FallbackCandidate&
FontClient::Plugin::CacheHandler::FallbackCandidate::operator=(FallbackCandidate&& other) noexcept
{
  SwapDescriptions(description, other.description);
  std::swap(characterSet, other.characterSet);
  std::swap(hash, other.hash);
  std::swap(references, other.references);
  std::swap(next, other.next);
  return *this;
}

FontClient::Plugin::CacheHandler::FontSelectionQuery::FontSelectionQuery(const FontDescription& description,
                                                                         const std::string&     requestLanguage)
: language(requestLanguage),
  family(description.family),
  width(description.width),
  weight(description.weight),
  slant(description.slant)
{
}

FontClient::Plugin::CacheHandler::FallbackCacheItem::FallbackCacheItem(const FontDescription& description,
                                                                       const std::string&     requestLanguage)
: query(description, requestLanguage)
{
}

FontClient::Plugin::CacheHandler::FallbackCacheItem::FallbackCacheItem(FallbackCacheItem&& other) noexcept
{
  *this = std::move(other);
}

FontClient::Plugin::CacheHandler::FallbackCacheItem&
FontClient::Plugin::CacheHandler::FallbackCacheItem::operator=(FallbackCacheItem&& other) noexcept
{
  std::swap(query, other.query);
  fallbackFonts.swap(other.fallbackFonts);
  return *this;
}

void FontClient::Plugin::CacheHandler::RehashFallbackCandidates(size_t bucketCount)
{
  // Allocation completes before any live chain is changed. No allocation occurs in the loop.
  std::vector<FallbackCandidateId> buckets(bucketCount, 0u);
  for(size_t index = 0u; index < mFallbackCandidates.size(); ++index)
  {
    auto& candidate = mFallbackCandidates[index];
    if(candidate.references)
    {
      auto& bucket   = buckets[candidate.hash & (bucketCount - 1u)];
      candidate.next = bucket;
      bucket         = static_cast<FallbackCandidateId>(index + 1u);
    }
  }
  mFallbackCandidateBuckets.swap(buckets);
}

FallbackCandidateId FontClient::Plugin::CacheHandler::RegisterFallbackCandidate(const char*           path,
                                                                                const char*           family,
                                                                                FontWidth::Type       width,
                                                                                FontWeight::Type      weight,
                                                                                FontSlant::Type       slant,
                                                                                FontDescription::Type type,
                                                                                FcCharSet*            characterSet)
{
  if(!characterSet)
  {
    return 0u;
  }
  // Hash borrowed strings, not temporary FontDescriptions. Coverage equality is only
  // needed after the complete description matches; pointer equality is a fast path.
  size_t hash = std::hash<std::string_view>{}(path);
  for(auto value : {std::hash<std::string_view>{}(family), size_t(width), size_t(weight), size_t(slant), size_t(type)})
  {
    hash ^= value + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
  }
  if(!mFallbackCandidateBuckets.empty())
  {
    for(auto id = mFallbackCandidateBuckets[hash & (mFallbackCandidateBuckets.size() - 1u)]; id; id = mFallbackCandidates[id - 1u].next)
    {
      auto&       candidate   = mFallbackCandidates[id - 1u];
      const auto& description = candidate.description;
      if(candidate.hash == hash && description.path == path && description.family == family &&
         description.width == width && description.weight == weight && description.slant == slant && description.type == type &&
         (candidate.characterSet == characterSet || FcCharSetEqual(candidate.characterSet, characterSet)))
      {
        if(candidate.references == std::numeric_limits<uint32_t>::max())
        {
          throw std::bad_alloc();
        }
        ++candidate.references;
        return id;
      }
    }
  }

  if(!mFreeFallbackCandidate && mFallbackCandidates.size() >= std::numeric_limits<FallbackCandidateId>::max())
  {
    throw std::bad_alloc();
  }
  if((size_t(mLiveFallbackCandidates) + 1u) * 4u > mFallbackCandidateBuckets.size() * 3u)
  {
    RehashFallbackCandidates(mFallbackCandidateBuckets.empty() ? 32u : mFallbackCandidateBuckets.size() * 2u);
  }
  FallbackCandidate candidate;
  candidate.description.path   = path;
  candidate.description.family = family;
  candidate.description.width  = width;
  candidate.description.weight = weight;
  candidate.description.slant  = slant;
  candidate.description.type   = type;
  candidate.characterSet       = FcCharSetCopy(characterSet);
  if(!candidate.characterSet)
  {
    return 0u;
  }
  candidate.hash         = hash;
  candidate.references   = 1u;
  auto& bucket           = mFallbackCandidateBuckets[hash & (mFallbackCandidateBuckets.size() - 1u)];
  candidate.next         = bucket;
  FallbackCandidateId id = mFreeFallbackCandidate;
  if(id)
  {
    auto& slot             = mFallbackCandidates[id - 1u];
    mFreeFallbackCandidate = slot.next;
    slot                   = std::move(candidate);
  }
  else
  {
    // The internal noexcept move transfers strings and the charset reference during growth.
    mFallbackCandidates.emplace_back(std::move(candidate));
    id = static_cast<FallbackCandidateId>(mFallbackCandidates.size());
  }
  bucket = id;
  ++mLiveFallbackCandidates;
  return id;
}

void FontClient::Plugin::CacheHandler::ReleaseFallbackCandidate(FallbackCandidateId id)
{
  auto& candidate = mFallbackCandidates[id - 1u];
  DALI_ASSERT_DEBUG(candidate.references != 0u);
  if(--candidate.references)
  {
    return;
  }
  auto* link = &mFallbackCandidateBuckets[candidate.hash & (mFallbackCandidateBuckets.size() - 1u)];
  while(*link != id)
  {
    link = &mFallbackCandidates[*link - 1u].next;
  }
  *link = candidate.next;
  FcCharSetDestroy(candidate.characterSet);
  candidate.characterSet = nullptr;
  // Clear must relinquish large string buffers; clear() alone would retain them in free slots.
  // Default strings and their swaps do not allocate; valid-list rollback cannot throw.
  FontDescription empty;
  SwapDescriptions(candidate.description, empty);
  candidate.next         = mFreeFallbackCandidate;
  mFreeFallbackCandidate = id;
  --mLiveFallbackCandidates;
}

void FontClient::Plugin::CacheHandler::ReleaseFallbackList(FallbackFontList& fonts) noexcept
{
  for(auto id : fonts)
  {
    ReleaseFallbackCandidate(id);
  }
  fonts.clear();
}

void FontClient::Plugin::CacheHandler::CopyDefaultFonts(FontList& fonts) const
{
  // As with the original FontList assignment, reuse the caller's vector and
  // string buffers. The output remains an independent copy of the descriptions.
  fonts.resize(mDefaultFonts.size());
  for(size_t index = 0u; index < mDefaultFonts.size(); ++index)
  {
    fonts[index] = mFallbackCandidates[mDefaultFonts[index] - 1u].description;
  }
}

bool FontClient::Plugin::CacheHandler::SetFontList(FcConfig*              config,
                                                   const FontDescription& description,
                                                   FallbackFontList&      fonts,
                                                   const std::string&     locale,
                                                   bool                   explicitLanguage)
{
  std::unique_ptr<FcPattern, decltype(&FcPatternDestroy)> pattern(
    CreateFontFamilyPattern(config, description, locale, explicitLanguage), &FcPatternDestroy);
  if(!pattern)
  {
    return false;
  }
  FcResult                                                result = FcResultMatch;
  std::unique_ptr<FcFontSet, decltype(&FcFontSetDestroy)> set(
    FcFontSort(config, pattern.get(), false, nullptr, &result), &FcFontSetDestroy);
  if(!set)
  {
    return false;
  }
  // After this reserve, recording an acquired reference cannot throw.
  fonts.reserve(fonts.size() + static_cast<FallbackFontList::size_type>(set->nfont));
  for(int index = 0; index < set->nfont; ++index)
  {
    FcPattern*     font            = set->fonts[index];
    int            faceIndex       = 0;
    const FcResult faceIndexResult = FcPatternGetInteger(font, FC_INDEX, 0, &faceIndex);
    // Skip known unsupported faces before their coverage enters the candidate pool.
    // Preserve legacy SystemDefault handling when the face index is unavailable.
    if((faceIndexResult == FcResultMatch && faceIndex != 0) ||
       (explicitLanguage && faceIndexResult != FcResultMatch))
    {
      continue;
    }
    FcChar8* path = nullptr;
    if(FcPatternGetString(font, FC_FILE, 0, &path) != FcResultMatch)
    {
      continue;
    }
    FcCharSet*     characterSet  = nullptr;
    const FcResult charsetResult = FcPatternGetCharSet(font, FC_CHARSET, 0, &characterSet);
    if(charsetResult == FcResultNoMatch || charsetResult == FcResultNoId)
    {
      // A candidate without coverage cannot answer this query. Other errors
      // still fail the transaction rather than publishing a partial list.
      continue;
    }
    if(charsetResult != FcResultMatch || !characterSet)
    {
      return false;
    }
    FcChar8* family = nullptr;
    FcPatternGetString(font, FC_FAMILY, 0, &family);
    int width = 0, weight = 0, slant = 0;
    GetFcInt(font, FC_WIDTH, width);
    GetFcInt(font, FC_WEIGHT, weight);
    GetFcInt(font, FC_SLANT, slant);
    auto id = RegisterFallbackCandidate(reinterpret_cast<const char*>(path),
                                        family ? reinterpret_cast<const char*>(family) : "",
                                        IntToWidthType(width), IntToWeightType(weight), IntToSlantType(slant),
                                        FontDescription::INVALID, characterSet);
    if(!id)
    {
      return false;
    }
    fonts.push_back(id);
  }
  return true;
}

FontClient::Plugin::CacheHandler::FontDescriptionCacheItem::FontDescriptionCacheItem(const FontDescription& description,
                                                                                     FontDescriptionId      initIndex,
                                                                                     const std::string&     language)
: query(description, language),
  index(initIndex)
{
}

FontClient::Plugin::CacheHandler::FontDescriptionSizeCacheKey::FontDescriptionSizeCacheKey(FontDescriptionId initFontDescriptionId,
                                                                                           PointSize26Dot6   initRequestedPointSize,
                                                                                           std::size_t       initVariationsMapHash)
: fontDescriptionId(initFontDescriptionId),
  requestedPointSize(initRequestedPointSize),
  variationsMapHash(initVariationsMapHash)
{
}

// CacheHandler
FontClient::Plugin::CacheHandler::CacheHandler(const std::string& systemLocale)
: mFontConfig(nullptr),
  mSystemLocale(systemLocale.empty() ? "C" : systemLocale),
  mDefaultFontDescription(),
  mSystemFonts(),
  mDefaultFonts(),
  mFontIdCache(),
  mFontFaceCache(),
  mValidatedFontCache(),
  mFontDescriptionCache(),
  mCharacterSetCache(),
  mFontDescriptionSizeCache(GetMaxNumberOfDescriptionCache()),
  mEllipsisCache(),
  mEmbeddedItemCache(),
  mCustomFontDirectories(),
  mFontFaceManager(new FontFaceManager(GetMaxNumberOfFaceSizeCache())),
  mGlyphCacheManager(new GlyphCacheManager(GetMaxNumberOfGlyphCache())),
  mColorGlyphColrRasterizer(new ColorGlyphColrRasterizer()),
  mLatestFoundCacheKey(0, 0, 0u),
  mLatestFoundCacheIndex(0u),
  mFontCacheCount(0u),
  mDefaultFontDescriptionCached(false),
  mDefaultFontsCached(false)
{
}

FontClient::Plugin::CacheHandler::~CacheHandler()
{
  ClearCache();
  if(mFontConfig)
  {
    FcConfigDestroy(mFontConfig);
    mFontConfig = nullptr;
  }
}

void FontClient::Plugin::CacheHandler::ClearCache()
{
  mFontConfigReloadNeeded = true;
  mLatestValidatedFont    = std::numeric_limits<size_t>::max();
  // delete cached glyph informations before clear mFontFaceCache.
  mGlyphCacheManager->ClearCache();

  // clear COLRv1 rasterizer caches before FontFaceManager clears FT_Face entries
  mColorGlyphColrRasterizer->ClearCache();

  // delete cached face informations before clear mFontFaceCache.
  mFontFaceManager->ClearCache();

  mDefaultFontDescription = FontDescription();

  mSystemFonts.clear();
  ReleaseFallbackList(mDefaultFonts);

  ClearFallbackCache();
  mFallbackCache.clear();
  mFallbackCandidates.clear();
  std::fill(mFallbackCandidateBuckets.begin(), mFallbackCandidateBuckets.end(), 0u);
  mFreeFallbackCandidate  = 0u;
  mLiveFallbackCandidates = 0u;

  mFontIdentityCache.clear();
  mFontFileMetadata.clear();
  mFontIdCache.clear();
  mLatestUsedFont = std::numeric_limits<FontCacheIndex>::max();

  mFontFaceCache.clear();

  mValidatedFontCache.clear();
  mFontDescriptionCache.clear();

  DestroyCharacterSets(mCharacterSetCache);
  mCharacterSetCache.Clear();

  mFontDescriptionSizeCache.Clear();

  mEllipsisCache.clear();
  mPixelBufferCache.clear();
  mEmbeddedItemCache.clear();
  mBitmapFontCache.clear();

  mLatestFoundCacheKey = FontDescriptionSizeCacheKey(0, 0, 0u);

  mDefaultFontDescriptionCached = false;
  mDefaultFontsCached           = false;
}

void FontClient::Plugin::CacheHandler::ClearCacheOnLocaleChanged(const std::string& systemLocale)
{
  mSystemLocale                 = systemLocale.empty() ? "C" : systemLocale;
  mDefaultFontDescription       = FontDescription();
  mDefaultFontDescriptionCached = false;
  ClearSelectionCache(true);

  // FontIds and their reconstruction metadata outlive the physical working set.
  // Drop face-keyed data and proxy callbacks before releasing FT_Size/FT_Face.
  mGlyphCacheManager->ClearCache();
  mColorGlyphColrRasterizer->ClearCache();
  mFontFaceCache.clear();
  mFontFaceManager->ClearCache();

  mLatestUsedFont      = std::numeric_limits<FontCacheIndex>::max();
  mLatestFoundCacheKey = FontDescriptionSizeCacheKey(0, 0, 0u);
}

void FontClient::Plugin::CacheHandler::ClearSelectionCache(bool systemOnly)
{
  // Registering an app font refreshes the candidates but keeps the resolved platform default.
  mDefaultFontsCached = false;
  ReleaseFallbackList(mDefaultFonts);

  // Erase compacts vector indices, including those of retained explicit queries.
  mLatestValidatedFont = std::numeric_limits<size_t>::max();
  mValidatedFontCache.erase(std::remove_if(mValidatedFontCache.begin(), mValidatedFontCache.end(),
                                           [systemOnly](const FontDescriptionCacheItem& item)
  { return !systemOnly || item.query.language.empty(); }),
                            mValidatedFontCache.end());
  // Release removed lists before compaction so swap-based moves find empty destinations.
  for(auto& item : mFallbackCache)
  {
    if(!systemOnly || item.query.language.empty())
    {
      ReleaseFallbackList(item.fallbackFonts);
    }
  }
  mFallbackCache.erase(std::remove_if(mFallbackCache.begin(), mFallbackCache.end(),
                                      [systemOnly](const FallbackCacheItem& item)
  { return !systemOnly || item.query.language.empty(); }),
                       mFallbackCache.end());
  mEllipsisCache.erase(std::remove_if(mEllipsisCache.begin(), mEllipsisCache.end(),
                                      [systemOnly](const EllipsisItem& item)
  { return !systemOnly || item.language.empty(); }),
                       mEllipsisCache.end());
  for(size_t index = 0u; index < mEllipsisCache.size(); ++index)
  {
    mEllipsisCache[index].index = static_cast<EllipsisCacheIndex>(index);
  }
  // No candidate ID remains reachable after the last list is released.
  if(mLiveFallbackCandidates == 0u)
  {
    std::vector<FallbackCandidate>().swap(mFallbackCandidates);
    std::vector<FallbackCandidateId>().swap(mFallbackCandidateBuckets);
    mFreeFallbackCandidate = 0u;
  }
  if(mFallbackCache.empty())
  {
    std::vector<FallbackCacheItem>().swap(mFallbackCache);
  }
}

void FontClient::Plugin::CacheHandler::ResetSystemDefaults()
{
  // A font/configuration change can affect both system and explicit selections.
  mDefaultFontDescription       = FontDescription();
  mDefaultFontDescriptionCached = false;
  ClearSelectionCache(false);
  mSystemFonts.clear();
  mFontConfigReloadNeeded = true;
}

// Clear cache area

void FontClient::Plugin::CacheHandler::ClearFallbackCache()
{
  for(auto& item : mFallbackCache)
  {
    ReleaseFallbackList(item.fallbackFonts);
  }
}

void FontClient::Plugin::CacheHandler::ClearCharacterSetFromFontFaceCache()
{
  for(auto& [index, item] : mFontFaceCache)
  {
    FcCharSetDestroy(item.mCharacterSet);
    item.mCharacterSet = nullptr;
  }
}

// System / Default

void FontClient::Plugin::CacheHandler::InitSystemFonts()
{
  if(GetFontConfig() && mSystemFonts.empty())
  {
    FcFontSet* fontSet = GetFcFontSet(mFontConfig); // Creates a FcFontSet that needs to be destroyed by calling FcFontSetDestroy.

    if(fontSet)
    {
      DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  number of system fonts : %d\n", fontSet->nfont);

      // Reserve some space to avoid reallocations.
      mSystemFonts.reserve(fontSet->nfont);

      for(int i = 0u; i < fontSet->nfont; ++i)
      {
        FcPattern* fontPattern = fontSet->fonts[i];

        FontPath path;

        // Skip fonts with no path
        if(GetFcString(fontPattern, FC_FILE, path))
        {
          mSystemFonts.push_back(FontDescription());
          FontDescription& fontDescription = mSystemFonts.back();

          fontDescription.path = std::move(path);

          int width  = 0;
          int weight = 0;
          int slant  = 0;
          GetFcString(fontPattern, FC_FAMILY, fontDescription.family);
          GetFcInt(fontPattern, FC_WIDTH, width);
          GetFcInt(fontPattern, FC_WEIGHT, weight);
          GetFcInt(fontPattern, FC_SLANT, slant);
          fontDescription.width  = IntToWidthType(width);
          fontDescription.weight = IntToWeightType(weight);
          fontDescription.slant  = IntToSlantType(slant);

          FONT_LOG_DESCRIPTION(fontDescription, "system fonts");
        }
      }

      // Destroys the font set created.
      FcFontSetDestroy(fontSet);
    }
  }
}

void FontClient::Plugin::CacheHandler::InitDefaultFonts()
{
  if(!mDefaultFontsCached)
  {
    InitDefaultFontDescription();
    if(!GetFontConfig())
    {
      return;
    }
    FontDescription fontDescription;
    fontDescription.family = DefaultFontFamily(); // todo This could be set to the Platform font
    fontDescription.width  = DefaultFontWidth();
    fontDescription.weight = DefaultFontWeight();
    fontDescription.slant  = DefaultFontSlant();
    FallbackFontList fonts;
    auto             release = [this](FallbackFontList* list)
    { ReleaseFallbackList(*list); };
    std::unique_ptr<FallbackFontList, decltype(release)> rollback(&fonts, release);
    if(SetFontList(mFontConfig, fontDescription, fonts, mSystemLocale, false))
    {
      mDefaultFonts.swap(fonts);
      mDefaultFontsCached = true;
    }
  }
}

void FontClient::Plugin::CacheHandler::InitDefaultFontDescription()
{
  if(mDefaultFontDescriptionCached)
  {
    return;
  }

  if(!GetFontConfig())
  {
    return;
  }

  // Preserve the platform-default query's empty family/style contract. An empty
  // FC_FAMILY value would be a different Fontconfig query from an absent value.
  std::unique_ptr<FcPattern, decltype(&FcPatternDestroy)> pattern(FcPatternCreate(), &FcPatternDestroy);
  // The legacy platform-default query also leaves language absent. Supplying
  // an explicit language here changes family rules before default substitution.
  if(!pattern || !FcConfigSubstitute(mFontConfig, pattern.get(), FcMatchPattern))
  {
    return;
  }
  FcDefaultSubstitute(pattern.get());
  FontDescription description;
  FcCharSet*      characterSet = nullptr;
  if(MatchFontDescriptionToPattern(mFontConfig, pattern.get(), description, &characterSet, false))
  {
    std::unique_ptr<FcCharSet, decltype(&FcCharSetDestroy)> characterSetOwner(characterSet, &FcCharSetDestroy);
    description.type                      = FontDescription::FACE_FONT;
    const FontDescriptionId descriptionId = CachePhysicalDescription(description, characterSet);
    CacheValidateFont(description, descriptionId, {});
    mDefaultFontDescription       = description;
    mDefaultFontDescriptionCached = true;
  }
}

// Validate

bool FontClient::Plugin::CacheHandler::FindValidatedFont(const FontDescription& fontDescription,
                                                         FontDescriptionId&     fontDescriptionId,
                                                         const std::string&     language)
{
  DALI_LOG_TRACE_METHOD(gFontClientLogFilter);
  DALI_LOG_INFO(gFontClientLogFilter, Debug::Verbose, "  number of validated fonts in the cache : %zu\n", mValidatedFontCache.size());

  fontDescriptionId = 0u;

  // An explicit language can select a font even when the family is empty.
  if(DALI_UNLIKELY(fontDescription.family.empty() && language.empty()))
  {
    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  validated font description not found / fontDescription.family is empty!\n");
    return false;
  }

  if(mLatestValidatedFont < mValidatedFontCache.size())
  {
    const auto& latest = mValidatedFontCache[mLatestValidatedFont];
    if(latest.query.Matches(fontDescription, language))
    {
      fontDescriptionId = latest.index;
      return true;
    }
  }

  for(size_t index = 0u; index < mValidatedFontCache.size(); ++index)
  {
    const auto& item = mValidatedFontCache[index];
    if(item.query.Matches(fontDescription, language))
    {
      fontDescriptionId    = item.index;
      mLatestValidatedFont = index;
      return true;
    }
  }

  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  validated font description not found\n");
  return false;
}

void FontClient::Plugin::CacheHandler::ValidateFont(const FontDescription& fontDescription,
                                                    FontDescriptionId&     fontDescriptionId,
                                                    const std::string&     language)
{
  DALI_LOG_TRACE_METHOD(gFontClientLogFilter);
  FONT_LOG_DESCRIPTION(fontDescription, "");

  fontDescriptionId = 0u;
  FcConfig* config  = GetFontConfig();
  if(!config)
  {
    return;
  }
  FcPattern* pattern =
    CreateFontFamilyPattern(config, fontDescription, language.empty() ? mSystemLocale : language, !language.empty());
  if(!pattern)
  {
    return;
  }
  FontDescription description;
  FcCharSet*      characterSet = nullptr;
  const bool      matched      = MatchFontDescriptionToPattern(config, pattern, description, &characterSet, !language.empty());
  FcPatternDestroy(pattern);
  if(matched && characterSet)
  {
    description.type = FontDescription::FACE_FONT;
    std::unique_ptr<FcCharSet, decltype(&FcCharSetDestroy)> characterSetOwner(characterSet, &FcCharSetDestroy);
    fontDescriptionId = CachePhysicalDescription(description, characterSet);
    FONT_LOG_DESCRIPTION(description, "matched");
    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  fontDescriptionId : %d\n", fontDescriptionId);
    CacheValidateFont(fontDescription, fontDescriptionId, language);
    // A physical family alias is only a legacy query shortcut. Explicit ordering
    // must always be evaluated with the original request and language.
    if(language.empty() &&
       (fontDescription.family != description.family || fontDescription.width != description.width ||
        fontDescription.weight != description.weight || fontDescription.slant != description.slant))
    {
      CacheValidateFont(description, fontDescriptionId, {});
    }
  }
  else
  {
    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  font validation failed for font [%s]\n", fontDescription.family.c_str());
  }
}

void FontClient::Plugin::CacheHandler::CacheValidateFont(const FontDescription& fontDescription,
                                                         FontDescriptionId      validatedFontId,
                                                         const std::string&     language)
{
  mValidatedFontCache.emplace_back(fontDescription, validatedFontId, language);
}

// Fallback

bool FontClient::Plugin::CacheHandler::FindFallbackFontList(const FontDescription& fontDescription,
                                                            const FallbackFontList*& fontList,
                                                            const std::string&       language) const
{
  fontList = nullptr;
  for(const auto& item : mFallbackCache)
  {
    if((!fontDescription.family.empty() || !language.empty()) && item.query.Matches(fontDescription, language))
    {
      fontList = &item.fallbackFonts;
      return true;
    }
  }
  return false;
}

void FontClient::Plugin::CacheHandler::CacheFallbackFontList(const FontDescription&   fontDescription,
                                                             const FallbackFontList*& fontList,
                                                             const std::string&       language)
{
  fontList         = nullptr;
  FcConfig* config = GetFontConfig();
  if(!config)
  {
    return;
  }
  FallbackCacheItem item(fontDescription, language);
  auto              release = [this](FallbackFontList* list)
  { ReleaseFallbackList(*list); };
  std::unique_ptr<FallbackFontList, decltype(release)> rollback(&item.fallbackFonts, release);
  if(!SetFontList(config, fontDescription, item.fallbackFonts,
                  language.empty() ? mSystemLocale : language, !language.empty()))
  {
    return;
  }
#ifdef __APPLE__
  FontDescription appleColorEmoji;
  appleColorEmoji.family = "Apple Color Emoji";
  appleColorEmoji.width  = fontDescription.width;
  appleColorEmoji.weight = fontDescription.weight;
  appleColorEmoji.slant  = fontDescription.slant;
  FallbackFontList                                     emojiFonts;
  std::unique_ptr<FallbackFontList, decltype(release)> emojiRollback(&emojiFonts, release);
  // Keep the legacy system-language/index policy using this client's snapshot.
  if(!SetFontList(config, appleColorEmoji, emojiFonts, mSystemLocale, false))
  {
    return;
  }
  emojiFonts.insert(emojiFonts.end(), item.fallbackFonts.begin(), item.fallbackFonts.end());
  item.fallbackFonts.clear(); // Transfer occurrences without acquiring or releasing their references.
  item.fallbackFonts.swap(emojiFonts);
#endif
  // Publish only a complete query on this client's owning thread. Vector allocation
  // can fail; noexcept item moves preserve the rollback owner's list on failure.
  mFallbackCache.emplace_back(std::move(item));
  // Reclaim only complete old queries, after publishing succeeds and before
  // returning the new borrowed list. Hits never update bookkeeping.
  size_t orderedBytes = 0u;
  for(const auto& cached : mFallbackCache)
  {
    orderedBytes += cached.fallbackFonts.capacity() * sizeof(FallbackCandidateId);
  }
  if(mFallbackCache.size() >= 256u || orderedBytes > 131072u)
  {
    size_t removeCount = 0u;
    while(removeCount + 1u < mFallbackCache.size() &&
          (mFallbackCache.size() - removeCount > 192u || orderedBytes > 98304u))
    {
      auto& list = mFallbackCache[removeCount].fallbackFonts;
      orderedBytes -= list.capacity() * sizeof(FallbackCandidateId);
      ReleaseFallbackList(list);
      ++removeCount;
    }
    mFallbackCache.erase(mFallbackCache.begin(), mFallbackCache.begin() + static_cast<decltype(mFallbackCache)::difference_type>(removeCount));
  }
  fontList = &mFallbackCache.back().fallbackFonts;
}

FcConfig* FontClient::Plugin::CacheHandler::GetFontConfig()
{
  if(mFontConfigReloadNeeded || !mFontConfig)
  {
    FcConfig* config = CreateFontConfig(mCustomFontDirectories);
    if(!config)
    {
      // Use Fontconfig's best-effort defaults until the next explicit reload.
      // Appending normalization here would run it after the platform rules.
      config = FcInitLoadConfigAndFonts();
      if(!config)
      {
        return nullptr;
      }
      RegisterCustomFontDirectories(config, mCustomFontDirectories);
    }
    if(mFontConfig)
    {
      FcConfigDestroy(mFontConfig);
    }
    mFontConfig             = config;
    mFontConfigReloadNeeded = false;
  }
  return mFontConfig;
}

FontDescriptionId FontClient::Plugin::CacheHandler::CachePhysicalDescription(const FontDescription& description,
                                                                             FcCharSet*             characterSet)
{
  for(size_t index = 0u; index < mFontDescriptionCache.size(); ++index)
  {
    const auto& cached = mFontDescriptionCache[index];
    if(cached.path == description.path && cached.width == description.width && cached.weight == description.weight &&
       cached.slant == description.slant)
    {
      return static_cast<FontDescriptionId>(index + 1u);
    }
  }
  // Reserve before publishing the parallel description entry. Grow geometrically
  // so registering distinct physical descriptions does not reallocate per font.
  if(mCharacterSetCache.Count() == mCharacterSetCache.Capacity())
  {
    mCharacterSetCache.Reserve((mCharacterSetCache.Count() + 1u) * 2u);
  }
  mFontDescriptionCache.push_back(description);
  // Fallback candidates have INVALID type until they become physical fonts.
  mFontDescriptionCache.back().type = FontDescription::FACE_FONT;
  FcCharSet* reference              = characterSet ? FcCharSetCopy(characterSet) : nullptr;
  if(characterSet && !reference)
  {
    mFontDescriptionCache.pop_back();
    throw std::bad_alloc();
  }
  mCharacterSetCache.PushBack(reference);
  return static_cast<FontDescriptionId>(mFontDescriptionCache.size());
}

// Font / FontFace

bool FontClient::Plugin::CacheHandler::FindFontByPath(const FontPath& path,
                                                      PointSize26Dot6 requestedPointSize,
                                                      FaceIndex       faceIndex,
                                                      Property::Map*  variationsMapPtr,
                                                      FontId&         fontId) const
{
  DALI_LOG_TRACE_METHOD(gFontClientLogFilter);
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "                path : [%s]\n", path.c_str());
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  requestedPointSize : %d\n", requestedPointSize);
  DALI_LOG_INFO(gFontClientLogFilter, Debug::Verbose, "  number of fonts in the cache : %zu\n", mFontFaceCache.size());

  fontId            = 0u;
  const auto pathIt = mFontFileMetadata.find(path);
  if(pathIt != mFontFileMetadata.end())
  {
    const FontIdentityKey key{&pathIt->first, requestedPointSize, faceIndex,
                              variationsMapPtr ? variationsMapPtr->GetHash() : 0u};
    const auto            identity = mFontIdentityCache.find(key);
    if(identity != mFontIdentityCache.end())
    {
      fontId = identity->second;
      return true;
    }
  }

  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  font not found\n");
  return false;
}

bool FontClient::Plugin::CacheHandler::FindFont(FontDescriptionId fontDescriptionId,
                                                PointSize26Dot6   requestedPointSize,
                                                FontCacheIndex&   fontCacheIndex,
                                                Property::Map*    variationsMapPtr)
{
  DALI_LOG_TRACE_METHOD(gFontClientLogFilter);
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "   fontDescriptionId : %d\n", fontDescriptionId);
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  requestedPointSize : %d\n", requestedPointSize);

  fontCacheIndex = 0u;

  const FontDescriptionSizeCacheKey key(fontDescriptionId, requestedPointSize, variationsMapPtr ? variationsMapPtr->GetHash() : 0u);

  // Heuristic optimize code : Compare with latest found item.
  if(key == mLatestFoundCacheKey)
  {
    fontCacheIndex = mLatestFoundCacheIndex;
    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  font same as latest, index of font cache : %d\n", fontCacheIndex);
    return true;
  }

  auto iter = mFontDescriptionSizeCache.Find(key);
  if(iter != mFontDescriptionSizeCache.End())
  {
    fontCacheIndex = mFontDescriptionSizeCache.Get(iter);
    // Resource reads also update this LRU; their fast path must observe this lookup.
    mLatestUsedFont = std::numeric_limits<FontCacheIndex>::max();

    mLatestFoundCacheKey   = key;
    mLatestFoundCacheIndex = fontCacheIndex;

    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  font found, index of font cache : %d\n", fontCacheIndex);
    return true;
  }

  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  font not found.\n");
  return false;
}

void FontClient::Plugin::CacheHandler::CacheFontDescriptionSize(FontDescriptionId fontDescriptionId, PointSize26Dot6 requestedPointSize, Property::Map* variationsMapPtr, FontCacheIndex fontCacheIndex)
{
  CacheFontDescriptionSize(FontDescriptionSizeCacheKey(fontDescriptionId, requestedPointSize,
                                                       variationsMapPtr ? variationsMapPtr->GetHash() : 0u),
                           fontCacheIndex);
}

void FontClient::Plugin::CacheHandler::CacheFontDescriptionSize(const FontDescriptionSizeCacheKey& key,
                                                                FontCacheIndex                     fontCacheIndex)
{
  auto& identity          = FindFontIdCacheItem(fontCacheIndex);
  mLatestFoundCacheKey    = FontDescriptionSizeCacheKey(0, 0, 0u);
  mLatestUsedFont         = std::numeric_limits<FontCacheIndex>::max();
  auto           entry    = mFontDescriptionSizeCache.Find(key);
  const bool     newEntry = entry == mFontDescriptionSizeCache.End();
  FontCacheIndex replaced = fontCacheIndex;
  if(entry != mFontDescriptionSizeCache.End())
  {
    replaced = mFontDescriptionSizeCache.GetElement(entry);
  }
  else if(mFontDescriptionSizeCache.IsFull())
  {
    const FontCacheIndex evicted = mFontDescriptionSizeCache.Pop();
    --FindFontIdCacheItem(evicted).descriptionSizeReferences;
    if(evicted != fontCacheIndex)
    {
      ReconcileFontFace(evicted);
    }
  }
  mFontDescriptionSizeCache.Push(key, fontCacheIndex);
  if(newEntry || replaced != fontCacheIndex)
  {
    ++identity.descriptionSizeReferences;
  }
  if(identity.descriptionId == 0u)
  {
    identity.descriptionId = key.fontDescriptionId;
  }
  identity.descriptionSizeId      = key.fontDescriptionId;
  identity.descriptionSizeManaged = true;
  if(replaced != fontCacheIndex)
  {
    --FindFontIdCacheItem(replaced).descriptionSizeReferences;
    ReconcileFontFace(replaced);
  }
}

void FontClient::Plugin::CacheHandler::ReconcileFontFace(FontCacheIndex fontCacheIndex)
{
  auto& identity = FindFontIdCacheItem(fontCacheIndex);
  if(identity.descriptionSizeReferences == 0u)
  {
    mFontFaceCache.erase(fontCacheIndex);
    return;
  }
  const FontDescriptionSizeCacheKey key(identity.descriptionSizeId, identity.key.requestedPointSize,
                                        identity.key.variationsHash);
  const auto                        entry = mFontDescriptionSizeCache.Find(key);
  if(entry != mFontDescriptionSizeCache.End() && mFontDescriptionSizeCache.GetElement(entry) == fontCacheIndex)
  {
    return;
  }
  // Only removal/replacement needs this bounded scan; resident reads remain O(1).
  for(auto alias = mFontDescriptionSizeCache.Begin(); alias != mFontDescriptionSizeCache.End(); ++alias)
  {
    if(mFontDescriptionSizeCache.GetElement(alias) == fontCacheIndex)
    {
      identity.descriptionSizeId = mFontDescriptionSizeCache.GetKey(alias).fontDescriptionId;
      return;
    }
  }
  mFontFaceCache.erase(fontCacheIndex);
}

void FontClient::Plugin::CacheHandler::TouchFontFace(FontCacheIndex fontCacheIndex, const FontIdCacheItem& identity)
{
  if(identity.descriptionSizeManaged && mLatestUsedFont != fontCacheIndex)
  {
    const FontDescriptionSizeCacheKey key(identity.descriptionSizeId, identity.key.requestedPointSize,
                                          identity.key.variationsHash);
    const auto                        entry = mFontDescriptionSizeCache.Find(key);
    if(entry != mFontDescriptionSizeCache.End() && mFontDescriptionSizeCache.GetElement(entry) == fontCacheIndex)
    {
      mFontDescriptionSizeCache.Get(entry);
      // A subsequent description lookup must promote its entry again.
      mLatestFoundCacheKey = FontDescriptionSizeCacheKey(0, 0, 0u);
    }
    mLatestUsedFont = fontCacheIndex;
  }
}

void FontClient::Plugin::CacheHandler::CacheFontPath(FT_Face ftFace, FontId fontId, PointSize26Dot6 requestedPointSize, Property::Map* variationsMapPtr, const FontPath& path)
{
  FontDescription description;
  description.path   = path;
  description.family = ftFace->family_name ? ftFace->family_name : "";
  description.weight = FontWeight::NONE;
  description.width  = FontWidth::NONE;
  description.slant  = FontSlant::NONE;

  // Note FreeType doesn't give too much info to build a proper font style.
  if(ftFace->style_flags & FT_STYLE_FLAG_ITALIC)
  {
    description.slant = FontSlant::ITALIC;
  }
  if(ftFace->style_flags & FT_STYLE_FLAG_BOLD)
  {
    description.weight = FontWeight::BOLD;
  }

  FontDescriptionId validatedFontId    = 0u;
  const bool        cacheValidatedFont = !FindValidatedFont(description, validatedFontId, {});
  FontDescriptionId fontDescriptionId = 0u;

  const auto descriptionCount = mFontDescriptionCache.size();
  const auto validatedCount   = mValidatedFontCache.size();
  try
  {
    // Intern once. Only a new physical description needs FreeType coverage.
    // A pre-existing family/style alias may still refer to a different file.
    fontDescriptionId = CachePhysicalDescription(description, nullptr);
    if(mFontDescriptionCache.size() != descriptionCount)
    {
      mCharacterSetCache[fontDescriptionId - 1u] = FcFreeTypeCharSet(ftFace, nullptr);
    }
    auto& fontFaceCacheItem         = FindFontFaceCacheItem(fontId - 1u);
    fontFaceCacheItem.mCharacterSet = FcCharSetCopy(mCharacterSetCache[fontDescriptionId - 1u]);
    if(cacheValidatedFont)
    {
      CacheValidateFont(description, fontDescriptionId, {});
      CacheFontDescriptionSize(fontDescriptionId, requestedPointSize, variationsMapPtr, fontId - 1u);
    }
    FindFontIdCacheItem(fontId - 1u).descriptionId = fontDescriptionId;
  }
  catch(...)
  {
    mValidatedFontCache.erase(mValidatedFontCache.begin() + static_cast<decltype(mValidatedFontCache)::difference_type>(validatedCount), mValidatedFontCache.end());
    if(mFontDescriptionCache.size() != descriptionCount)
    {
      FcCharSetDestroy(mCharacterSetCache[mCharacterSetCache.Count() - 1u]);
      mCharacterSetCache.Resize(mCharacterSetCache.Count() - 1u);
      mFontDescriptionCache.pop_back();
    }
    throw;
  }
}

FontId FontClient::Plugin::CacheHandler::CacheFontFaceCacheItem(FontFaceCacheItem&& fontFaceCacheItem,
                                                                PointSize26Dot6     requestedPointSize,
                                                                FontId              restoredFontId)
{
  return CacheFontFaceCacheItem(std::move(fontFaceCacheItem), requestedPointSize, restoredFontId,
                                fontFaceCacheItem.mVariationsHash);
}

FontId FontClient::Plugin::CacheHandler::CacheFontFaceCacheItem(FontFaceCacheItem&& fontFaceCacheItem,
                                                                PointSize26Dot6     requestedPointSize,
                                                                FontId              restoredFontId,
                                                                std::size_t         requestedVariationsHash)
{
  if(restoredFontId != 0u)
  {
    auto& identity            = FindFontIdCacheItem(restoredFontId - 1u);
    fontFaceCacheItem.mFontId = restoredFontId - 1u;
    // SetDpi does not invalidate the original font metrics. Preserve that contract.
    fontFaceCacheItem.mMetrics = identity.metrics;
    if(identity.descriptionId != 0u)
    {
      fontFaceCacheItem.mCharacterSet = FcCharSetCopy(mCharacterSetCache[identity.descriptionId - 1u]);
    }
    const auto [resident, inserted] = mFontFaceCache.emplace(restoredFontId - 1u, std::move(fontFaceCacheItem));
    if(!inserted)
    {
      return 0u;
    }
    try
    {
      if(identity.descriptionSizeManaged)
      {
        CacheFontDescriptionSize(FontDescriptionSizeCacheKey(identity.descriptionSizeId, identity.key.requestedPointSize,
                                                             identity.key.variationsHash),
                                 restoredFontId - 1u);
      }
    }
    catch(...)
    {
      mFontFaceCache.erase(resident);
      throw;
    }
    return restoredFontId;
  }

  if(mFontCacheCount == std::numeric_limits<FontId>::max())
  {
    DALI_LOG_ERROR("FontId space exhausted\n");
    return 0u;
  }
  const auto      pathInsertion      = mFontFileMetadata.try_emplace(fontFaceCacheItem.mPath);
  const auto      path               = pathInsertion.first;
  const bool      insertedPath       = pathInsertion.second;
  bool            insertedVariations = false;
  bool            insertedId         = false;
  bool            insertedIdentity   = false;
  FontIdCacheItem identity;
  identity.type = FontDescription::FACE_FONT;
  identity.key =
    FontIdentityKey{&path->first, requestedPointSize, fontFaceCacheItem.mFaceIndex, requestedVariationsHash};
  identity.pointSize        = fontFaceCacheItem.mRequestedPointSize;
  identity.metrics          = fontFaceCacheItem.mMetrics;
  identity.fixedSizeIndex   = fontFaceCacheItem.mFixedSizeIndex;
  fontFaceCacheItem.mFontId = mFontCacheCount;
  auto rollback             = [&](FontIdCacheItem*)
  {
    if(insertedIdentity)
    {
      mFontIdentityCache.erase(identity.key);
    }
    if(insertedId)
    {
      mFontIdCache.erase(mFontCacheCount);
    }
    if(insertedVariations)
    {
      path->second.pop_back();
    }
    if(insertedPath)
    {
      mFontFileMetadata.erase(path);
    }
  };
  std::unique_ptr<FontIdCacheItem, decltype(rollback)> registration(&identity, rollback);
  if(!fontFaceCacheItem.mFreeTypeCoords.empty() || !fontFaceCacheItem.mHarfBuzzVariations.empty())
  {
    for(const auto& variations : path->second)
    {
      if(variations.freeTypeCoords == fontFaceCacheItem.mFreeTypeCoords &&
         variations.harfBuzzVariations.size() == fontFaceCacheItem.mHarfBuzzVariations.size() &&
         std::equal(variations.harfBuzzVariations.begin(), variations.harfBuzzVariations.end(),
                    fontFaceCacheItem.mHarfBuzzVariations.begin(), [](const auto& left, const auto& right)
      { return left.tag == right.tag && left.value == right.value; }))
      {
        identity.variations = &variations;
        break;
      }
    }
    if(!identity.variations)
    {
      path->second.push_back(
        FontVariations{fontFaceCacheItem.mFreeTypeCoords, fontFaceCacheItem.mHarfBuzzVariations});
      identity.variations = &path->second.back();
      insertedVariations  = true;
    }
  }
  insertedId = mFontIdCache.emplace(mFontCacheCount, identity).second;
  if(!insertedId)
  {
    return 0u;
  }
  insertedIdentity = mFontIdentityCache.emplace(identity.key, mFontCacheCount + 1u).second;
  if(!insertedIdentity || !mFontFaceCache.emplace(mFontCacheCount, std::move(fontFaceCacheItem)).second)
  {
    return 0u;
  }
  registration.release();
  return ++mFontCacheCount;
}

void FontClient::Plugin::CacheHandler::DiscardFontId(FontId fontId)
{
  const auto identity = FindFontIdCacheItem(fontId - 1u);
  mFontFaceCache.erase(fontId - 1u);
  const auto reverse = mFontIdentityCache.find(identity.key);
  if(reverse != mFontIdentityCache.end() && reverse->second == fontId)
  {
    mFontIdentityCache.erase(reverse);
  }
  mFontIdCache.erase(fontId - 1u);
  auto path           = mFontFileMetadata.find(*identity.key.path);
  bool pathUsed       = false;
  bool variationsUsed = false;
  for(const auto& cached : mFontIdCache)
  {
    pathUsed |= cached.second.key.path == identity.key.path;
    variationsUsed |= cached.second.variations == identity.variations;
  }
  if(!pathUsed)
  {
    mFontFileMetadata.erase(path);
  }
  else if(identity.variations && !variationsUsed)
  {
    path->second.remove_if([&identity](const auto& variations)
    { return &variations == identity.variations; });
  }
}

// Ellipsis

bool FontClient::Plugin::CacheHandler::FindEllipsis(PointSize26Dot6     requestedPointSize,
                                                    EllipsisCacheIndex& ellipsisCacheIndex,
                                                    const std::string&  language) const
{
  DALI_LOG_TRACE_METHOD(gFontClientLogFilter);
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  requestedPointSize %d.\n", requestedPointSize);

  ellipsisCacheIndex = 0u;

  // First look into the cache if there is an ellipsis glyph for the requested point size.
  for(const auto& item : mEllipsisCache)
  {
    if(item.requestedPointSize == requestedPointSize && item.language == language)
    {
      // Use the glyph in the cache.
      DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  glyph id %d found in the cache.\n", item.glyph.index);
      DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "      font %d.\n", item.glyph.fontId);
      ellipsisCacheIndex = item.index;
      return true;
    }
  }
  return false;
}

FontClient::Plugin::CacheHandler::EllipsisCacheIndex FontClient::Plugin::CacheHandler::CacheEllipsis(EllipsisItem&& ellipsisItem)
{
  EllipsisCacheIndex ellipsisCacheIndex = static_cast<EllipsisCacheIndex>(mEllipsisCache.size());

  mEllipsisCache.emplace_back(std::move(ellipsisItem));

  return ellipsisCacheIndex;
}

// Bitmap font

bool FontClient::Plugin::CacheHandler::FindBitmapFont(const FontFamily& bitmapFontFamily, FontId& fontId) const
{
  fontId = 0u;

  for(const auto& [index, item] : mBitmapFontCache)
  {
    if(bitmapFontFamily == item.font.name)
    {
      fontId = item.id + 1u;
      return true;
    }
  }

  return false;
}

FontId FontClient::Plugin::CacheHandler::CacheBitmapFontCacheItem(BitmapFontCacheItem&& bitmapFontCacheItem)
{
  // Set the index to the font's id cache.
  if(mFontCacheCount == std::numeric_limits<FontId>::max())
  {
    DALI_LOG_ERROR("FontId space exhausted\n");
    return 0u;
  }
  bitmapFontCacheItem.id = mFontCacheCount;

  // Create the font id item to cache.
  CacheHandler::FontIdCacheItem fontIdCacheItem;
  fontIdCacheItem.type = FontDescription::BITMAP_FONT;

  // Cache the items.
  mBitmapFontCache.insert({mFontCacheCount, std::move(bitmapFontCacheItem)});
  try
  {
    mFontIdCache.insert({mFontCacheCount, fontIdCacheItem});
  }
  catch(...)
  {
    mBitmapFontCache.erase(mFontCacheCount);
    throw;
  }
  ++mFontCacheCount;

  // Set the font id to be returned.
  FontId fontId = mFontCacheCount;

  return fontId;
}

// Embedded

bool FontClient::Plugin::CacheHandler::FindEmbeddedPixelBufferId(const std::string& url, PixelBufferId& pixelBufferId) const
{
  pixelBufferId = 0u;

  for(const auto& cacheItem : mPixelBufferCache)
  {
    if(cacheItem.url == url)
    {
      // The url is in the pixel buffer cache.
      pixelBufferId = cacheItem.id;
      return true;
    }
  }

  return false;
}

PixelBufferId FontClient::Plugin::CacheHandler::CacheEmbeddedPixelBuffer(const std::string& url)
{
  PixelBufferId pixelBufferId = 0u;

  // Load the image from the url.
  Dali::PixelBuffer pixelBuffer = LoadImageFromFile(Dali::Integration::ToDaliStringView(url));
  if(pixelBuffer)
  {
    // Create the cache item.
    PixelBufferCacheItem pixelBufferCacheItem;
    pixelBufferCacheItem.pixelBuffer = pixelBuffer;
    pixelBufferCacheItem.url         = url;
    pixelBufferCacheItem.id          = static_cast<PixelBufferId>(mPixelBufferCache.size() + 1u);

    // Store the cache item in the cache.
    mPixelBufferCache.emplace_back(std::move(pixelBufferCacheItem));

    // Set the pixel buffer id to be returned.
    pixelBufferId = static_cast<PixelBufferId>(mPixelBufferCache.size());
  }
  return pixelBufferId;
}

bool FontClient::Plugin::CacheHandler::FindEmbeddedItem(PixelBufferId pixelBufferId, uint32_t width, uint32_t height, GlyphIndex& index) const
{
  index = 0u;

  for(const auto& cacheItem : mEmbeddedItemCache)
  {
    if((cacheItem.pixelBufferId == pixelBufferId) &&
       (cacheItem.width == width) &&
       (cacheItem.height == height))
    {
      index = cacheItem.index;
      return true;
    }
  }

  return false;
}

GlyphIndex FontClient::Plugin::CacheHandler::CacheEmbeddedItem(EmbeddedItem&& embeddedItem)
{
  embeddedItem.index = static_cast<GlyphIndex>(mEmbeddedItemCache.size() + 1u);

  // Cache the embedded item.
  mEmbeddedItemCache.emplace_back(std::move(embeddedItem));

  // Set the font id to be returned.
  GlyphIndex index = static_cast<GlyphIndex>(mEmbeddedItemCache.size());

  return index;
}

bool FontClient::Plugin::CacheHandler::IsFontIdCacheItemExist(FontId fontId)
{
  return mFontIdCache.find(fontId) != mFontIdCache.end();
}

bool FontClient::Plugin::CacheHandler::IsFontFaceCacheItemExist(FontCacheIndex fontCacheIndex)
{
  return mFontFaceCache.find(fontCacheIndex) != mFontFaceCache.end();
}

FontClient::Plugin::CacheHandler::FontIdCacheItem& FontClient::Plugin::CacheHandler::FindFontIdCacheItem(FontId fontId)
{
  auto iter = mFontIdCache.find(fontId);
  DALI_ASSERT_ALWAYS(iter != mFontIdCache.end())
  return iter->second;
}

FontFaceCacheItem& FontClient::Plugin::CacheHandler::FindFontFaceCacheItem(FontCacheIndex fontCacheIndex)
{
  auto iter = mFontFaceCache.find(fontCacheIndex);
  DALI_ASSERT_ALWAYS(iter != mFontFaceCache.end())
  return iter->second;
}

BitmapFontCacheItem& FontClient::Plugin::CacheHandler::FindBitmapFontCacheItem(FontCacheIndex fontCacheIndex)
{
  auto iter = mBitmapFontCache.find(fontCacheIndex);
  DALI_ASSERT_ALWAYS(iter != mBitmapFontCache.end())
  return iter->second;
}

} //namespace DALI_NAMESPACE::TextAbstraction::Internal
