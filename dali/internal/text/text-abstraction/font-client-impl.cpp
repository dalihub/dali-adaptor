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
#include <dali/internal/text/text-abstraction/font-client-impl.h>

// EXTERNAL INCLUDES
#include <condition_variable>
#include <mutex>
#include <thread>
#if defined(VCONF_ENABLED)
#include <vconf.h>
#endif

// INTERNAL INCLUDES
#include <dali/devel-api/adaptor-framework/thread-settings.h>
#include <dali/devel-api/common/singleton-service.h>
#include <dali/internal/system/common/locale-context.h>
#include <dali/internal/text/text-abstraction/font-client-log.h>
#include <dali/internal/text/text-abstraction/plugin/font-client-plugin-impl.h>
#include <dali/internal/window-system/common/window-system-impl.h>

#include <dali/devel-api/text-abstraction/glyph-info.h>

namespace DALI_NAMESPACE
{
namespace TextAbstraction
{
namespace Internal
{
namespace
{
static constexpr Dali::TypeInfoId gSingletonTypeInfoId = DALI_TYPE_ID(Dali::TextAbstraction::FontClient);

class FontThread
{
  /*
   * There are cases in the candidate process where the font thread is
   * no UI or when the font client is not used.
   * In such cases, we can ensure the join of the font thread
   * by calling the join method in the destructor of this class.
   */
public:
  FontThread() = default;
  ~FontThread()
  {
    try
    {
      if(mThread.joinable())
      {
        mThread.join();
      }
    }
    catch(const std::exception& ex)
    {
      DALI_LOG_ERROR("Exception during thread join : %s\n", ex.what());
    }
  }
  std::thread mThread{};
};

std::mutex gPreCreatedFontClientMutex; ///< Mutex for FontThread and gPreCreatedFontClient.

static FontThread              gPreCacheThread{}; ///< Must be changed under gPreCreatedFontClientMutex
static FontThread              gPreLoadThread{};  ///< Must be changed under gPreCreatedFontClientMutex
static std::mutex              gMutex;
static std::condition_variable gPreCacheCond;
static std::condition_variable gPreLoadCond;
static bool                    gPreProcessSyncCreation     = true;
static bool                    gPreCacheThreadReady        = false;
static bool                    gPreLoadThreadReady         = false;
static bool                    gDesignCompatibilityEnabled = false;

/* TODO: This is to prevent duplicate calls of font pre-cache.
 * We may support this later, but currently we can't guarantee the behaviour
 * if there is a pre-cache call from the user after the font client has been created. */

bool gFontPreCacheAvailable = true; ///< Must be changed under gPreCreatedFontClientMutex
bool gFontPreLoadAvailable  = true; ///< Must be changed under gPreCreatedFontClientMutex

Dali::TextAbstraction::FontClient gPreCreatedFontClient{}; ///< Must be changed under gPreCreatedFontClientMutex
// Resolve the legacy process fallback on the owning thread, before a worker
// can lazily create the plugin. Explicit snapshot overloads never call setlocale.
std::string GetSystemLocaleSnapshot()
{
  const auto& locale = Dali::Internal::Adaptor::Locale::GetLocaleName();
  if(!locale.empty())
  {
    // The legacy language getter retains an encoding suffix when no region
    // separator exists. Preserve it: Fontconfig treats "en.UTF-8" and "en"
    // differently when merging the startup environment's default language.
    const auto& language = Dali::Internal::Adaptor::Locale::GetLanguageCode();
    return language.find('.') != std::string::npos ? language : locale;
  }
  const char* processLocale = setlocale(LC_MESSAGES, nullptr);
  return processLocale ? processLocale : "C";
}
} // namespace

FontClient::FontClient()
: mPlugin(nullptr),
  mFontFileManager(),
  mSystemLocale(GetSystemLocaleSnapshot()),
  mDpiHorizontal(0),
  mDpiVertical(0)
{
  // FontFileManager::Get() must be called from the main thread.
  mFontFileManager = TextAbstraction::FontFileManager::Get();
}

FontClient::~FontClient()
{
  delete mPlugin;
}

Dali::TextAbstraction::FontClient FontClient::Get()
{
  Dali::TextAbstraction::FontClient fontClientHandle;

  Dali::SingletonService service(SingletonService::Get());
  if(service)
  {
    // Check whether the singleton is already created
    Dali::BaseHandle handle = service.GetSingleton(gSingletonTypeInfoId);
    if(handle)
    {
      // If so, downcast the handle
      FontClient* impl = static_cast<Dali::TextAbstraction::Internal::FontClient*>(handle.GetObjectPtr());
      fontClientHandle = Dali::TextAbstraction::FontClient(impl);
    }
    else // create and register the object
    {
      Dali::TextAbstraction::FontClient preCreatedFontClient;

      // Check the joinable status of PreCahe and PreLoad thread, and join them
      JoinFontThreads();

      FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "Check whether pre-initialized FontClient exist\n");
      {
        std::unique_lock<std::mutex> lock(gPreCreatedFontClientMutex);

        preCreatedFontClient = std::move(gPreCreatedFontClient);
      }

      if(preCreatedFontClient)
      {
        FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "Use pre-initialized FontClient\n");
        fontClientHandle = preCreatedFontClient;
        preCreatedFontClient.Reset(); // No longer needed

        // Pre-cache may precede Adaptor's initial locale. Refresh selection
        // after joining the font threads, preserving FontIds for on-demand restoration.
        auto&             impl         = GetImplementation(fontClientHandle);
        const std::string systemLocale = GetSystemLocaleSnapshot();
        if(impl.mSystemLocale != systemLocale)
        {
          impl.ClearCacheOnLocaleChanged(systemLocale);
        }
      }
      else
      {
        FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "Create standard FontClient\n");
        fontClientHandle = Dali::TextAbstraction::FontClient(FontClient::NewForBaseHandle());
      }

