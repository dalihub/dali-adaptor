#ifndef DALI_INTERNAL_TEXT_ABSTRACTION_FONT_CLIENT_PLUGIN_CACHE_HANDLER_H
#define DALI_INTERNAL_TEXT_ABSTRACTION_FONT_CLIENT_PLUGIN_CACHE_HANDLER_H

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

// EXTERNAL INCLUDES
#include <list>

// INTERNAL INCLUDES
#include <dali/internal/text/text-abstraction/plugin/color-glyph/color-glyph-colr-rasterizer.h>
#include <dali/internal/text/text-abstraction/plugin/font-client-plugin-impl.h>
#include <dali/internal/text/text-abstraction/plugin/font-face-glyph-cache-manager.h>
#include <dali/internal/text/text-abstraction/plugin/font-face-manager.h>

namespace DALI_NAMESPACE::TextAbstraction::Internal
{
/**
 * @brief FontClient Plugin cache item handler.
 */
struct FontClient::Plugin::CacheHandler
{
public:
  /**
   * @brief Creates caches using the owning thread's system locale snapshot.
   * @param[in] systemLocale Initial locale used for system-default selection.
   */
  explicit CacheHandler(const std::string& systemLocale);

  /**
   * Default destructor.
   *
   * Frees any allocated resource.
   */
  ~CacheHandler();

public: // Public struct
  /// Redefine FontId name to specifiy the value's usage
  using FontCacheIndex     = FontId;
  using EllipsisCacheIndex = FontId;

  /**
   * @brief Physical lookup key, independent of language and resource residency.
   * Variation hashes retain the existing matching semantics.
   */
  struct FontIdentityKey
  {
    const FontPath* path{nullptr}; ///< Borrowed from mFontFileMetadata until full clear.
    PointSize26Dot6 requestedPointSize{0};
    FaceIndex       faceIndex{0u};
    std::size_t     variationsHash{0u};

    bool operator==(const FontIdentityKey& rhs) const noexcept
    {
      return path == rhs.path && requestedPointSize == rhs.requestedPointSize && faceIndex == rhs.faceIndex &&
             variationsHash == rhs.variationsHash;
    }
  };

  /**
   * @brief Hash for the physical identity reverse lookup.
   */
  struct FontIdentityKeyHash
  {
    std::size_t operator()(const FontIdentityKey& key) const noexcept
    {
      auto hash = std::hash<const FontPath*>{}(key.path);
      for(auto value : {std::size_t(key.requestedPointSize), std::size_t(key.faceIndex), key.variationsHash})
      {
        hash ^= value + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
      }
      return hash;
    }
  };

  /**
   * @brief Actual coordinates shared by sizes with identical variations.
   */
  struct FontVariations
  {
    std::vector<FT_Fixed>       freeTypeCoords;
    std::vector<hb_variation_t> harfBuzzVariations;
  };

  /**
   * @brief Identity survives description LRU eviction; the face item may be absent.
   * Full clear invalidates identities without reusing their numeric IDs.
   */
  struct FontIdCacheItem
  {
    FontIdentityKey       key;
    const FontVariations* variations{nullptr};   ///< Borrowed from the file metadata until full clear.
    FontMetrics           metrics;               ///< Original metrics, preserved under the existing SetDpi contract.
    FontDescription::Type type;                  ///< The type of font.
    PointSize26Dot6       pointSize{0};          ///< Effective size after atlas limitation.
    FontDescriptionId     descriptionId{0u};     ///< First resolved description and charset; stable until full clear.
    FontDescriptionId     descriptionSizeId{0u}; ///< Active description-size LRU alias, retained for restoration.
    int                   fixedSizeIndex{0};
    uint32_t              descriptionSizeReferences{0u}; ///< Number of LRU entries; not consumer ownership.
    uint32_t              horizontalDpi{0u};             ///< DPI at the last HarfBuzz creation.
    uint32_t              verticalDpi{0u};
    int                   harfBuzzScaleX{0}; ///< Preserve the original shaping scale across resource eviction.
    int                   harfBuzzScaleY{0};
    bool                  descriptionSizeManaged{false}; ///< Resource follows the description-size LRU.
    bool                  harfBuzzScaleCached{false};
  };

