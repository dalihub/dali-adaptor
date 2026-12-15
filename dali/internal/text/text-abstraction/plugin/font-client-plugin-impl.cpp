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
#include <dali/internal/text/text-abstraction/plugin/font-client-plugin-impl.h>

// INTERNAL INCLUDES
#include <dali/devel-api/adaptor-framework/file-loader.h>
#include <dali/devel-api/common/vector-wrapper.h>
#include <dali/devel-api/text-abstraction/font-list.h>
#include <dali/integration-api/debug.h>
#include <dali/integration-api/platform-abstraction.h>
#include <dali/internal/adaptor/common/adaptor-impl.h>
#include <dali/internal/imaging/common/image-operations.h>
#include <dali/internal/text/text-abstraction/font-client-log.h>
#include <dali/internal/text/text-abstraction/plugin/bitmap-font-cache-item.h>
#include <dali/internal/text/text-abstraction/plugin/embedded-item.h>
#include <dali/internal/text/text-abstraction/plugin/font-client-plugin-cache-handler.h>
#include <dali/internal/text/text-abstraction/plugin/font-client-utils.h>
#include <dali/internal/text/text-abstraction/plugin/font-face-cache-item.h>
#include <dali/public-api/common/dali-vector.h>

// EXTERNAL INCLUDES
#include <fontconfig/fontconfig.h>
#include <algorithm>
#include <iterator>

#if defined(DEBUG_ENABLED)

// Note, to turn on trace and verbose logging, use "export LOG_FONT_CLIENT=3,true"
// Or re-define the following filter using Verbose,true instead of NoLogging,false,
// Or, add DALI_LOG_FILTER_ENABLE_TRACE(gFontClientLogFilter) in the code below.

Dali::Integration::Log::Filter* gFontClientLogFilter = Dali::Integration::Log::Filter::New(Debug::NoLogging, false, "LOG_FONT_CLIENT");

#endif

namespace
{
/**
 * Conversion from Fractional26.6 to float
 */
constexpr float FROM_266        = 1.0f / 64.0f;
constexpr float POINTS_PER_INCH = 72.f;

constexpr uint32_t ELLIPSIS_CHARACTER = 0x2026;

} // namespace

using Dali::Vector;

namespace DALI_NAMESPACE::TextAbstraction::Internal
{
namespace
{
/**
 * @brief Check if @p ftFace and @p requestedPointSize produces block that fit into atlas block
 *
 * @param[in/out] ftFace Face type object.
 * @param[in] fontFaceManager The fotn face manager.
 * @param[in] maxSizeFitInAtlas The maximum size of block to fit into atlas
 * @param[in] requestedPointSize The requested point-size.
 * @return whether the  ftFace's block can fit into atlas
 */
bool IsFitIntoAtlas(FT_Face& ftFace, FontFaceManager* fontFaceManager, int& error, const Size& maxSizeFitInAtlas, const uint32_t& requestedPointSize, const std::size_t variationsHash, const std::vector<FT_Fixed>& freeTypeCoords)
{
  bool isFit = false;

  error = fontFaceManager->ActivateFace(ftFace, requestedPointSize, variationsHash, freeTypeCoords);
  if(error == FT_Err_Ok)
  {
    //Check width and height of block for requestedPointSize
    //If the width or height is greater than the maximum-size then decrement by one unit of point-size.
    if(static_cast<float>(ftFace->size->metrics.height) * FROM_266 <= maxSizeFitInAtlas.height && (static_cast<float>(ftFace->size->metrics.ascender) - static_cast<float>(ftFace->size->metrics.descender)) * FROM_266 <= maxSizeFitInAtlas.width)
    {
      isFit = true;
    }
  }

  return isFit;
}

/**
 * @brief Search on proper @p requestedPointSize that produces block that fit into atlas block considering on @p ftFace .
 *
 * @param[in/out] ftFace Face type object.
 * @param[in] fontFaceManager The font face manager.
 * @param[in] maxSizeFitInAtlas The maximum size of block to fit into atlas
 * @param[in/out] requestedPointSize The requested point-size.
 * @return FreeType error code. 0 means success when requesting the nominal size (in points).
 */
int SearchOnProperPointSize(FT_Face& ftFace, FontFaceManager* fontFaceManager, const Size& maxSizeFitInAtlas, uint32_t& requestedPointSize, const std::size_t variationsHash, const std::vector<FT_Fixed>& freeTypeCoords)
{
  //To improve performance of sequential search. This code is applying Exponential search then followed by Binary search.
  const uint32_t& pointSizePerOneUnit = TextAbstraction::FontClient::NUMBER_OF_POINTS_PER_ONE_UNIT_OF_POINT_SIZE;
  bool            canFitInAtlas;
  int             error; // FreeType error code.

  canFitInAtlas = IsFitIntoAtlas(ftFace, fontFaceManager, error, maxSizeFitInAtlas, requestedPointSize, variationsHash, freeTypeCoords);
  if(FT_Err_Ok != error)
  {
    return error;
  }

  if(!canFitInAtlas)
  {
    //Exponential search
    uint32_t exponentialDecrement = 1;

    while(!canFitInAtlas && requestedPointSize > pointSizePerOneUnit * exponentialDecrement)
    {
      requestedPointSize -= (pointSizePerOneUnit * exponentialDecrement);
      canFitInAtlas = IsFitIntoAtlas(ftFace, fontFaceManager, error, maxSizeFitInAtlas, requestedPointSize, variationsHash, freeTypeCoords);
      if(FT_Err_Ok != error)
      {
        return error;
      }

      exponentialDecrement *= 2;
    }

    //Binary search
    uint32_t minPointSize;
    uint32_t maxPointSize;

    if(canFitInAtlas)
    {
      exponentialDecrement /= 2;
      minPointSize = requestedPointSize;
      maxPointSize = requestedPointSize + (pointSizePerOneUnit * exponentialDecrement);
    }
    else
    {
      minPointSize = 0;
      maxPointSize = requestedPointSize;
    }

    while(minPointSize < maxPointSize)
    {
      requestedPointSize = ((maxPointSize / pointSizePerOneUnit - minPointSize / pointSizePerOneUnit) / 2) * pointSizePerOneUnit + minPointSize;
      canFitInAtlas      = IsFitIntoAtlas(ftFace, fontFaceManager, error, maxSizeFitInAtlas, requestedPointSize, variationsHash, freeTypeCoords);
      if(FT_Err_Ok != error)
      {
        return error;
      }

      if(canFitInAtlas)
      {
        if(minPointSize == requestedPointSize)
        {
          //Found targeted point-size
          return error;
        }

        minPointSize = requestedPointSize;
      }
      else
      {
        maxPointSize = requestedPointSize;
      }
    }
  }

  return error;
}

} // namespace

FontClient::Plugin::Plugin(TextAbstraction::FontFileManager fontFileManager,
                           unsigned int                     horizontalDpi,
                           unsigned int                     verticalDpi,
                           const std::string&               systemLocale)
: mFreeTypeLibrary(nullptr),
  mFontFileManager(fontFileManager),
  mDpiHorizontal(horizontalDpi),
  mDpiVertical(verticalDpi),
  mPreProcessAbortRequested(false),
  mIsAtlasLimitationEnabled(TextAbstraction::FontClient::DEFAULT_ATLAS_LIMITATION_ENABLED),
  mCurrentMaximumBlockSizeFitInAtlas(TextAbstraction::FontClient::MAX_SIZE_FIT_IN_ATLAS),
  mVectorFontCache(nullptr),
  mCacheHandler(new CacheHandler(systemLocale))
{
  int error = FT_Init_FreeType(&mFreeTypeLibrary);
  if(FT_Err_Ok != error)
  {
    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "FreeType Init error: %d\n", error);
  }

  mCacheHandler->mFontFaceManager->SetFontFileManager(fontFileManager);

  if(horizontalDpi != 0u && verticalDpi != 0u)
  {
    mCacheHandler->mFontFaceManager->SetDpi(horizontalDpi, verticalDpi);
  }

#ifdef ENABLE_VECTOR_BASED_TEXT_RENDERING
  mVectorFontCache = new VectorFontCache(mFreeTypeLibrary);
#endif
}