      fontClientHandle.InitDefaultFontDescription();

      fontClientHandle.SetDpiFromWindowSystem();

      GetImplementation(fontClientHandle).mFontCacheClearedSignal = std::make_unique<FontCacheClearedSignalType>();
      service.Register(gSingletonTypeInfoId, fontClientHandle);
    }
  }

  return fontClientHandle;
}

Dali::TextAbstraction::FontClient FontClient::PreInitialize()
{
  std::unique_lock<std::mutex> lock(gPreCreatedFontClientMutex);
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient PreInitialize requested\n");

  // Pre-cached font client already exists or pre-cache thread already running.
  // Font client pre-cache includes caching of the default font description.
  if(gPreCreatedFontClient && !gFontPreCacheAvailable)
  {
    FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "Return pre-initialized FontClient\n");
    return gPreCreatedFontClient;
  }

  if(!gPreCreatedFontClient)
  {
    FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "Create new FontClient\n");
    gPreCreatedFontClient = Dali::TextAbstraction::FontClient(FontClient::NewForBaseHandle());
  }

  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient PreInitialize InitDefaultFontDescription\n");
  gPreCreatedFontClient.InitDefaultFontDescription();

  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient PreInitialize request done\n");
  return gPreCreatedFontClient;
}

void FontClient::PreCacheRun(Dali::TextAbstraction::FontClient fontClient, const FontFamilyList& fallbackFamilyList, const FontFamilyList& extraFamilyList, const FontFamily& localeFamily, bool syncCreation)
{
  SetThreadName("FontThread-fc");

  if(syncCreation)
  {
    std::unique_lock<std::mutex> lock(gMutex);
    gPreCacheThreadReady = true;
    gPreCacheCond.notify_one();
  }

  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "BEGIN: DALI_TEXT_PRECACHE_RUN\n");
  GetImplementation(fontClient).FontPreCache(fallbackFamilyList, extraFamilyList, localeFamily, syncCreation);
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "END: DALI_TEXT_PRECACHE_RUN\n");
}