  /**
   * @brief One owned description and coverage reference shared by this client's lists.
   * Slots remain addressable by index across vector growth. An unreferenced slot is
   * recycled only after its strings and charset are released. No resource is loaded here.
   */
  struct FallbackCandidate
  {
    FallbackCandidate() = default;
    ~FallbackCandidate();
    FallbackCandidate(FallbackCandidate&& other) noexcept;
    FallbackCandidate& operator=(FallbackCandidate&& other) noexcept;
    FallbackCandidate(const FallbackCandidate&)            = delete;
    FallbackCandidate& operator=(const FallbackCandidate&) = delete;

    FontDescription     description;
    FcCharSet*          characterSet{nullptr};
    std::size_t         hash{0u};
    uint32_t            references{0u}; ///< One reference per ordered occurrence.
    FallbackCandidateId next{0u};       ///< Hash chain when live; free-slot chain otherwise.
  };

  /**
   * @brief Selection key; file path and font type do not participate in matching.
   */
  struct FontSelectionQuery
  {
    FontSelectionQuery() = default;
    FontSelectionQuery(const FontDescription& description, const std::string& language);
    bool Matches(const FontDescription& description, const std::string& requestLanguage) const
    {
      return language == requestLanguage && width == description.width && weight == description.weight &&
             slant == description.slant && family == description.family;
    }

    std::string      language;
    FontFamily       family;
    FontWidth::Type  width{FontWidth::NONE};
    FontWeight::Type weight{FontWeight::NONE};
    FontSlant::Type  slant{FontSlant::NONE};
  };

  /**
   * @brief Complete query and its ordered candidate references. Moves never copy strings.
   * CacheHandler releases occurrences before erase/clear. The destructor does not
   * release them; swap-based move assignment requires an already released target.
   */
  struct FallbackCacheItem
  {
    FallbackCacheItem(const FontDescription& description, const std::string& language);
    FallbackCacheItem(FallbackCacheItem&& other) noexcept;
    FallbackCacheItem& operator=(FallbackCacheItem&& other) noexcept;
    FallbackCacheItem(const FallbackCacheItem&)            = delete;
    FallbackCacheItem& operator=(const FallbackCacheItem&) = delete;

    FontSelectionQuery query;
    FallbackFontList   fallbackFonts;
  };

  /**
   * @brief Caches ellipsis selection by point size and canonical language.
   */
  struct EllipsisItem
  {
    std::string        language; ///< Canonical selection language; empty means system defaults.
    PointSize26Dot6    requestedPointSize;
    EllipsisCacheIndex index;
    GlyphInfo          glyph;
  };

  /**
   * @brief Caches an index to the vector of font descriptions for a given font.
   */
  struct FontDescriptionCacheItem
  {
    FontDescriptionCacheItem(const FontDescription& description,
                             FontDescriptionId      index,
                             const std::string&     language);

    FontSelectionQuery query;
    FontDescriptionId  index; ///< Index to the vector of physical descriptions.
  };

  /**
   * @brief Pair of FontDescriptionId and PointSize. It will be used to find cached validate font.
   */
  struct FontDescriptionSizeCacheKey
  {
    FontDescriptionSizeCacheKey() = default;

    FontDescriptionSizeCacheKey(FontDescriptionId fontDescriptionId,
                                PointSize26Dot6   requestedPointSize,
                                std::size_t       variationsMapHash);

    FontDescriptionId fontDescriptionId;  ///< Index to the vector with font descriptions.
    PointSize26Dot6   requestedPointSize; ///< The font point size.
    std::size_t       variationsMapHash;

    bool operator==(FontDescriptionSizeCacheKey const& rhs) const noexcept
    {
      return fontDescriptionId == rhs.fontDescriptionId && requestedPointSize == rhs.requestedPointSize && variationsMapHash == rhs.variationsMapHash;
    }
  };