FontClient::Plugin::~Plugin()
{
  // Delete cache hanlder before remove mFreeTypeLibrary
  delete mCacheHandler;

#ifdef ENABLE_VECTOR_BASED_TEXT_RENDERING
  delete mVectorFontCache;
#endif

  FT_Done_FreeType(mFreeTypeLibrary);
}

void FontClient::Plugin::ClearCache() const
{
  mCacheHandler->ClearCache();
}

void FontClient::Plugin::ClearCacheOnLocaleChanged(const std::string& systemLocale) const
{
  mCacheHandler->ClearCacheOnLocaleChanged(systemLocale);
}

void FontClient::Plugin::SetDpi(unsigned int horizontalDpi,
                                unsigned int verticalDpi)
{
  mDpiHorizontal = horizontalDpi;
  mDpiVertical   = verticalDpi;

  mCacheHandler->mFontFaceManager->SetDpi(horizontalDpi, verticalDpi);
}

void FontClient::Plugin::ResetSystemDefaults() const
{
  mCacheHandler->ResetSystemDefaults();
}

void FontClient::Plugin::CacheFontDataFromFile(const FontPath& fontPath) const
{
  if(fontPath.empty())
  {
    return;
  }

  if(mFontFileManager.FindFontFile(fontPath))
  {
    // Font file is already cached, no need to reload
    return;
  }

  Dali::Vector<uint8_t> fontFileBuffer;
  std::streampos        fileSize = 0;

  if(!Dali::FileLoader::ReadFile(fontPath, fileSize, fontFileBuffer, Dali::FileLoader::BINARY))
  {
    fontFileBuffer.Clear();
    FONT_LOG_MESSAGE(Dali::Integration::Log::ERROR, "Failed to load font file : %s\n", fontPath.c_str());
    return;
  }

  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "PreLoad font file buffer : %u, size : %ld, path : %s\n", static_cast<uint32_t>(fontFileBuffer.Size()), static_cast<long>(fileSize), fontPath.c_str());

  // Cache font file
  mFontFileManager.CacheFontFile(fontPath, std::move(fontFileBuffer), fileSize);
}

void FontClient::Plugin::CacheFontFaceFromFile(const FontPath& fontPath) const
{
  if(fontPath.empty())
  {
    return;
  }

  FT_Face  ftFace;
  FT_Error error = mCacheHandler->mFontFaceManager->LoadFace(mFreeTypeLibrary, fontPath, 0, ftFace);
  if(FT_Err_Ok != error)
  {
    FONT_LOG_MESSAGE(Dali::Integration::Log::ERROR, "Failed to load font face : %s\n", fontPath.c_str());
    return;
  }

  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "PreLoad font new face : %s\n", fontPath.c_str());
}

void FontClient::Plugin::RequestPreProcessAbort()
{
  mPreProcessAbortRequested = true;
}

void FontClient::Plugin::FontPreLoad(const FontPathList& fontPathList, const FontPathList& memoryFontPathList, const bool syncCreation) const
{
  for(const auto& memoryFontPath : memoryFontPathList)
  {
    if(mPreProcessAbortRequested && !syncCreation)
    {
      FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "PreLoad aborted\n");
      return;
    }
    CacheFontDataFromFile(memoryFontPath);
  }

  for(const auto& fontPath : fontPathList)
  {
    if(mPreProcessAbortRequested && !syncCreation)
    {
      FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "PreLoad aborted\n");
      return;
    }
    CacheFontFaceFromFile(fontPath);
  }
}

void FontClient::Plugin::FontPreCache(const FontFamilyList& fallbackFamilyList, const FontFamilyList& extraFamilyList, const FontFamily& localeFamily, const bool syncCreation) const
{
  mCacheHandler->InitDefaultFontDescription();
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "PreCache default font description initialized\n");

  FontFamilyList familyList;
  familyList.reserve(extraFamilyList.size() + 1);

  for(const auto& fallbackFont : fallbackFamilyList)
  {
    if(mPreProcessAbortRequested && !syncCreation)
    {
      FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "PreCache aborted\n");
      return;
    }

    const FallbackFontList* fontList          = nullptr;
    FontDescriptionId fontDescriptionId = 0u;
    FontDescription   fontDescription;
    fontDescription.family = FontFamily(fallbackFont);
    fontDescription.weight = DefaultFontWeight();
    fontDescription.width  = DefaultFontWidth();
    fontDescription.slant  = DefaultFontSlant();

    if(!mCacheHandler->FindFallbackFontList(fontDescription, fontList, {}))
    {
      mCacheHandler->CacheFallbackFontList(fontDescription, fontList, {});
    }
    if(!mCacheHandler->FindValidatedFont(fontDescription, fontDescriptionId, {}))
    {
      mCacheHandler->ValidateFont(fontDescription, fontDescriptionId, {});
    }

    if(!fontList || (extraFamilyList.empty() && localeFamily.empty()))
    {
      continue;
    }

    familyList.clear();
    familyList.insert(familyList.end(), extraFamilyList.begin(), extraFamilyList.end());
    if(!localeFamily.empty())
    {
      familyList.push_back(localeFamily);
    }

    for(auto candidateId : *fontList)
    {
      // Validation only updates physical/validated descriptions. It cannot add
      // fallback queries or move the borrowed list and candidate below.
      const auto& font = mCacheHandler->mFallbackCandidates[candidateId - 1u].description;
      auto it = std::find(familyList.begin(), familyList.end(), font.family);
      if(it != familyList.end())
      {
        if(!mCacheHandler->FindValidatedFont(font, fontDescriptionId, {}))
        {
          mCacheHandler->ValidateFont(font, fontDescriptionId, {});
        }
        familyList.erase(it);
      }
    }
    FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "PreCache fallback list cached : %s\n", fallbackFont.c_str());
  }
}

void FontClient::Plugin::InitDefaultFontDescription() const
{
  mCacheHandler->InitDefaultFontDescription();
}

void FontClient::Plugin::GetDefaultPlatformFontDescription(FontDescription&   fontDescription,
                                                           const std::string& language) const
{
  if(language.empty())
  {
    mCacheHandler->InitDefaultFontDescription();
    fontDescription = mCacheHandler->mDefaultFontDescription;
    return;
  }
  const FontDescription request;
  FontDescriptionId     id = 0u;
  if(!mCacheHandler->FindValidatedFont(request, id, language))
  {
    mCacheHandler->ValidateFont(request, id, language);
  }
  if(id)
  {
    fontDescription = mCacheHandler->mFontDescriptionCache[id - 1u];
  }
  else
  {
    fontDescription = FontDescription();
  }
}

void FontClient::Plugin::GetDefaultFonts(FontList& defaultFonts) const
{
  DALI_LOG_TRACE_METHOD(gFontClientLogFilter);

  mCacheHandler->InitDefaultFonts();
  mCacheHandler->CopyDefaultFonts(defaultFonts);

  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  number of default fonts : [%d]\n", mCacheHandler->mDefaultFonts.size());
}

void FontClient::Plugin::GetSystemFonts(FontList& systemFonts) const
{
  DALI_LOG_TRACE_METHOD(gFontClientLogFilter);

  mCacheHandler->InitSystemFonts();
  systemFonts = mCacheHandler->mSystemFonts;

  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  number of system fonts : [%d]\n", mCacheHandler->mSystemFonts.size());
}