void FontClient::PreLoadRun(Dali::TextAbstraction::FontClient fontClient, const FontPathList& fontPathList, const FontPathList& memoryFontPathList, bool syncCreation)
{
  SetThreadName("FontThread-ft");

  if(syncCreation)
  {
    std::unique_lock<std::mutex> lock(gMutex);
    gPreLoadThreadReady = true;
    gPreLoadCond.notify_one();
  }

  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "BEGIN: DALI_TEXT_FONT_PRELOAD_RUN\n");
  GetImplementation(fontClient).FontPreLoad(fontPathList, memoryFontPathList, syncCreation);
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "END: DALI_TEXT_FONT_PRELOAD_RUN\n");
}

void FontClient::PreCache(const FontFamilyList& fallbackFamilyList, const FontFamilyList& extraFamilyList, const FontFamily& localeFamily, bool useThread, bool syncCreation)
{
  std::unique_lock<std::mutex> lock(gPreCreatedFontClientMutex);
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient PreCache requested\n");

  if(!gFontPreCacheAvailable)
  {
    FONT_LOG_MESSAGE(Dali::Integration::Log::ERROR, "FontClient pre-cache run failed, as a pre-cached FontClient already exists.\n");
    return;
  }

  if(gPreCacheThread.mThread.joinable())
  {
    FONT_LOG_MESSAGE(Dali::Integration::Log::ERROR, "FontClient pre-cache thread already running.\n");
    return;
  }

  if(!gPreCreatedFontClient)
  {
    FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "Create new FontClient\n");
    gPreCreatedFontClient = Dali::TextAbstraction::FontClient(FontClient::NewForBaseHandle());
  }

  gFontPreCacheAvailable  = false;
  gPreProcessSyncCreation = syncCreation ? gPreProcessSyncCreation : false;

  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient FontConfig PreCache fallbackFamilyList : %zu\n", fallbackFamilyList.size());
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient FontConfig PreCache extraFamilyList    : %zu\n", extraFamilyList.size());
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient FontConfig PreCache localeFamily       : %s\n", localeFamily.c_str());
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient FontConfig PreCache useThread          : %d\n", useThread);

  if(useThread)
  {
    if(syncCreation)
    {
      // The main thread wakes up upon receiving a notification from the pre-cache thread.
      // If it doesn't receive a notification within the specified time, it wakes up due to a timeout.
      const std::chrono::milliseconds timeout(1000);
      gPreCacheThreadReady = false;
      std::unique_lock<std::mutex> preCacheLock(gMutex);
      FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "BEGIN: DALI_TEXT_PRECACHE_THREAD_SYNC_CREATION\n");
      gPreCacheThread.mThread = std::thread(PreCacheRun, gPreCreatedFontClient, fallbackFamilyList, extraFamilyList, localeFamily, syncCreation);
      gPreCacheCond.wait_for(preCacheLock, timeout, []
      { return gPreCacheThreadReady; });
      FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "END: DALI_TEXT_PRECACHE_THREAD_SYNC_CREATION\n");
    }
    else
    {
      gPreCacheThread.mThread = std::thread(PreCacheRun, gPreCreatedFontClient, fallbackFamilyList, extraFamilyList, localeFamily, syncCreation);
    }
  }
  else
  {
    GetImplementation(gPreCreatedFontClient).FontPreCache(fallbackFamilyList, extraFamilyList, localeFamily, syncCreation);
  }
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient PreCache request done\n");
}