  /**
   * @brief Custom hash functions for FontDescriptionSizeCacheKey.
   */
  struct FontDescriptionSizeCacheKeyHash
  {
    std::size_t operator()(FontDescriptionSizeCacheKey const& key) const noexcept
    {
      return key.fontDescriptionId ^ key.requestedPointSize ^ key.variationsMapHash;
    }
  };

  /**
   * @brief Caches the font id of the pair font point size and the index to the vector of font descriptions of validated fonts.
   */
  using FontDescriptionSizeCacheContainer = std::unordered_map<FontDescriptionSizeCacheKey, FontCacheIndex, FontDescriptionSizeCacheKeyHash>;

public: // Clear cache public
  /**
   * @copydoc Dali::TextAbstraction::FontClient::ClearCache()
   */
  void ClearCache();

  /**
   * @brief Refreshes system selections and releases reconstructible font resources.
   * @param[in] systemLocale The owning context's system locale snapshot.
   */
  void ClearCacheOnLocaleChanged(const std::string& systemLocale);

  /**
   * @copydoc Dali::TextAbstraction::FontClient::ResetSystemDefaults()
   */
  void ResetSystemDefaults();

private: // Clear cache private
  /**
   * @brief Free the resources allocated by the FcCharSet objects.
   */
  void ClearCharacterSetFromFontFaceCache();

  /**
   * @brief Free the resources allocated in the fallback cache.
   */
  void ClearFallbackCache();

public: // Find & Cache
  // System / Default

  /**
   * @brief Caches the fonts present in the platform.
   *
   * Calls GetFcFontSet() to retrieve the fonts.
   */
  void InitSystemFonts();

  /**
   * @brief Retrieve the list of default fonts supported by the system.
   */
  void InitDefaultFonts();

  /**
   * @brief Retrieve the active default font from the system.
   */
  void InitDefaultFontDescription();

  // Validate

  /**
   * @brief Looks up a validated description by family, style and request language.
   *
   * @param[in] fontDescription The font to validate.
   * @param[out] validatedFontId One-based description ID, or zero on a cache miss.
   * @param[in] language Canonical request language; empty uses system defaults.
   *
   * @return True if the query is cached.
   */
  bool FindValidatedFont(const FontDescription& fontDescription,
                         FontDescriptionId&     validatedFontId,
                         const std::string&     language);

  /**
   * @brief Validate a font description.
   *
   * @param[in] fontDescription The font to validate.
   * @param[out] fontDescriptionId One-based description ID, or zero if validation fails.
   * @param[in] language Canonical request language; empty uses system defaults.
   */
  void ValidateFont(const FontDescription& fontDescription,
                    FontDescriptionId&     fontDescriptionId,
                    const std::string&     language);

  /**
   * @brief Caches the association between a query and its validated description.
   *
   * @param[in] fontDescription The font to validate.
   * @param[in] validatedFontId One-based ID of the validated description.
   * @param[in] language Canonical request language; empty uses system defaults.
   */
  void CacheValidateFont(const FontDescription& fontDescription,
                         FontDescriptionId      validatedFontId,
                         const std::string&     language);

  /**
   * @brief Returns the client-owned configuration, initialized lazily.
   * @return Null on failure; callers must not substitute the global configuration.
   * @note Reuse the normalized or fallback configuration until the next explicit reload.
   * @note All access is serialized by the owning FontClient thread. All languages share this config.
   */
  FcConfig* GetFontConfig();

  /**
   * @brief Clears selection metadata while preserving physical fonts.
   * @param[in] systemOnly Whether to preserve explicit-language selections.
   */
  void ClearSelectionCache(bool systemOnly);

  /**
   * @brief Interns a physical face description in the existing description cache.
   * @param[in] description Physical file and style.
   * @param[in] characterSet Borrowed character set, or nullptr if unavailable. Only new entries acquire a reference.
   * @return Stable one-based description index until a full cache clear.
   */
  FontDescriptionId CachePhysicalDescription(const FontDescription& description, FcCharSet* characterSet);