void FontClient::Plugin::GetDescription(FontId           fontId,
                                        FontDescription& fontDescription) const
{
  DALI_LOG_TRACE_METHOD(gFontClientLogFilter);
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  font id : %d\n", fontId);

  const auto identity = mCacheHandler->mFontIdCache.find(fontId - 1u);
  if(identity != mCacheHandler->mFontIdCache.end())
  {
    const auto& fontIdCacheItem = identity->second;
    switch(fontIdCacheItem.type)
    {
      case FontDescription::FACE_FONT:
      {
        if(fontIdCacheItem.descriptionId != 0u)
        {
          fontDescription = mCacheHandler->mFontDescriptionCache[fontIdCacheItem.descriptionId - 1u];
          return;
        }
        break;
      }
      case FontDescription::BITMAP_FONT:
      {
        fontDescription.type = FontDescription::BITMAP_FONT;
        auto it              = mCacheHandler->mBitmapFontCache.find(fontId - 1u);
        if(it != mCacheHandler->mBitmapFontCache.end())
        {
          fontDescription.family = it->second.font.name;
        }
        break;
      }
      default:
      {
        DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  Invalid type of font\n");
        fontDescription.type = FontDescription::INVALID;
        fontDescription.family.clear();
      }
    }
  }

  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  No description found for the font id %d\n", fontId);
}

PointSize26Dot6 FontClient::Plugin::GetPointSize(FontId fontId) const
{
  DALI_LOG_TRACE_METHOD(gFontClientLogFilter);
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  font id : %d\n", fontId);

  PointSize26Dot6 pointSize = TextAbstraction::FontClient::DEFAULT_POINT_SIZE;
  const auto      identity  = mCacheHandler->mFontIdCache.find(fontId - 1u);
  if(identity != mCacheHandler->mFontIdCache.end())
  {
    pointSize = identity->second.type == FontDescription::FACE_FONT
                  ? identity->second.pointSize
                  : mCacheHandler->FindBitmapFontCacheItem(identity->first).GetPointSize();
  }
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  point size : %d\n", pointSize);

  return pointSize;
}

bool FontClient::Plugin::IsCharacterSupportedByFont(FontId fontId, Character character) const
{
  DALI_LOG_TRACE_METHOD(gFontClientLogFilter);
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "    font id : %d\n", fontId);
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  character : %p\n", character);

  bool isSupported   = false;
  auto fontCacheItem = const_cast<FontCacheItemInterface*>(GetCachedFontItem(fontId));
  if(fontCacheItem != nullptr)
  {
    isSupported = fontCacheItem->IsCharacterSupported(mCacheHandler->mFontConfig, character); // May cache
  }

  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  is supported : %s\n", (isSupported ? "true" : "false"));
  return isSupported;
}

const FontCacheItemInterface* FontClient::Plugin::GetCachedFontItem(FontId fontId) const
{
  const auto identity = mCacheHandler->mFontIdCache.find(fontId - 1u);
  if(identity != mCacheHandler->mFontIdCache.end())
  {
    const auto& fontIdCacheItem = identity->second;
    switch(fontIdCacheItem.type)
    {
      case FontDescription::FACE_FONT:
      {
        auto item = mCacheHandler->mFontFaceCache.find(fontId - 1u);
        if(item == mCacheHandler->mFontFaceCache.end())
        {
          try
          {
            if(CreateFont(*fontIdCacheItem.key.path, fontIdCacheItem.pointSize, fontIdCacheItem.key.faceIndex, false,
                          nullptr, fontId) == 0u)
            {
              return nullptr;
            }
          }
          catch(const std::bad_alloc&)
          {
            DALI_LOG_ERROR("Failed to recreate FontId %u: allocation failed\n", fontId);
            return nullptr;
          }
          item = mCacheHandler->mFontFaceCache.find(fontId - 1u);
        }
        mCacheHandler->TouchFontFace(identity->first, fontIdCacheItem);
        return &item->second;
      }
      case FontDescription::BITMAP_FONT:
      {
        return &mCacheHandler->FindBitmapFontCacheItem(fontId - 1u);
      }
      default:
      {
        DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  Invalid type of font\n");
      }
    }
  }
  return nullptr;
}

FontId FontClient::Plugin::FindFontForCharacter(const FallbackFontList& fonts,
                                                Character               character,
                                                PointSize26Dot6         requestedPointSize,
                                                bool                    preferColor,
                                                const std::string&      language) const
{
  FontId fontId            = 0u;
  bool   checkRetainedFont = false;
  for(auto candidateId : fonts)
  {
    const auto&      candidate    = mCacheHandler->mFallbackCandidates[candidateId - 1u];
    const FcCharSet* characterSet = candidate.characterSet;
    if(!characterSet || !FcCharSetHasChar(characterSet, character))
    {
      continue;
    }

    // Legacy revalidates the family; explicit selection preserves the sorted physical match.
    // These loading paths do not mutate fallback queries or the candidate pool,
    // including when a resource load fails and selection advances to the next ID.
    FontId selected =
      language.empty()
        ? GetFontId(candidate.description, requestedPointSize, 0u, nullptr, {})
        : GetFontIdFromDescription(mCacheHandler->CachePhysicalDescription(candidate.description, candidate.characterSet),
                                   requestedPointSize, 0u, nullptr);
    if(selected == 0u)
    {
      continue;
    }
    // Reuse the non-color availability lookup when checking legacy revalidation.
    auto resident = mCacheHandler->mFontFaceCache.end();
    if(!preferColor)
    {
      resident = mCacheHandler->mFontFaceCache.find(selected - 1u);
    }
    if(language.empty() &&
       (resident == mCacheHandler->mFontFaceCache.end() || resident->second.mPath != candidate.description.path))
    {
      // Family revalidation can select another file with different coverage.
      // Preserve that legacy choice only when its physical metadata supports the character.
      const auto& identity = mCacheHandler->FindFontIdCacheItem(selected - 1u);
      if(identity.type == FontDescription::FACE_FONT && *identity.key.path != candidate.description.path &&
         (!identity.descriptionId || !FcCharSetHasChar(mCacheHandler->mCharacterSetCache[identity.descriptionId - 1u], character)))
      {
        selected = GetFontIdFromDescription(mCacheHandler->CachePhysicalDescription(candidate.description, candidate.characterSet),
                                            requestedPointSize, 0u, nullptr);
        if(selected == 0u)
        {
          continue;
        }
        if(!preferColor)
        {
          resident = mCacheHandler->mFontFaceCache.find(selected - 1u);
        }
      }
    }
    // A stable identity may outlive its resource. Avoid touching the LRU again
    // on a non-color resident hit; other cases also include registered bitmap fonts.
    if(resident != mCacheHandler->mFontFaceCache.end())
    {
      fontId = selected;
      break;
    }
    const auto* font = GetCachedFontItem(selected);
    if(!font)
    {
      checkRetainedFont = fontId != 0u;
      continue;
    }
    fontId            = selected;
    checkRetainedFont = false;
    if(!preferColor || font->IsColorFont())
    {
      break;
    }
  }
  // Failed later candidates can still change the description LRU. Recheck an
  // earlier choice only if that search evicted its resource.
  if(checkRetainedFont && mCacheHandler->mFontFaceCache.find(fontId - 1u) == mCacheHandler->mFontFaceCache.end() &&
     !GetCachedFontItem(fontId))
  {
    return 0u;
  }
  return fontId;
}

FontId FontClient::Plugin::FindDefaultFont(Character          character,
                                           PointSize26Dot6    requestedPointSize,
                                           bool               preferColor,
                                           const std::string& language) const
{
  if(language.empty())
  {
    mCacheHandler->InitDefaultFonts();
    return FindFontForCharacter(mCacheHandler->mDefaultFonts, character,
                                requestedPointSize, preferColor, language);
  }
  return FindFallbackFont(character, FontDescription(), requestedPointSize, preferColor, language);
}

FontId FontClient::Plugin::FindFallbackFont(Character              character,
                                            const FontDescription& fontDescription,
                                            PointSize26Dot6        requestedPointSize,
                                            bool                   preferColor,
                                            const std::string&     language) const
{
  FontDescription        systemDescription;
  const FontDescription* query = &fontDescription;
  if(language.empty())
  {
    systemDescription.family = fontDescription.family.empty() ? DefaultFontFamily() : fontDescription.family;
    systemDescription.weight =
      fontDescription.weight == FontWeight::NONE ? DefaultFontWeight() : fontDescription.weight;
    systemDescription.width = fontDescription.width == FontWidth::NONE ? DefaultFontWidth() : fontDescription.width;
    systemDescription.slant = fontDescription.slant == FontSlant::NONE ? DefaultFontSlant() : fontDescription.slant;
    query                   = &systemDescription;
  }
  const FallbackFontList* fonts = nullptr;
  if(!mCacheHandler->FindFallbackFontList(*query, fonts, language))
  {
    mCacheHandler->CacheFallbackFontList(*query, fonts, language);
  }
  return fonts
           ? FindFontForCharacter(*fonts, character, requestedPointSize, preferColor, language)
           : 0u;
}