void FontClient::PreLoad(const FontPathList& fontPathList, const FontPathList& memoryFontPathList, bool useThread, bool syncCreation)
{
  std::unique_lock<std::mutex> lock(gPreCreatedFontClientMutex);
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient PreLoad requested\n");

  if(!gFontPreLoadAvailable)
  {
    FONT_LOG_MESSAGE(Dali::Integration::Log::ERROR, "FontClient font pre-load run failed, as a pre-loaded FontClient already exists.\n");
    return;
  }

  if(gPreLoadThread.mThread.joinable())
  {
    FONT_LOG_MESSAGE(Dali::Integration::Log::ERROR, "FontClient font pre-load thread already running.\n");
    return;
  }

  if(!gPreCreatedFontClient)
  {
    FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "Create new FontClient\n");
    gPreCreatedFontClient = Dali::TextAbstraction::FontClient(FontClient::NewForBaseHandle());
  }

  gFontPreLoadAvailable   = false;
  gPreProcessSyncCreation = syncCreation ? gPreProcessSyncCreation : false;

  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient Font PreLoad fontPathList       : %zu\n", fontPathList.size());
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient Font PreLoad memoryFontPathList : %zu\n", memoryFontPathList.size());
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient Font PreLoad useThread          : %d\n", useThread);

  if(useThread)
  {
    if(syncCreation)
    {
      // The main thread wakes up upon receiving a notification from the pre-load thread.
      // If it doesn't receive a notification within the specified time, it wakes up due to a timeout.
      const std::chrono::milliseconds timeout(1000);
      gPreLoadThreadReady = false;
      std::unique_lock<std::mutex> preLoadLock(gMutex);
      FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "BEGIN: DALI_TEXT_FONT_PRELOAD_THREAD_SYNC_CREATION\n");
      gPreLoadThread.mThread = std::thread(PreLoadRun, gPreCreatedFontClient, fontPathList, memoryFontPathList, syncCreation);
      gPreLoadCond.wait_for(preLoadLock, timeout, []
      { return gPreLoadThreadReady; });
      FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "END: DALI_TEXT_FONT_PRELOAD_THREAD_SYNC_CREATION\n");
    }
    else
    {
      gPreLoadThread.mThread = std::thread(PreLoadRun, gPreCreatedFontClient, fontPathList, memoryFontPathList, syncCreation);
    }
  }
  else
  {
    GetImplementation(gPreCreatedFontClient).FontPreLoad(fontPathList, memoryFontPathList, syncCreation);
  }
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient PreLoad request done\n");
}

void FontClient::JoinFontThreads()
{
  std::unique_lock<std::mutex> lock(gPreCreatedFontClientMutex);
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient JoinFontThreads requested\n");

  gFontPreCacheAvailable = false;
  gFontPreLoadAvailable  = false;

  if(!gPreProcessSyncCreation)
  {
    if(gPreCreatedFontClient)
    {
      GetImplementation(gPreCreatedFontClient).RequestPreProcessAbort();
      FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient JoinFontThreads pre-process abort requested\n");
    }
  }

  if(gPreCacheThread.mThread.joinable())
  {
    gPreCacheThread.mThread.join();
    FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient PreCache thread join\n");
  }

  if(gPreLoadThread.mThread.joinable())
  {
    gPreLoadThread.mThread.join();
    FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient PreLoad thread join\n");
  }
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "FontClient JoinFontThreads request done\n");
}

bool FontClient::DesignCompatibilityEnabled()
{
  return gDesignCompatibilityEnabled;
}

void FontClient::EnableDesignCompatibility()
{
  DALI_LOG_RELEASE_INFO("EnableDesignCompatibility\n");
  gDesignCompatibilityEnabled = true;
}

void FontClient::ClearCache()
{
  if(mPlugin)
  {
    mPlugin->ClearCache();
    if(mFontCacheClearedSignal)
    {
      mFontCacheClearedSignal->Emit();
    }
  }
}

FontCacheClearedSignalType& FontClient::FontCacheClearedSignal()
{
  DALI_ASSERT_ALWAYS(mFontCacheClearedSignal && "Full-clear notification belongs to FontClient::Get()");
  return *mFontCacheClearedSignal;
}

void FontClient::ClearCacheOnLocaleChanged()
{
  ClearCacheOnLocaleChanged(GetSystemLocaleSnapshot());
}

void FontClient::ClearCacheOnLocaleChanged(const std::string& locale)
{
  mSystemLocale = locale;
  if(mPlugin)
  {
    mPlugin->ClearCacheOnLocaleChanged(mSystemLocale);
  }
}

void FontClient::SetDpi(unsigned int horizontalDpi, unsigned int verticalDpi)
{
  mDpiHorizontal = horizontalDpi;
  mDpiVertical   = verticalDpi;

  // Allow DPI to be set without loading plugin
  if(mPlugin)
  {
    mPlugin->SetDpi(horizontalDpi, verticalDpi);
  }
}