  // Fallback

  /**
   * @brief Finds ordered candidates for the unchanged language/family/style query.
   * @param[in] fontDescription Requested family and style.
   * @param[out] fontList Borrowed until the next fallback cache mutation; null on a miss.
   * @param[in] language Canonical language; empty selects system defaults.
   * @return True if the complete query is cached.
   */
  bool FindFallbackFontList(const FontDescription&   fontDescription,
                            const FallbackFontList*& fontList,
                            const std::string&       language) const;

  /**
   * @brief Publishes a complete query on the owning thread; failures leave existing lists intact.
   * @param[in] fontDescription Requested family and style.
   * @param[out] fontList Borrowed until the next fallback cache mutation; null on failure.
   * @param[in] language Canonical language; empty selects system defaults.
   */
  void CacheFallbackFontList(const FontDescription&   fontDescription,
                             const FallbackFontList*& fontList,
                             const std::string&       language);

  /**
   * @brief Copies descriptions at the public FontList boundary, reusing output storage.
   * @param[out] fonts Independent descriptions in the original candidate order.
   */
  void CopyDefaultFonts(FontList& fonts) const;

private:
  /**
   * @brief Releases every occurrence; never allocates. Also used by cold-path rollback.
   */
  void ReleaseFallbackList(FallbackFontList& fonts) noexcept;

  /**
   * @brief Registers borrowed metadata on the cold path, acquiring an owned charset reference.
   * Full description and coverage equality are checked even when the hash matches.
   * No FontId, physical-description entry, face, size, or glyph is created.
   */
  FallbackCandidateId RegisterFallbackCandidate(const char*           path,
                                                const char*           family,
                                                FontWidth::Type       width,
                                                FontWeight::Type      weight,
                                                FontSlant::Type       slant,
                                                FontDescription::Type type,
                                                FcCharSet*            characterSet);

  // Appends a sorted list; the caller owns rollback of every appended reference.
  bool SetFontList(FcConfig*              config,
                   const FontDescription& description,
                   FallbackFontList&      fonts,
                   const std::string&     locale,
                   bool                   explicitLanguage);
  void RehashFallbackCandidates(size_t bucketCount);
  void ReleaseFallbackCandidate(FallbackCandidateId id);

public:
  // Font / FontFace

  /**
   * @brief Finds in the cache if there is a triplet with the path to the font file name, the font point size and the face index.
   * If there is one , if writes the font identifier in the param @p fontId.
   *
   * @param[in] path Path to the font file name.
   * @param[in] requestedPointSize The font point size.
   * @param[in] faceIndex The face index.
   * @param[in] variationsMapPtr The variations used in variable fonts.
   * @param[out] fontId The font identifier.
   *
   * @return @e true if there triplet is found.
   */
  bool FindFontByPath(const FontPath& path,
                      PointSize26Dot6 requestedPointSize,
                      FaceIndex       faceIndex,
                      Property::Map*  variationsMapPtr,
                      FontId&         fontId) const;

  /**
   * @brief Finds in the cache a pair 'validated font identifier and font point size'.
   * If there is one it writes the font identifier in the param @p fontCacheIndex.
   *
   * @param[in] validatedFontId Index to the vector with font descriptions.
   * @param[in] requestedPointSize The font point size.
   * @param[out] fontCacheIndex The index of font cache identifier.
   * @param[in] variationsMapPtr The variations used in variable fonts.
   *
   * @return @e true if the pair is found.
   */
  bool FindFont(FontDescriptionId validatedFontId,
                PointSize26Dot6   requestedPointSize,
                FontCacheIndex&   fontCacheIndex,
                Property::Map*    variationsMapPtr);

  /**
   * @brief Cache the font descpription size item.
   *
   * @param[in] fontDescriptionId FontDescriptionId of current font.
   * @param[in] requestedPointSize Size of current font.
   * @param[in] variationsMapPtr The variations used in variable fonts.
   * @param[in] fontCacheIndex Index of this font's cache.
   */
  void CacheFontDescriptionSize(FontDescriptionId fontDescriptionId, PointSize26Dot6 requestedPointSize, Property::Map* variationsMapPtr, FontCacheIndex fontCacheIndex);