FontId FontClient::Plugin::GetFontIdByPath(const FontPath& path,
                                           PointSize26Dot6 requestedPointSize,
                                           FaceIndex       faceIndex,
                                           bool            cacheDescription,
                                           Property::Map*  variationsMapPtr) const
{
  DALI_LOG_TRACE_METHOD(gFontClientLogFilter);
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "                path : [%s]\n", path.c_str());
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  requestedPointSize : %d\n", requestedPointSize);

  FontId id = 0u;

  if(nullptr != mFreeTypeLibrary)
  {
    FontId foundId = 0u;
    if(mCacheHandler->FindFontByPath(path, requestedPointSize, faceIndex, variationsMapPtr, foundId))
    {
      id = foundId;
    }
    else
    {
      id = CreateFont(path, requestedPointSize, faceIndex, cacheDescription, variationsMapPtr);
    }
  }

  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  font id : %d\n", id);
  return id;
}

FontId FontClient::Plugin::GetFontId(const FontDescription& fontDescription,
                                     PointSize26Dot6        requestedPointSize,
                                     FaceIndex              faceIndex,
                                     Property::Map*         variationsMapPtr,
                                     const std::string&     language) const
{
  if(!language.empty() && faceIndex != 0u)
  {
    return 0u;
  }
  FontDescription        systemDescription;
  const FontDescription* query = &fontDescription;
  if(language.empty() && fontDescription.family.empty())
  {
    mCacheHandler->InitDefaultFontDescription();
    systemDescription.path   = mCacheHandler->mDefaultFontDescription.path;
    systemDescription.family = mCacheHandler->mDefaultFontDescription.family;
    systemDescription.width  = fontDescription.width;
    systemDescription.weight = fontDescription.weight;
    systemDescription.slant  = fontDescription.slant;
    systemDescription.type   = fontDescription.type;
    query = &systemDescription;
  }
  FontId fontId = 0u;
  if(mCacheHandler->FindBitmapFont(query->family, fontId))
  {
    return fontId;
  }
  FontDescriptionId descriptionId = 0u;
  if(!mCacheHandler->FindValidatedFont(*query, descriptionId, language))
  {
    mCacheHandler->ValidateFont(*query, descriptionId, language);
  }
  return GetFontIdFromDescription(descriptionId, requestedPointSize, faceIndex, variationsMapPtr);
}

FontId FontClient::Plugin::GetFontIdFromDescription(FontDescriptionId fontDescriptionId,
                                                    PointSize26Dot6   requestedPointSize,
                                                    FaceIndex         faceIndex,
                                                    Property::Map*    variationsMapPtr) const
{
  if(fontDescriptionId == 0u || fontDescriptionId > mCacheHandler->mFontDescriptionCache.size())
  {
    return 0u;
  }
  CacheHandler::FontCacheIndex fontCacheIndex = 0u;
  // The description-size key omits FaceIndex. A legacy nonzero request must
  // not supply the identity for a zero-face request, including explicit language.
  if(mCacheHandler->FindFont(fontDescriptionId, requestedPointSize, fontCacheIndex, variationsMapPtr))
  {
    const auto identity = mCacheHandler->mFontIdCache.find(fontCacheIndex);
    if(identity != mCacheHandler->mFontIdCache.end() && identity->second.key.faceIndex == faceIndex)
    {
      return fontCacheIndex + 1u;
    }
  }
  const auto&  description           = mCacheHandler->mFontDescriptionCache[fontDescriptionId - 1u];
  const auto   previousIdentityCount = mCacheHandler->mFontIdCache.size();
  const FontId fontId                = GetFontIdByPath(description.path, requestedPointSize, faceIndex, false, variationsMapPtr);
  if(fontId && mCacheHandler->IsFontIdCacheItemExist(fontId - 1u))
  {
    fontCacheIndex = fontId - 1u;
    auto item      = mCacheHandler->mFontFaceCache.find(fontCacheIndex);
    if(item != mCacheHandler->mFontFaceCache.end() && !item->second.mCharacterSet)
    {
      item->second.mCharacterSet = FcCharSetCopy(mCacheHandler->mCharacterSetCache[fontDescriptionId - 1u]);
    }
    try
    {
      mCacheHandler->CacheFontDescriptionSize(fontDescriptionId, requestedPointSize, variationsMapPtr, fontCacheIndex);
    }
    catch(...)
    {
      if(mCacheHandler->mFontIdCache.size() > previousIdentityCount)
      {
        mCacheHandler->DiscardFontId(fontId);
      }
      else if(mCacheHandler->FindFontIdCacheItem(fontCacheIndex).descriptionSizeManaged)
      {
        mCacheHandler->ReconcileFontFace(fontCacheIndex);
      }
      throw;
    }
  }
  return fontId;
}

FontId FontClient::Plugin::GetFontId(const BitmapFont& bitmapFont) const
{
  // The font id to be returned.
  FontId fontId = 0u;
  if(!mCacheHandler->FindBitmapFont(bitmapFont.name, fontId))
  {
    BitmapFontCacheItem bitmapFontCacheItem(bitmapFont);

    fontId = mCacheHandler->CacheBitmapFontCacheItem(std::move(bitmapFontCacheItem));
  }
  return fontId;
}

void FontClient::Plugin::GetFontMetrics(FontId       fontId,
                                        FontMetrics& metrics) const
{
  const FontCacheItemInterface* fontCacheItem = GetCachedFontItem(fontId);
  if(fontCacheItem != nullptr)
  {
    fontCacheItem->GetFontMetrics(metrics, mDpiVertical);
  }
}

GlyphIndex FontClient::Plugin::GetGlyphIndex(FontId    fontId,
                                             Character charcode) const
{
  const FontCacheItemInterface* fontCacheItem = GetCachedFontItem(fontId);
  if(fontCacheItem != nullptr)
  {
    return fontCacheItem->GetGlyphIndex(charcode);
  }

  return 0u;
}

GlyphIndex FontClient::Plugin::GetGlyphIndex(FontId    fontId,
                                             Character charcode,
                                             Character variantSelector) const
{
  const FontCacheItemInterface* fontCacheItem = GetCachedFontItem(fontId);
  if(fontCacheItem != nullptr)
  {
    return fontCacheItem->GetGlyphIndex(charcode, variantSelector);
  }

  return 0u;
}

bool FontClient::Plugin::GetGlyphMetrics(GlyphInfo* array,
                                         uint32_t   size,
                                         GlyphType  type,
                                         bool       horizontal) const
{
  if(VECTOR_GLYPH == type)
  {
    return GetVectorMetrics(array, size, horizontal);
  }

  return GetBitmapMetrics(array, size, horizontal);
}

bool FontClient::Plugin::GetBitmapMetrics(GlyphInfo* array,
                                          uint32_t   size,
                                          bool       horizontal) const
{
  bool success(size > 0u);

  for(unsigned int i = 0; i < size; ++i)
  {
    GlyphInfo& glyph = array[i];

    const FontCacheItemInterface* fontCacheItem = GetCachedFontItem(glyph.fontId);
    if(fontCacheItem != nullptr)
    {
      success &= fontCacheItem->GetGlyphMetrics(glyph, mDpiVertical, horizontal);
    }
    // Check if it's an embedded image.
    else if((0u == glyph.fontId) && (0u != glyph.index) && (glyph.index <= mCacheHandler->mEmbeddedItemCache.size()))
    {
      mCacheHandler->mEmbeddedItemCache[glyph.index - 1u].GetGlyphMetrics(glyph);
    }
    else
    {
      success = false;
    }
  }

  return success;
}