void FontClient::SetDpiFromWindowSystem()
{
  if(mDpiHorizontal == 0u || mDpiVertical == 0u)
  {
    uint32_t horizontalDpi = 0u, verticalDpi = 0u;
    Dali::Internal::Adaptor::WindowSystem::GetDpi(horizontalDpi, verticalDpi);
    SetDpi(horizontalDpi, verticalDpi);
  }
}

void FontClient::GetDpi(unsigned int& horizontalDpi, unsigned int& verticalDpi)
{
  horizontalDpi = mDpiHorizontal;
  verticalDpi   = mDpiVertical;
}

int FontClient::GetDefaultFontSize()
{
  int fontSize(-1);

#if defined(VCONF_ENABLED)
  vconf_get_int(VCONFKEY_SETAPPL_ACCESSIBILITY_FONT_SIZE, &fontSize);
#endif

  return fontSize;
}

void FontClient::ResetSystemDefaults()
{
  CreatePlugin();

  mPlugin->ResetSystemDefaults();
}

void FontClient::GetDefaultFonts(FontList& defaultFonts)
{
  CreatePlugin();

  mPlugin->GetDefaultFonts(defaultFonts);
}

void FontClient::FontPreCache(const FontFamilyList& fallbackFamilyList, const FontFamilyList& extraFamilyList, const FontFamily& localeFamily, const bool syncCreation)
{
  CreatePlugin();

  mPlugin->FontPreCache(fallbackFamilyList, extraFamilyList, localeFamily, syncCreation);
}

void FontClient::FontPreLoad(const FontPathList& fontPathList, const FontPathList& memoryFontPathList, const bool syncCreation)
{
  CreatePlugin();

  mPlugin->FontPreLoad(fontPathList, memoryFontPathList, syncCreation);
}

void FontClient::InitDefaultFontDescription()
{
  CreatePlugin();

  mPlugin->InitDefaultFontDescription();
}

void FontClient::GetDefaultPlatformFontDescription(FontDescription&   fontDescription,
                                                   const std::string& language)
{
  CreatePlugin();
  mPlugin->GetDefaultPlatformFontDescription(fontDescription, language);
}

void FontClient::GetDescription(FontId fontId, FontDescription& fontDescription)
{
  CreatePlugin();

  mPlugin->GetDescription(fontId, fontDescription);
}

PointSize26Dot6 FontClient::GetPointSize(FontId fontId)
{
  CreatePlugin();

  return mPlugin->GetPointSize(fontId);
}

bool FontClient::IsCharacterSupportedByFont(FontId fontId, Character character)
{
  CreatePlugin();

  return mPlugin->IsCharacterSupportedByFont(fontId, character);
}

void FontClient::GetSystemFonts(FontList& systemFonts)
{
  CreatePlugin();

  mPlugin->GetSystemFonts(systemFonts);
}

FontId FontClient::FindDefaultFont(Character          character,
                                   PointSize26Dot6    requestedPointSize,
                                   bool               preferColor,
                                   const std::string& language)
{
  CreatePlugin();
  return mPlugin->FindDefaultFont(character, requestedPointSize, preferColor, language);
}

FontId FontClient::FindFallbackFont(Character              character,
                                    const FontDescription& fontDescription,
                                    PointSize26Dot6        requestedPointSize,
                                    bool                   preferColor,
                                    const std::string&     language)
{
  CreatePlugin();
  return mPlugin->FindFallbackFont(character, fontDescription, requestedPointSize, preferColor, language);
}

bool FontClient::IsScalable(const FontPath& path)
{
  CreatePlugin();

  return mPlugin->IsScalable(path);
}

bool FontClient::IsScalable(const FontDescription& fontDescription)
{
  CreatePlugin();

  return mPlugin->IsScalable(fontDescription);
}

void FontClient::GetFixedSizes(const FontPath& path, Dali::Vector<PointSize26Dot6>& sizes)
{
  CreatePlugin();

  mPlugin->GetFixedSizes(path, sizes);
}