  /**
   * @brief Cache the font face cache item.
   * @note We use std::move operation to cache item.
   *
   * @param[in] fontFaceCacheItem Font face cache item.
   * @param[in] requestedPointSize Caller size before atlas limitation.
   * @param[in] restoredFontId Existing identity to restore, or zero to issue a new ID.
   * @return The new or restored FontId, or zero if registration fails.
   */
  FontId CacheFontFaceCacheItem(FontFaceCacheItem&& fontFaceCacheItem,
                                PointSize26Dot6     requestedPointSize,
                                FontId              restoredFontId = 0u);

  // Fixed bitmap resources ignore variations, but their stable request key must
  // retain the caller's hash. Keep the existing entry point for ABI compatibility.
  FontId CacheFontFaceCacheItem(FontFaceCacheItem&& fontFaceCacheItem,
                                PointSize26Dot6     requestedPointSize,
                                FontId              restoredFontId,
                                std::size_t         requestedVariationsHash);

  /**
   * @brief Register or restore a resource using the existing description-size LRU.
   * @param[in] key Description lookup key.
   * @param[in] fontCacheIndex Zero-based stable identity index.
   */
  void CacheFontDescriptionSize(const FontDescriptionSizeCacheKey& key, FontCacheIndex fontCacheIndex);

  /**
   * @brief Mark a resident resource's existing lookup entry as recently used.
   * @param[in] fontCacheIndex The stable zero-based font cache key.
   * @param[in] identity Resident identity; direct-path-only resources are not admitted.
   */
  void TouchFontFace(FontCacheIndex fontCacheIndex, const FontIdCacheItem& identity);

  /**
   * @brief Retain a resource while any description lookup entry refers to it.
   * @param[in] fontCacheIndex Identity whose lookup entry was removed or replaced.
   */
  void ReconcileFontFace(FontCacheIndex fontCacheIndex);

  /**
   * @brief Roll back an identity that could not be returned to its caller.
   * @param[in] fontId Newly created identity; never an already issued FontId.
   */
  void DiscardFontId(FontId fontId);

  /**
   * @brief Caches a font path.
   *
   * @param[in] ftFace The FreeType face.
   * @param[in] fontId The font identifier.
   * @param[in] requestedPointSize The font point size.
   * @param[in] variationsMapPtr The variations used in variable fonts.
   * @param[in] path Path to the font file name.
   */
  void CacheFontPath(FT_Face ftFace, FontId fontId, PointSize26Dot6 requestedPointSize, Property::Map* variationsMapPtr, const FontPath& path);

  // Ellipsis

  /**
   * @brief Finds cached ellipsis metrics selected for the requested language and size.
   * @param[in] requestedPointSize Requested size in 26.6 points.
   * @param[out] ellipsisCacheIndex Cache index when found.
   * @param[in] language Canonical language; empty means system defaults.
   * @return True if an entry matches both query fields.
   */
  bool FindEllipsis(PointSize26Dot6     requestedPointSize,
                    EllipsisCacheIndex& ellipsisCacheIndex,
                    const std::string&  language) const;

  /**
   * @brief Cache an ellipsis item
   * @note We use std::move operation to cache item.
   *
   * @param[in] ellipsisItem Ellipsis item.
   * @return The index of cached ellipsis.
   */
  EllipsisCacheIndex CacheEllipsis(EllipsisItem&& ellipsisItem);

  // Bitmap font

  /**
   * @brief Finds in the cache a bitmap font with the @p bitmapFont family name.
   *
   * @param[in] bitmapFontFamily The font's family name.
   * @param[out] fontId The id of the font.
   *
   * @return Whether the font has been found.
   */
  bool FindBitmapFont(const FontFamily& bitmapFontFamily, FontId& fontId) const;