bool FontClient::Plugin::GetVectorMetrics(GlyphInfo* array,
                                          uint32_t   size,
                                          bool       horizontal) const
{
#ifdef ENABLE_VECTOR_BASED_TEXT_RENDERING
  bool success(true);

  for(unsigned int i = 0u; i < size; ++i)
  {
    FontId fontId = array[i].fontId;
    auto*  item   = GetFontType(fontId) == FontDescription::FACE_FONT ? GetCachedFontItem(fontId) : nullptr;
    if(item)
    {
      auto& font = *const_cast<FontFaceCacheItem*>(static_cast<const FontFaceCacheItem*>(item));

      if(!font.mVectorFontId)
      {
        font.mVectorFontId = mVectorFontCache->GetFontId(font.mPath);
      }

      mVectorFontCache->GetGlyphMetrics(font.mVectorFontId, array[i]);
      // Vector glyphs are shared by path and can outlive a FontClient clear.
      // Their cached metrics must not replace the caller's current identity.
      array[i].fontId = fontId;

      // Vector metrics are in EMs, convert to pixels
      const float scale = (static_cast<float>(font.mRequestedPointSize) * FROM_266) * static_cast<float>(mDpiVertical) / POINTS_PER_INCH;
      array[i].width *= scale;
      array[i].height *= scale;
      array[i].xBearing *= scale;
      array[i].yBearing *= scale;
      array[i].advance *= scale;
    }
    else
    {
      success = false;
    }
  }

  return success;
#else
  return false;
#endif
}

void FontClient::Plugin::CreateBitmap(FontId fontId, GlyphIndex glyphIndex, bool isItalicRequired, bool isBoldRequired, Dali::TextAbstraction::GlyphBufferData& data, int outlineWidth) const
{
  // Width/height are desired bitmap dimensions on input. A reused result must
  // release only its owned buffer before the cache lookup can evict it.
  if(data.buffer || data.isBufferOwned)
  {
    const uint32_t desiredWidth  = data.width;
    const uint32_t desiredHeight = data.height;
    if(data.isBufferOwned)
    {
      free(data.buffer);
    }
    data        = GlyphBufferData{};
    data.width  = desiredWidth;
    data.height = desiredHeight;
  }
  data.isColorBitmap                          = false;
  data.isColorEmoji                           = false;
  const FontCacheItemInterface* fontCacheItem = GetCachedFontItem(fontId);
  if(fontCacheItem != nullptr)
  {
    fontCacheItem->CreateBitmap(glyphIndex, data, outlineWidth, isItalicRequired, isBoldRequired);
  }
  else if((fontId == 0u) && (0u != glyphIndex) && (glyphIndex <= mCacheHandler->mEmbeddedItemCache.size()))
  {
    // It's an embedded item.
    mCacheHandler->mEmbeddedItemCache[glyphIndex - 1u].CreateBitmap(mCacheHandler->mPixelBufferCache, data);
  }
  if(!data.buffer)
  {
    data = GlyphBufferData{};
  }
}

PixelData FontClient::Plugin::CreateBitmap(FontId fontId, GlyphIndex glyphIndex, int outlineWidth) const
{
  TextAbstraction::GlyphBufferData data;

  CreateBitmap(fontId, glyphIndex, false, false, data, outlineWidth);

  // Metrics may exist without pixels (for example, a space or an empty .notdef).
  // Do not allocate or transfer a buffer unless there is a bitmap to return.
  if(!data.buffer || data.width == 0u || data.height == 0u)
  {
    return Dali::PixelData();
  }

  // If data is compressed or not owned buffer, copy this.
  if(!data.isBufferOwned || data.compressionType != TextAbstraction::GlyphBufferData::CompressionType::NO_COMPRESSION)
  {
    uint8_t* newBuffer = (uint8_t*)malloc(data.width * data.height * Pixel::GetBytesPerPixel(data.format));
    if(DALI_UNLIKELY(!newBuffer))
    {
      DALI_LOG_ERROR("malloc is failed. request malloc size : %u x %u x %u\n", data.width, data.height, Pixel::GetBytesPerPixel(data.format));
      return Dali::PixelData();
    }

    TextAbstraction::GlyphBufferData::Decompress(data, newBuffer);
    if(data.isBufferOwned)
    {
      free(data.buffer);
    }

    data.buffer          = newBuffer;
    data.isBufferOwned   = true;
    data.compressionType = TextAbstraction::GlyphBufferData::CompressionType::NO_COMPRESSION;
  }

  PixelData pixelData = PixelData::New(data.buffer,
                                       data.width * data.height * Pixel::GetBytesPerPixel(data.format),
                                       data.width,
                                       data.height,
                                       data.format,
                                       PixelData::FREE);
  data.isBufferOwned  = false;
  return pixelData;
}

void FontClient::Plugin::CreateVectorBlob(FontId fontId, GlyphIndex glyphIndex, VectorBlob*& blob, unsigned int& blobLength, unsigned int& nominalWidth, unsigned int& nominalHeight) const
{
  blob       = nullptr;
  blobLength = 0;

#ifdef ENABLE_VECTOR_BASED_TEXT_RENDERING

  auto* item = GetFontType(fontId) == FontDescription::FACE_FONT ? GetCachedFontItem(fontId) : nullptr;
  if(item)
  {
    const auto fontCacheIndex = fontId - 1u;
    auto&      font           = *const_cast<FontFaceCacheItem*>(static_cast<const FontFaceCacheItem*>(item));
    if(!font.mVectorFontId)
    {
      font.mVectorFontId = mVectorFontCache->GetFontId(font.mPath);
    }

    mVectorFontCache->GetVectorBlob(font.mVectorFontId, fontCacheIndex, glyphIndex, blob, blobLength, nominalWidth, nominalHeight);
  }
#endif
}

const GlyphInfo& FontClient::Plugin::GetEllipsisGlyph(PointSize26Dot6    requestedPointSize,
                                                      const std::string& language) const
{
  using EllipsisCacheIndex              = CacheHandler::EllipsisCacheIndex;
  using EllipsisItem                    = CacheHandler::EllipsisItem;
  EllipsisCacheIndex ellipsisCacheIndex = 0u;

  if(!mCacheHandler->FindEllipsis(requestedPointSize, ellipsisCacheIndex, language))
  {
    // No glyph has been found. Create one.
    EllipsisItem item;

    item.requestedPointSize = requestedPointSize;
    item.language           = language;

    // Find a font for the ellipsis glyph.
    item.glyph.fontId = FindDefaultFont(ELLIPSIS_CHARACTER, requestedPointSize, false, language);
    if(item.glyph.fontId == 0u)
    {
      static const GlyphInfo unavailable;
      return unavailable;
    }

    // Set the character index to access the glyph inside the font.
    item.glyph.index = GetGlyphIndex(item.glyph.fontId, ELLIPSIS_CHARACTER);

    // Get glyph informations.
    if(item.glyph.index == 0u || !GetBitmapMetrics(&item.glyph, 1u, true))
    {
      // A stable identity can outlive its resident face. Retry incomplete
      // requests instead of caching a missing glyph or unavailable metrics.
      static const GlyphInfo unavailable;
      return unavailable;
    }

    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  glyph id %d found in the cache.\n", item.glyph.index);
    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "      font %d.\n", item.glyph.fontId);

    // EllipsisCacheIndex is stored in item.index.
    ellipsisCacheIndex = mCacheHandler->CacheEllipsis(std::move(item));
    if(!mCacheHandler->mEllipsisCache.empty())
    {
      mCacheHandler->mEllipsisCache.back().index = ellipsisCacheIndex;
    }
  }
  return mCacheHandler->mEllipsisCache[ellipsisCacheIndex].glyph;
}

bool FontClient::Plugin::IsColorGlyph(FontId fontId, GlyphIndex glyphIndex) const
{
  const FontCacheItemInterface* fontCacheItem = GetCachedFontItem(fontId);
  return fontCacheItem && fontCacheItem->IsColorGlyph(glyphIndex);
}