void FontClient::GetFixedSizes(const FontDescription&         fontDescription,
                               Dali::Vector<PointSize26Dot6>& sizes)
{
  CreatePlugin();

  mPlugin->GetFixedSizes(fontDescription, sizes);
}

bool FontClient::HasItalicStyle(FontId fontId) const
{
  if(!mPlugin)
  {
    return false;
  }
  return mPlugin->HasItalicStyle(fontId);
}

FontId FontClient::GetFontId(const FontPath& path, PointSize26Dot6 requestedPointSize, FaceIndex faceIndex)
{
  CreatePlugin();

  return mPlugin->GetFontIdByPath(path,
                                  requestedPointSize,
                                  faceIndex,
                                  true);
}

FontId FontClient::GetFontId(const FontDescription& fontDescription,
                             PointSize26Dot6        requestedPointSize,
                             FaceIndex              faceIndex,
                             Property::Map*         variationsMapPtr,
                             const std::string&     language)
{
  CreatePlugin();
  return mPlugin->GetFontId(fontDescription, requestedPointSize, faceIndex, variationsMapPtr, language);
}

FontId FontClient::GetFontId(const BitmapFont& bitmapFont)
{
  CreatePlugin();

  return mPlugin->GetFontId(bitmapFont);
}

void FontClient::GetFontMetrics(FontId fontId, FontMetrics& metrics)
{
  CreatePlugin();

  mPlugin->GetFontMetrics(fontId, metrics);
}

GlyphIndex FontClient::GetGlyphIndex(FontId fontId, Character charcode)
{
  CreatePlugin();

  return mPlugin->GetGlyphIndex(fontId, charcode);
}

GlyphIndex FontClient::GetGlyphIndex(FontId fontId, Character charcode, Character variantSelector)
{
  CreatePlugin();

  return mPlugin->GetGlyphIndex(fontId, charcode, variantSelector);
}

bool FontClient::GetGlyphMetrics(GlyphInfo* array, uint32_t size, GlyphType type, bool horizontal)
{
  CreatePlugin();

  return mPlugin->GetGlyphMetrics(array, size, type, horizontal);
}

void FontClient::CreateBitmap(FontId fontId, GlyphIndex glyphIndex, bool isItalicRequired, bool isBoldRequired, Dali::TextAbstraction::GlyphBufferData& data, int outlineWidth)
{
  CreatePlugin();

  mPlugin->CreateBitmap(fontId, glyphIndex, isItalicRequired, isBoldRequired, data, outlineWidth);
}

PixelData FontClient::CreateBitmap(FontId fontId, GlyphIndex glyphIndex, int outlineWidth)
{
  CreatePlugin();

  return mPlugin->CreateBitmap(fontId, glyphIndex, outlineWidth);
}

void FontClient::CreateVectorBlob(FontId fontId, GlyphIndex glyphIndex, VectorBlob*& blob, unsigned int& blobLength, unsigned int& nominalWidth, unsigned int& nominalHeight)
{
  CreatePlugin();

  mPlugin->CreateVectorBlob(fontId, glyphIndex, blob, blobLength, nominalWidth, nominalHeight);
}

const GlyphInfo& FontClient::GetEllipsisGlyph(PointSize26Dot6    requestedPointSize,
                                              const std::string& language)
{
  CreatePlugin();
  return mPlugin->GetEllipsisGlyph(requestedPointSize, language);
}

bool FontClient::IsColorGlyph(FontId fontId, GlyphIndex glyphIndex)
{
  CreatePlugin();

  return mPlugin->IsColorGlyph(fontId, glyphIndex);
}

bool FontClient::IsColorFont(FontId fontId)
{
  CreatePlugin();

  return mPlugin->IsColorFont(fontId);
}

bool FontClient::IsRenderableColrV1Font(FontId fontId)
{
  CreatePlugin();

  return mPlugin->IsRenderableColrV1Font(fontId);
}