  /**
   * @brief Cache the bitmap font cache item.
   * @note We use std::move operation to cache item.
   *
   * @param[in] bitmapFontCacheItem Bitmap font cache item.
   * @return FontId of newly inserted font cache item.
   */
  FontId CacheBitmapFontCacheItem(BitmapFontCacheItem&& bitmapFontCacheItem);

  // Embedded

  /**
   * @brief Finds in the cache a pixel buffer for embedded font.
   *
   * @param[in] url The embedded image's url.
   * @param[out] pixelBufferId The id of the loaded pixel buffer.
   *
   * @return Whether the embedded pixel buffer has been found.
   */
  bool FindEmbeddedPixelBufferId(const std::string& url, PixelBufferId& pixelBufferId) const;

  /**
   * @brief Cache the pixel buffer
   * @note We load image syncronously.
   *
   * @param[in] url The url of embedded pixel buffer.
   * @return PixelBufferId of newly inserted pixel buffer. Or 0 if we fail to be load.
   */
  PixelBufferId CacheEmbeddedPixelBuffer(const std::string& url);

  /**
   * @brief Finds in the cache a embedded item.
   *
   * @param pixelBufferId The id of embedded item's pixel buffer.
   * @param width The width of embedded item.
   * @param height The height of embedded item.
   * @param[out] index GlyphIndex of embedded item.
   * @return Whether the embedded item has been found.
   */
  bool FindEmbeddedItem(PixelBufferId pixelBufferId, uint32_t width, uint32_t height, GlyphIndex& index) const;

  /**
   * @brief Cache the embedded item.
   * @note We use std::move operation to cache item.
   *
   * @param[in] embeddedItem The url of embedded pixel buffer.
   * @return GlyphIndex of newly inserted embedded item.
   */
  GlyphIndex CacheEmbeddedItem(EmbeddedItem&& embeddedItem);

  /**
   * @brief Checks FontIdCacheItem cached with the fontId.
   *
   * @param[in] fontId The fontId.
   * @return true if FontIdCacheItem exists.
   */
  bool IsFontIdCacheItemExist(FontId fontId);

  bool IsFontFaceCacheItemExist(FontCacheIndex fontCacheIndex);

  /**
   * @brief Find the FontIdCacheItem from fontId.
   * @note Assert if the value is not found.
   *
   * @param[in] fontId The fontId.
   * @return FontIdCacheItem found.
   */
  FontClient::Plugin::CacheHandler::FontIdCacheItem& FindFontIdCacheItem(FontId fontId);

  /**
   * @brief Find the FontFaceCacheItem from fontCacheIndex.
   * @note Assert if the value is not found.
   *
   * @param[in] fontCacheIndex The fontCacheIndex.
   * @return FontFaceCacheItem found.
   */
  FontFaceCacheItem& FindFontFaceCacheItem(FontCacheIndex fontCacheIndex);

  /**
   * @brief Find the BitmapFontCacheItem from fontCacheIndex.
   * @note Assert if the value is not found.
   *
   * @param[in] fontCacheIndex The fontCacheIndex.
   * @return BitmapFontCacheItem found.
   */
  BitmapFontCacheItem& FindBitmapFontCacheItem(FontCacheIndex fontCacheIndex);

public: // Other public API
  FontFaceManager* GetFontFaceManager() const
  {
    return mFontFaceManager.get();
  }

  GlyphCacheManager* GetGlyphCacheManager() const
  {
    return mGlyphCacheManager.get();
  }

  ColorGlyphColrRasterizer* GetColorGlyphColrRasterizer() const
  {
    return mColorGlyphColrRasterizer.get();
  }

private:
  CacheHandler(const CacheHandler&)            = delete;
  CacheHandler& operator=(const CacheHandler&) = delete;