bool FontClient::Plugin::IsColorFont(FontId fontId) const
{
  const FontCacheItemInterface* fontCacheItem = GetCachedFontItem(fontId);
  return fontCacheItem && fontCacheItem->IsColorFont();
}

bool FontClient::Plugin::IsRenderableColrV1Font(FontId fontId) const
{
  const FontCacheItemInterface* fontCacheItem = GetCachedFontItem(fontId);
  return fontCacheItem && fontCacheItem->IsRenderableColrV1Font();
}

bool FontClient::Plugin::IsRenderableColrV1Glyph(FontId fontId, GlyphIndex glyphIndex) const
{
  const FontCacheItemInterface* fontCacheItem = GetCachedFontItem(fontId);
  return fontCacheItem && fontCacheItem->IsRenderableColrV1Glyph(glyphIndex);
}

FT_FaceRec_* FontClient::Plugin::GetFreetypeFace(FontId fontId) const
{
  const FontCacheItemInterface* fontCacheItem = GetCachedFontItem(fontId);
  if(fontCacheItem != nullptr)
  {
    return fontCacheItem->GetTypeface();
  }
  return nullptr;
}

FontDescription::Type FontClient::Plugin::GetFontType(FontId fontId) const
{
  const auto identity = mCacheHandler->mFontIdCache.find(fontId - 1u);
  if(identity != mCacheHandler->mFontIdCache.end())
  {
    return identity->second.type;
  }
  return FontDescription::INVALID;
}

bool FontClient::Plugin::AddCustomFontDirectory(const FontPath& path)
{
  FcConfig* config = mCacheHandler->GetFontConfig();
  // Preserve the directory list and registration result, including invalid paths.
  mCacheHandler->mCustomFontDirectories.push_back(path);
  const bool registered = config && FcConfigAppFontAddDir(config, reinterpret_cast<const FcChar8*>(path.c_str()));
  mCacheHandler->ClearSelectionCache(false);
  mCacheHandler->mSystemFonts.clear();
  if(!registered)
  {
    mCacheHandler->mFontConfigReloadNeeded = true;
  }
  return registered;
}

const FontPathList& FontClient::Plugin::GetCustomFontDirectories()
{
  return mCacheHandler->mCustomFontDirectories;
}

HarfBuzzFontHandle FontClient::Plugin::GetHarfBuzzFont(FontId fontId) const
{
  FontCacheItemInterface* fontCacheItem = const_cast<FontCacheItemInterface*>(GetCachedFontItem(fontId));
  if(fontCacheItem != nullptr)
  {
    auto& identity = mCacheHandler->FindFontIdCacheItem(fontId - 1u);
    if(identity.type == FontDescription::FACE_FONT)
    {
      auto&      font     = *static_cast<FontFaceCacheItem*>(fontCacheItem);
      const bool creating = !font.mHarfBuzzProxyFont || font.mHarfBuzzProxyFont->mHorizontalDpi != mDpiHorizontal ||
                            font.mHarfBuzzProxyFont->mVerticalDpi != mDpiVertical;
      auto  handle       = font.GetHarfBuzzFont(mDpiHorizontal, mDpiVertical);
      auto* harfBuzzFont = reinterpret_cast<hb_font_t*>(handle);
      if(creating && harfBuzzFont && harfBuzzFont != hb_font_get_empty() &&
         hb_font_get_face(harfBuzzFont) != hb_face_get_empty())
      {
        if(identity.harfBuzzScaleCached && identity.horizontalDpi == mDpiHorizontal &&
           identity.verticalDpi == mDpiVertical)
        {
          hb_font_set_scale(harfBuzzFont, identity.harfBuzzScaleX, identity.harfBuzzScaleY);
        }
        else
        {
          hb_font_get_scale(harfBuzzFont, &identity.harfBuzzScaleX, &identity.harfBuzzScaleY);
          identity.horizontalDpi       = mDpiHorizontal;
          identity.verticalDpi         = mDpiVertical;
          identity.harfBuzzScaleCached = true;
        }
      }
      return handle;
    }
    return fontCacheItem->GetHarfBuzzFont(mDpiHorizontal, mDpiVertical);
  }
  return nullptr;
}

GlyphIndex FontClient::Plugin::CreateEmbeddedItem(const TextAbstraction::FontClient::EmbeddedItemDescription& description, Pixel::Format& pixelFormat) const
{
  EmbeddedItem embeddedItem;

  embeddedItem.pixelBufferId = 0u;
  embeddedItem.width         = description.width;
  embeddedItem.height        = description.height;

  pixelFormat = Pixel::A8;

  if(!description.url.empty())
  {
    // Check if the url is in the cache.
    Dali::PixelBuffer pixelBuffer;
    if(!mCacheHandler->FindEmbeddedPixelBufferId(description.url, embeddedItem.pixelBufferId))
    {
      // The pixel buffer is not in the cache. Create one and cache it.
      embeddedItem.pixelBufferId = mCacheHandler->CacheEmbeddedPixelBuffer(description.url);
    }

    if((embeddedItem.pixelBufferId > 0u) && (embeddedItem.pixelBufferId - 1u) < mCacheHandler->mPixelBufferCache.size())
    {
      // Retrieve the pixel buffer from the cache to set the pixel format.
      pixelBuffer = mCacheHandler->mPixelBufferCache[embeddedItem.pixelBufferId - 1u].pixelBuffer;
    }

    if(pixelBuffer)
    {
      // Set the size of the embedded item if it has not been set.
      if(0u == embeddedItem.width)
      {
        embeddedItem.width = static_cast<unsigned int>(pixelBuffer.GetWidth());
      }

      if(0u == embeddedItem.height)
      {
        embeddedItem.height = static_cast<unsigned int>(pixelBuffer.GetHeight());
      }

      // Set the pixel format.
      pixelFormat = pixelBuffer.GetPixelFormat();
    }
  }

  // Find if the same embeddedItem has already been created.
  GlyphIndex index = 0u;
  if(!mCacheHandler->FindEmbeddedItem(embeddedItem.pixelBufferId, embeddedItem.width, embeddedItem.height, index))
  {
    index = mCacheHandler->CacheEmbeddedItem(std::move(embeddedItem));
  }
  return index;
}

void FontClient::Plugin::EnableAtlasLimitation(bool enabled)
{
  mIsAtlasLimitationEnabled = enabled;
}

bool FontClient::Plugin::IsAtlasLimitationEnabled() const
{
  return mIsAtlasLimitationEnabled;
}

Size FontClient::Plugin::GetMaximumTextAtlasSize() const
{
  return TextAbstraction::FontClient::MAX_TEXT_ATLAS_SIZE;
}

Size FontClient::Plugin::GetDefaultTextAtlasSize() const
{
  return TextAbstraction::FontClient::DEFAULT_TEXT_ATLAS_SIZE;
}

Size FontClient::Plugin::GetCurrentMaximumBlockSizeFitInAtlas() const
{
  return mCurrentMaximumBlockSizeFitInAtlas;
}

bool FontClient::Plugin::SetCurrentMaximumBlockSizeFitInAtlas(const Size& currentMaximumBlockSizeFitInAtlas)
{
  bool            isChanged        = false;
  const Size&     maxTextAtlasSize = TextAbstraction::FontClient::MAX_TEXT_ATLAS_SIZE;
  const uint16_t& padding          = TextAbstraction::FontClient::PADDING_TEXT_ATLAS_BLOCK;

  if(currentMaximumBlockSizeFitInAtlas.width <= maxTextAtlasSize.width - padding && currentMaximumBlockSizeFitInAtlas.height <= maxTextAtlasSize.height - padding)
  {
    mCurrentMaximumBlockSizeFitInAtlas = currentMaximumBlockSizeFitInAtlas;
    isChanged                          = true;
  }

  return isChanged;
}

uint32_t FontClient::Plugin::GetNumberOfPointsPerOneUnitOfPointSize() const
{
  return TextAbstraction::FontClient::NUMBER_OF_POINTS_PER_ONE_UNIT_OF_POINT_SIZE;
}