bool FontClient::IsRenderableColrV1Glyph(FontId fontId, GlyphIndex glyphIndex)
{
  CreatePlugin();

  return mPlugin->IsRenderableColrV1Glyph(fontId, glyphIndex);
}

GlyphIndex FontClient::CreateEmbeddedItem(const TextAbstraction::FontClient::EmbeddedItemDescription& description, Pixel::Format& pixelFormat)
{
  CreatePlugin();

  return mPlugin->CreateEmbeddedItem(description, pixelFormat);
}

void FontClient::EnableAtlasLimitation(bool enabled)
{
  CreatePlugin();
  return mPlugin->EnableAtlasLimitation(enabled);
}

bool FontClient::IsAtlasLimitationEnabled() const
{
  if(mPlugin)
  {
    return mPlugin->IsAtlasLimitationEnabled();
  }
  return TextAbstraction::FontClient::DEFAULT_ATLAS_LIMITATION_ENABLED;
}

Size FontClient::GetMaximumTextAtlasSize() const
{
  if(mPlugin)
  {
    return mPlugin->GetMaximumTextAtlasSize();
  }
  return TextAbstraction::FontClient::MAX_TEXT_ATLAS_SIZE;
}

Size FontClient::GetDefaultTextAtlasSize() const
{
  if(mPlugin)
  {
    return mPlugin->GetDefaultTextAtlasSize();
  }
  return TextAbstraction::FontClient::DEFAULT_TEXT_ATLAS_SIZE;
}

Size FontClient::GetCurrentMaximumBlockSizeFitInAtlas() const
{
  if(mPlugin)
  {
    return mPlugin->GetCurrentMaximumBlockSizeFitInAtlas();
  }
  return TextAbstraction::FontClient::DEFAULT_TEXT_ATLAS_SIZE;
}

bool FontClient::SetCurrentMaximumBlockSizeFitInAtlas(const Size& currentMaximumBlockSizeFitInAtlas)
{
  CreatePlugin();
  return mPlugin->SetCurrentMaximumBlockSizeFitInAtlas(currentMaximumBlockSizeFitInAtlas);
}

uint32_t FontClient::GetNumberOfPointsPerOneUnitOfPointSize() const
{
  if(mPlugin)
  {
    return mPlugin->GetNumberOfPointsPerOneUnitOfPointSize();
  }
  return TextAbstraction::FontClient::NUMBER_OF_POINTS_PER_ONE_UNIT_OF_POINT_SIZE;
  ;
}

FT_FaceRec_* FontClient::GetFreetypeFace(FontId fontId)
{
  CreatePlugin();

  return mPlugin->GetFreetypeFace(fontId);
}

FontDescription::Type FontClient::GetFontType(FontId fontId)
{
  CreatePlugin();

  return mPlugin->GetFontType(fontId);
}

bool FontClient::AddCustomFontDirectory(const FontPath& path)
{
  CreatePlugin();

  bool result = mPlugin->AddCustomFontDirectory(path);

  // Emit signal if font directory was successfully added
  if(result)
  {
    mCustomFontAddedSignal.Emit(path);
  }

  return result;
}

const FontPathList& FontClient::GetCustomFontDirectories()
{
  CreatePlugin();

  return mPlugin->GetCustomFontDirectories();
}

CustomFontAddedSignalType& FontClient::CustomFontAddedSignal()
{
  return mCustomFontAddedSignal;
}

HarfBuzzFontHandle FontClient::GetHarfBuzzFont(FontId fontId)
{
  CreatePlugin();

  return mPlugin->GetHarfBuzzFont(fontId);
}

void FontClient::RequestPreProcessAbort()
{
  CreatePlugin();

  mPlugin->RequestPreProcessAbort();
};

void FontClient::CreatePlugin()
{
  std::scoped_lock lock(gMutex);
  SetDpiFromWindowSystem();
  if(!mPlugin)
  {
    mPlugin = new Plugin(mFontFileManager, mDpiHorizontal, mDpiVertical, mSystemLocale);
  }
}

} // namespace Internal

} // namespace TextAbstraction

} //namespace DALI_NAMESPACE