  using DescriptionCacheContainer = LRUCacheContainer<FontDescriptionSizeCacheKey, FontCacheIndex, FontDescriptionSizeCacheKeyHash>;

public:                                          // Cache container list
  FcConfig*       mFontConfig;                   ///< A handle to a FontConfig library instance.
  std::string     mSystemLocale;                 ///< Raw owner snapshot; system queries retain Fontconfig default-language substitution.
  bool            mFontConfigReloadNeeded{true}; ///< Set by a system-font/configuration change, not a locale change.
  FontDescription mDefaultFontDescription; ///< Cached default font from the system

  FontList                         mSystemFonts;  ///< Cached system fonts.
  FallbackFontList                 mDefaultFonts; ///< Default order, sharing only metadata with other lists in this client.
  std::vector<FallbackCandidate>   mFallbackCandidates;
  std::vector<FallbackCandidateId> mFallbackCandidateBuckets; ///< Cold-path chained hash, lazily allocated.
  FallbackCandidateId              mFreeFallbackCandidate{0u};
  uint32_t                         mLiveFallbackCandidates{0u};

  std::vector<FallbackCacheItem> mFallbackCache; ///< Cached fallback font lists.

  std::unordered_map<FontId, FontIdCacheItem> mFontIdCache; ///< Stable metadata keyed by external FontId minus one.
  std::unordered_map<FontPath, std::list<FontVariations>>
    mFontFileMetadata; ///< Shared paths and variation coordinates, retained until full clear.
  std::unordered_map<FontIdentityKey, FontId, FontIdentityKeyHash>
                                                          mFontIdentityCache; ///< Physical identity to external FontId; no language key.
  std::unordered_map<FontCacheIndex, FontFaceCacheItem>   mFontFaceCache;   ///< Caches the FreeType face and font metrics of the triplet 'path to the font file name, font point size and face index'.
  std::unordered_map<FontCacheIndex, BitmapFontCacheItem> mBitmapFontCache; ///< Stores bitmap fonts.

  std::vector<FontDescriptionCacheItem> mValidatedFontCache;   ///< Caches indices to the vector of font descriptions for a given font.
  FontList                              mFontDescriptionCache; ///< Caches font descriptions for the validated font.
  CharacterSetList                      mCharacterSetCache;    ///< Caches character set lists for the validated font.

  DescriptionCacheContainer mFontDescriptionSizeCache; ///< LRU Cache container of glyph

  std::vector<EllipsisItem>         mEllipsisCache;     ///< Caches ellipsis glyphs by point size and language.
  std::vector<PixelBufferCacheItem> mPixelBufferCache;  ///< Caches the pixel buffer of a url.
  std::vector<EmbeddedItem>         mEmbeddedItemCache; ///< Cache embedded items.

  FontPathList                              mCustomFontDirectories;    ///< Cache custom font directories to recovery upon reinitialization.
  std::unique_ptr<FontFaceManager>          mFontFaceManager;          ///< The freetype font face manager. It will cache font face.
  std::unique_ptr<GlyphCacheManager>        mGlyphCacheManager;        ///< The glyph cache manager. It will cache this face's glyphs.
  std::unique_ptr<ColorGlyphColrRasterizer> mColorGlyphColrRasterizer; ///< COLRv1 paint bounds/rasterization helper.

private:                                                           // Member value
  size_t mLatestValidatedFont{std::numeric_limits<size_t>::max()}; ///< Vector index, invalidated before selection erase.

  FontDescriptionSizeCacheKey mLatestFoundCacheKey; ///< Latest found font description and id in FindFont()
  FontCacheIndex              mLatestFoundCacheIndex;

  uint32_t       mFontCacheCount;
  FontCacheIndex mLatestUsedFont{
    std::numeric_limits<FontCacheIndex>::max()}; ///< Avoid repeated recency updates within a font run.
  bool mDefaultFontDescriptionCached : 1;        ///< Whether the default font is cached or not
  bool mDefaultFontsCached : 1;                  ///< A successful empty list is cached too.
};

} //namespace DALI_NAMESPACE::TextAbstraction::Internal

#endif // DALI_INTERNAL_TEXT_ABSTRACTION_FONT_CLIENT_PLUGIN_CACHE_HANDLER_H