FontId FontClient::Plugin::CreateScalableFaceFont(FT_Face                                 ftFace,
                                                  const FontPath&                         path,
                                                  PointSize26Dot6&                        requestedPointSize,
                                                  FaceIndex                               faceIndex,
                                                  Property::Map*                          variationsMapPtr,
                                                  bool                                    hasColorTables,
                                                  const FontFaceManager::ColorFontInfo&   colorInfo,
                                                  FontFaceManager::ColorFontRenderability renderability,
                                                  PointSize26Dot6                         identityPointSize,
                                                  FontId                                  restoredFontId) const
{
  FontId fontId = 0u;

  std::size_t                 variationsHash = 0u;
  std::vector<FT_Fixed>       freeTypeCoords;
  std::vector<hb_variation_t> harfBuzzVariations;
  if(restoredFontId != 0u)
  {
    const auto& identity = mCacheHandler->FindFontIdCacheItem(restoredFontId - 1u);
    variationsHash       = identity.key.variationsHash;
    if(identity.variations)
    {
      const auto& variations = *identity.variations;
      freeTypeCoords         = variations.freeTypeCoords;
      harfBuzzVariations     = variations.harfBuzzVariations;
    }
  }
  else if(variationsMapPtr)
  {
    variationsHash = variationsMapPtr->GetHash();
    mCacheHandler->mFontFaceManager->BuildVariations(ftFace, variationsMapPtr, freeTypeCoords, harfBuzzVariations);
  }

  FT_Error error;
  if(mIsAtlasLimitationEnabled && restoredFontId == 0u)
  {
    auto        requestedPointSizeBackup = requestedPointSize;
    const Size& maxSizeFitInAtlas        = GetCurrentMaximumBlockSizeFitInAtlas();
    error                                = SearchOnProperPointSize(ftFace, mCacheHandler->GetFontFaceManager(), maxSizeFitInAtlas, requestedPointSize, variationsHash, freeTypeCoords);

    if(requestedPointSize != requestedPointSizeBackup)
    {
      DALI_LOG_DEBUG_INFO(" The requested-point-size : %d, is reduced to point-size : %d\n", requestedPointSizeBackup, requestedPointSize);
    }
  }
  else
  {
    error = mCacheHandler->mFontFaceManager->ActivateFace(ftFace, requestedPointSize, variationsHash, freeTypeCoords);
  }

  if(FT_Err_Ok == error)
  {
    FT_Size_Metrics& ftMetrics = ftFace->size->metrics;

    FontMetrics metrics(static_cast<float>(ftMetrics.ascender) * FROM_266,
                        static_cast<float>(ftMetrics.descender) * FROM_266,
                        static_cast<float>(ftMetrics.height) * FROM_266,
                        static_cast<float>(ftFace->underline_position) * FROM_266,
                        static_cast<float>(ftFace->underline_thickness) * FROM_266);

    FontFaceCacheItem fontFaceCacheItem(mFreeTypeLibrary, ftFace, mCacheHandler->GetFontFaceManager(), mCacheHandler->GetGlyphCacheManager(), mCacheHandler->GetColorGlyphColrRasterizer(), path, requestedPointSize, faceIndex, metrics, variationsHash, std::move(freeTypeCoords), std::move(harfBuzzVariations), hasColorTables, colorInfo, renderability);

    fontId = mCacheHandler->CacheFontFaceCacheItem(std::move(fontFaceCacheItem), identityPointSize, restoredFontId);
  }
  else
  {
    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  FreeType Set_Char_Size error: %d for pointSize %d\n", error, requestedPointSize);
  }

  return fontId;
}

FontId FontClient::Plugin::CreateFont(const FontPath& path,
                                      PointSize26Dot6 requestedPointSize,
                                      FaceIndex       faceIndex,
                                      bool            cacheDescription,
                                      Property::Map*  variationsMapPtr,
                                      FontId          restoredFontId) const
{
  DALI_LOG_TRACE_METHOD(gFontClientLogFilter);
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "                path : [%s]\n", path.c_str());
  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  requestedPointSize : %d\n", requestedPointSize);

  const PointSize26Dot6 identityPointSize = requestedPointSize;
  FontId   fontId = 0u;
  FT_Face  ftFace;
  FT_Error error;

  error = mCacheHandler->mFontFaceManager->LoadFace(mFreeTypeLibrary, path, 0, ftFace);
  if(FT_Err_Ok == error)
  {
    // Use cached color font metadata from FaceCacheData (computed once at LoadFace time).
    // This avoids repeated FT_Load_Sfnt_Table() calls when the same face
    // is used with different point sizes.
    FontFaceManager::ColorFontInfo          colorInfo;
    FontFaceManager::ColorFontRenderability renderability = FontFaceManager::ColorFontRenderability::NotColorFont;
    mCacheHandler->mFontFaceManager->GetColorFontInfo(path, colorInfo, renderability);

    // hasColorTables: true if any color tables detected (including not-renderable ones)
    const bool hasColorTables = (renderability != FontFaceManager::ColorFontRenderability::NotColorFont);

    if(renderability == FontFaceManager::ColorFontRenderability::RenderableBitmap)
    {
      // ---- RenderableBitmap: legacy CBDT/CBLC bitmap color emoji ----
      const int fixedSizeIndex = restoredFontId != 0u
                                   ? mCacheHandler->FindFontIdCacheItem(restoredFontId - 1u).fixedSizeIndex
                                   : mCacheHandler->mFontFaceManager->FindFixedSizeIndex(ftFace, requestedPointSize);
      error                    = mCacheHandler->mFontFaceManager->SelectFixedSize(ftFace, requestedPointSize, fixedSizeIndex);
      if(FT_Err_Ok == error)
      {
        FT_Size_Metrics& ftMetrics = ftFace->size->metrics;

        FontMetrics metrics(static_cast<float>(ftMetrics.ascender) * FROM_266,
                            static_cast<float>(ftMetrics.descender) * FROM_266,
                            static_cast<float>(ftMetrics.height) * FROM_266,
                            static_cast<float>(ftFace->underline_position) * FROM_266,
                            static_cast<float>(ftFace->underline_thickness) * FROM_266);

        const float fixedWidth  = static_cast<float>(ftFace->available_sizes[fixedSizeIndex].width);
        const float fixedHeight = static_cast<float>(ftFace->available_sizes[fixedSizeIndex].height);

        FontFaceCacheItem fontFaceCacheItem(mFreeTypeLibrary, ftFace, mCacheHandler->GetFontFaceManager(), mCacheHandler->GetGlyphCacheManager(), mCacheHandler->GetColorGlyphColrRasterizer(), path, requestedPointSize, faceIndex, metrics, fixedSizeIndex, fixedWidth, fixedHeight, hasColorTables, colorInfo, renderability);

        fontId = mCacheHandler->CacheFontFaceCacheItem(std::move(fontFaceCacheItem), identityPointSize, restoredFontId,
                                                       variationsMapPtr ? variationsMapPtr->GetHash() : 0u);
      }
      else
      {
        DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  FreeType Select_Size error: %d for pointSize %d\n", error, requestedPointSize);
      }
    }
    else if(renderability == FontFaceManager::ColorFontRenderability::RenderableColrV1)
    {
      // ---- RenderableColrV1: scalable COLRv1 color font ----
      fontId = CreateScalableFaceFont(ftFace, path, requestedPointSize, faceIndex, variationsMapPtr, hasColorTables,
                                      colorInfo, renderability, identityPointSize, restoredFontId);
    }
    else if(renderability == FontFaceManager::ColorFontRenderability::NotRenderableColorFont)
    {
      // ---- NotRenderableColorFont: has color tables but no renderer available ----
      // Do NOT return fontId 0. CreateFont callers expect a valid FontId.
      DALI_LOG_RELEASE_INFO("NotRenderableColorFont path:%s renderability:%d COLR:%d CPAL:%d SVG:%d CBDT:%d CBLC:%d sbix:%d action:outline-fallback\n",
                            path.c_str(), static_cast<int>(renderability),
                            static_cast<int>(colorInfo.hasCOLR), static_cast<int>(colorInfo.hasCPAL),
                            static_cast<int>(colorInfo.hasSVG), static_cast<int>(colorInfo.hasCBDT),
                            static_cast<int>(colorInfo.hasCBLC), static_cast<int>(colorInfo.hasSbix));

      // Use scalable outline fallback. It may produce empty glyphs for color-only fonts.
      fontId = CreateScalableFaceFont(ftFace, path, requestedPointSize, faceIndex, variationsMapPtr, hasColorTables,
                                      colorInfo, renderability, identityPointSize, restoredFontId);
    }
    else if(mCacheHandler->mFontFaceManager->IsBitmapFont(ftFace))
    {
      // ---- NotColorFont + IsBitmapFont: non-color bitmap font ----
      const int fixedSizeIndex = restoredFontId != 0u
                                   ? mCacheHandler->FindFontIdCacheItem(restoredFontId - 1u).fixedSizeIndex
                                   : mCacheHandler->mFontFaceManager->FindFixedSizeIndex(ftFace, requestedPointSize);
      error                    = mCacheHandler->mFontFaceManager->SelectFixedSize(ftFace, requestedPointSize, fixedSizeIndex);
      if(FT_Err_Ok == error)
      {
        FT_Size_Metrics& ftMetrics = ftFace->size->metrics;

        FontMetrics metrics(static_cast<float>(ftMetrics.ascender) * FROM_266,
                            static_cast<float>(ftMetrics.descender) * FROM_266,
                            static_cast<float>(ftMetrics.height) * FROM_266,
                            static_cast<float>(ftFace->underline_position) * FROM_266,
                            static_cast<float>(ftFace->underline_thickness) * FROM_266);

        const float fixedWidth  = static_cast<float>(ftFace->available_sizes[fixedSizeIndex].width);
        const float fixedHeight = static_cast<float>(ftFace->available_sizes[fixedSizeIndex].height);

        FontFaceCacheItem fontFaceCacheItem(mFreeTypeLibrary, ftFace, mCacheHandler->GetFontFaceManager(), mCacheHandler->GetGlyphCacheManager(), mCacheHandler->GetColorGlyphColrRasterizer(), path, requestedPointSize, faceIndex, metrics, fixedSizeIndex, fixedWidth, fixedHeight, hasColorTables, colorInfo, renderability);

        fontId = mCacheHandler->CacheFontFaceCacheItem(std::move(fontFaceCacheItem), identityPointSize, restoredFontId,
                                                       variationsMapPtr ? variationsMapPtr->GetHash() : 0u);
      }
      else
      {
        DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  FreeType Select_Size error: %d for pointSize %d\n", error, requestedPointSize);
      }
    }
    else
    {
      // ---- NotColorFont + scalable: normal scalable outline font ----
      fontId = CreateScalableFaceFont(ftFace, path, requestedPointSize, faceIndex, variationsMapPtr, hasColorTables,
                                      colorInfo, renderability, identityPointSize, restoredFontId);
    }

    if(0u != fontId)
    {
      if(cacheDescription)
      {
        DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  Cache Font Path at font id : %d [%s]\n", fontId, path.c_str());
        try
        {
          mCacheHandler->CacheFontPath(ftFace, fontId, identityPointSize, variationsMapPtr, path);
        }
        catch(...)
        {
          mCacheHandler->DiscardFontId(fontId);
          throw;
        }
      }
    }
  }
  else
  {
    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  FreeType New_Face error: %d for [%s]\n", error, path.c_str());
  }

  DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "  font id : %d\n", fontId);
  return fontId;
}

bool FontClient::Plugin::IsScalable(const FontPath& path) const
{
  bool isScalable = false;

  FT_Face ftFace = nullptr;
  int     error  = FT_New_Face(mFreeTypeLibrary,
                               path.c_str(),
                               0,
                               &ftFace);
  if(FT_Err_Ok != error)
  {
    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "FontClient::Plugin::IsScalable. FreeType Cannot check font: %s\n", path.c_str());
  }
  else
  {
    isScalable = ftFace->face_flags & FT_FACE_FLAG_SCALABLE;
  }

  if(ftFace)
  {
    FT_Done_Face(ftFace);
  }

  return isScalable;
}

bool FontClient::Plugin::IsScalable(const FontDescription& fontDescription) const
{
  mCacheHandler->InitDefaultFontDescription();
  if(!mCacheHandler->GetFontConfig())
  {
    return false;
  }
  // Create a font pattern.
  FcPattern* fontFamilyPattern = CreateFontFamilyPattern(mCacheHandler->mFontConfig, fontDescription, mCacheHandler->mSystemLocale, false); // Creates a font pattern that needs to be destroyed by calling FcPatternDestroy.

  if(!fontFamilyPattern)
  {
    return false;
  }
  FcResult result = FcResultMatch;

  // match the pattern
  FcPattern* match      = FcFontMatch(mCacheHandler->mFontConfig, fontFamilyPattern, &result); // Creates a font pattern that needs to be destroyed by calling FcPatternDestroy.
  bool       isScalable = false;

  if(match)
  {
    // Get the path to the font file name.
    FontPath path;
    GetFcString(match, FC_FILE, path);
    isScalable = IsScalable(path);
  }
  else
  {
    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "FontClient::Plugin::IsScalable. FreeType Cannot check font: [%s]\n", fontDescription.family.c_str());
  }

  // Destroys the created patterns.
  FcPatternDestroy(match);
  FcPatternDestroy(fontFamilyPattern);

  return isScalable;
}

void FontClient::Plugin::GetFixedSizes(const FontPath& path, Vector<PointSize26Dot6>& sizes) const
{
  // Empty the caller container
  sizes.Clear();

  FT_Face ftFace = nullptr;
  int     error  = FT_New_Face(mFreeTypeLibrary,
                               path.c_str(),
                               0,
                               &ftFace);
  if(FT_Err_Ok != error)
  {
    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "FontClient::Plugin::GetFixedSizes. FreeType Cannot check font path : [%s]\n", path.c_str());
  }

  if(ftFace)
  {
    // Fetch the number of fixed sizes available
    if(ftFace->num_fixed_sizes && ftFace->available_sizes)
    {
      for(int i = 0; i < ftFace->num_fixed_sizes; ++i)
      {
        sizes.PushBack(ftFace->available_sizes[i].size);
      }
    }

    FT_Done_Face(ftFace);
  }
}

void FontClient::Plugin::GetFixedSizes(const FontDescription&   fontDescription,
                                       Vector<PointSize26Dot6>& sizes) const
{
  sizes.Clear();
  mCacheHandler->InitDefaultFontDescription();
  if(!mCacheHandler->GetFontConfig())
  {
    return;
  }
  // Create a font pattern.
  FcPattern* fontFamilyPattern = CreateFontFamilyPattern(mCacheHandler->mFontConfig, fontDescription, mCacheHandler->mSystemLocale, false); // Creates a font pattern that needs to be destroyed by calling FcPatternDestroy.

  if(!fontFamilyPattern)
  {
    return;
  }
  FcResult result = FcResultMatch;

  // match the pattern
  FcPattern* match = FcFontMatch(mCacheHandler->mFontConfig, fontFamilyPattern, &result); // Creates a font pattern that needs to be destroyed by calling FcPatternDestroy.

  if(match)
  {
    // Get the path to the font file name.
    FontPath path;
    GetFcString(match, FC_FILE, path);
    GetFixedSizes(path, sizes);
  }
  else
  {
    DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "FontClient::Plugin::GetFixedSizes. FreeType Cannot check font: [%s]\n", fontDescription.family.c_str());
  }

  // Destroys the created patterns.
  FcPatternDestroy(match);
  FcPatternDestroy(fontFamilyPattern);
}

bool FontClient::Plugin::HasItalicStyle(FontId fontId) const
{
  const FontCacheItemInterface* fontCacheItem = GetCachedFontItem(fontId);
  if(fontCacheItem != nullptr)
  {
    return fontCacheItem->HasItalicStyle();
  }
  return false;
}

} //namespace DALI_NAMESPACE::TextAbstraction::Internal
