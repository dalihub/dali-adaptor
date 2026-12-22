#ifndef DALI_INTERNAL_TEXT_ABSTRACTION_FONT_CLIENT_PLUGIN_IMPL_H
#define DALI_INTERNAL_TEXT_ABSTRACTION_FONT_CLIENT_PLUGIN_IMPL_H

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

// INTERNAL INCLUDES
#include <dali/devel-api/text-abstraction/bitmap-font.h>
#include <dali/devel-api/text-abstraction/font-metrics.h>
#include <dali/devel-api/text-abstraction/glyph-info.h>
#include <dali/internal/text/text-abstraction/font-client-impl.h>
#include <dali/internal/text/text-abstraction/plugin/bitmap-font-cache-item.h>
#include <dali/internal/text/text-abstraction/plugin/embedded-item.h>
#include <dali/internal/text/text-abstraction/plugin/font-face-cache-item.h>
#include <dali/internal/text/text-abstraction/plugin/pixel-buffer-cache-item.h>

#ifdef ENABLE_VECTOR_BASED_TEXT_RENDERING
#include <third-party/glyphy/vector-font-cache.h>
#else
class VectorFontCache;
#endif

// EXTERNAL INCLUDES
#include <dali/public-api/images/pixel-buffer.h>
#include <unordered_map>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_GLYPH_H
#include FT_STROKER_H
#include FT_SYNTHESIS_H
#include FT_MULTIPLE_MASTERS_H

// forward declarations of font config types.
struct _FcCharSet;
struct _FcFontSet;
struct _FcPattern;

namespace DALI_NAMESPACE
{
namespace TextAbstraction
{
namespace Internal
{
/**
 * @brief Type used for indices addressing the vector with front descriptions of validated fonts.
 */
typedef uint32_t FontDescriptionId;

/**
 * @brief Vector of character sets.
 */
typedef Vector<_FcCharSet*> CharacterSetList;

// Internal, client-local candidate index. Zero is invalid; never a FontId.
using FallbackCandidateId = uint32_t;
// Ordered occurrences, including duplicates. Owned references are released by CacheHandler.
using FallbackFontList = std::vector<FallbackCandidateId>;

/**
 * @brief FontClient implementation.
 */
struct FontClient::Plugin
{
public: // Dali::TextAbstraction::FontClient
  /**
   * Constructor.
   *
   * Initializes the FreeType library.
   * Initializes the dpi values.
   *
   * @param[in] fontFileManager The shared font file manager.
   * @param[in] horizontalDpi The horizontal dpi.
   * @param[in] verticalDpi The vertical dpi.
   * @param[in] systemLocale The owning thread's initial system locale snapshot.
   */
  Plugin(TextAbstraction::FontFileManager fontFileManager, unsigned int horizontalDpi, unsigned int verticalDpi, const std::string& systemLocale);

  /**
   * Default destructor.
   *
   * Frees any allocated resource.
   */
  ~Plugin();

  /**
   * @copydoc Dali::TextAbstraction::FontClient::ClearCache()
   */
  void ClearCache() const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::ClearCacheOnLocaleChanged()
   */
  void ClearCacheOnLocaleChanged(const std::string& systemLocale) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::SetDpi()
   */
  void SetDpi(unsigned int horizontalDpi, unsigned int verticalDpi);

  /**
   * @copydoc Dali::TextAbstraction::FontClient::ResetSystemDefaults()
   */
  void ResetSystemDefaults() const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::InitDefaultFontDescription()
   */
  void InitDefaultFontDescription() const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetDefaultPlatformFontDescription(FontDescription&, const std::string&)
   */
  void GetDefaultPlatformFontDescription(FontDescription&   fontDescription,
                                         const std::string& language) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetDefaultFonts()
   */
  void GetDefaultFonts(FontList& defaultFonts) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetSystemFonts()
   */
  void GetSystemFonts(FontList& systemFonts) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetDescription()
   */
  void GetDescription(FontId fontId, FontDescription& fontDescription) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetPointSize()
   */
  PointSize26Dot6 GetPointSize(FontId fontId) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::IsCharacterSupportedByFont()
   */
  bool IsCharacterSupportedByFont(FontId fontId, Character character) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::FindDefaultFont(Character, PointSize26Dot6, bool, const std::string&)
   */
  FontId FindDefaultFont(Character          character,
                         PointSize26Dot6    requestedPointSize,
                         bool               preferColor,
                         const std::string& language) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::FindFallbackFont(Character, const FontDescription&, PointSize26Dot6, bool, const std::string&)
   */
  FontId FindFallbackFont(Character              character,
                          const FontDescription& fontDescription,
                          PointSize26Dot6        requestedPointSize,
                          bool                   preferColor,
                          const std::string&     language) const;

  /**
   * @see Dali::TextAbstraction::FontClient::GetFontId( const FontPath& path, PointSize26Dot6 requestedPointSize, FaceIndex faceIndex )
   *
   * @param[in] cacheDescription Whether to cache the font description.
   */
  FontId GetFontIdByPath(const FontPath& path,
                         PointSize26Dot6 requestedPointSize,
                         FaceIndex       faceIndex,
                         bool            cacheDescription,
                         Property::Map*  variationsMapPtr = nullptr) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetFontId(const FontDescription&, PointSize26Dot6, FaceIndex, Property::Map*, const std::string&)
   */
  FontId GetFontId(const FontDescription& fontDescription,
                   PointSize26Dot6        requestedPointSize,
                   FaceIndex              faceIndex,
                   Property::Map*         variationsMapPtr,
                   const std::string&     language) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetFontId( const BitmapFont& bitmapFont )
   */
  FontId GetFontId(const BitmapFont& bitmapFont) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::IsScalable( const FontPath& path )
   */
  bool IsScalable(const FontPath& path) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::IsScalable( const FontDescription& fontDescription )
   */
  bool IsScalable(const FontDescription& fontDescription) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetFixedSizes()
   */
  void GetFixedSizes(const FontPath& path, Dali::Vector<PointSize26Dot6>& sizes) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetFixedSizes()
   */
  void GetFixedSizes(const FontDescription&         fontDescription,
                     Dali::Vector<PointSize26Dot6>& sizes) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::HasItalicStyle()
   */
  bool HasItalicStyle(FontId fontId) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetFontMetrics()
   */
  void GetFontMetrics(FontId fontId, FontMetrics& metrics) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetGlyphIndex()
   */
  GlyphIndex GetGlyphIndex(FontId fontId, Character charcode) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetGlyphIndex()
   */
  GlyphIndex GetGlyphIndex(FontId fontId, Character charcode, Character variantSelector) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetGlyphMetrics()
   */
  bool GetGlyphMetrics(GlyphInfo* array, uint32_t size, GlyphType type, bool horizontal) const;

  /**
   * Helper for GetGlyphMetrics when using bitmaps
   */
  bool GetBitmapMetrics(GlyphInfo* array, uint32_t size, bool horizontal) const;

  /**
   * Helper for GetGlyphMetrics when using vectors
   */
  bool GetVectorMetrics(GlyphInfo* array, uint32_t size, bool horizontal) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::CreateBitmap( FontId fontId, GlyphIndex glyphIndex, bool isItalicRequired, bool isBoldRequired, Dali::TextAbstraction::GlyphBufferData& data, int outlineWidth )
   */
  void CreateBitmap(FontId fontId, GlyphIndex glyphIndex, bool isItalicRequired, bool isBoldRequired, Dali::TextAbstraction::GlyphBufferData& data, int outlineWidth) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::CreateBitmap( FontId fontId, GlyphIndex glyphIndex, int outlineWidth )
   */
  PixelData CreateBitmap(FontId fontId, GlyphIndex glyphIndex, int outlineWidth) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::CreateVectorBlob()
   */
  void CreateVectorBlob(FontId fontId, GlyphIndex glyphIndex, VectorBlob*& blob, unsigned int& blobLength, unsigned int& nominalWidth, unsigned int& nominalHeight) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetEllipsisGlyph(PointSize26Dot6, const std::string&)
   */
  const GlyphInfo& GetEllipsisGlyph(PointSize26Dot6 requestedPointSize, const std::string& language) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::IsColorGlyph()
   */
  bool IsColorGlyph(FontId fontId, GlyphIndex glyphIndex) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::IsColorFont()
   */
  bool IsColorFont(FontId fontId) const;

  /**
   * @brief Checks whether a font is renderable by the COLRv1 renderer.
   *
   * This is a font-level capability query. Bitmap color fonts such as
   * CBDT/CBLC are handled by the legacy FT_LOAD_COLOR path and return false.
   *
   * @param[in] fontId The font identifier.
   * @return @e true if the font is renderable by the COLRv1 renderer.
   */
  bool IsRenderableColrV1Font(FontId fontId) const;

  /**
   * @brief Checks whether a glyph has a renderable COLRv1 root paint.
   *
   * This is a glyph-level capability query and must not rasterize the glyph.
   *
   * @param[in] fontId The font identifier.
   * @param[in] glyphIndex The glyph index.
   * @return @e true if the glyph has a renderable COLRv1 root paint.
   */
  bool IsRenderableColrV1Glyph(FontId fontId, GlyphIndex glyphIndex) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::CreateEmbeddedItem()
   */
  GlyphIndex CreateEmbeddedItem(const TextAbstraction::FontClient::EmbeddedItemDescription& description, Pixel::Format& pixelFormat) const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::EnableAtlasLimitation(bool enabled)
   */
  void EnableAtlasLimitation(bool enabled);

  /**
   * @copydoc Dali::TextAbstraction::FontClient::IsAtlasLimitationEnabled()
   */
  bool IsAtlasLimitationEnabled() const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetMaximumTextAtlasSize()
   */
  Size GetMaximumTextAtlasSize() const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetDefaultTextAtlasSize()
   */
  Size GetDefaultTextAtlasSize() const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetCurrentMaximumBlockSizeFitInAtlas()
   */
  Size GetCurrentMaximumBlockSizeFitInAtlas() const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::SetCurrentMaximumBlockSizeFitInAtlas(const Size& currentMaximumBlockSizeFitInAtlas)
   */
  bool SetCurrentMaximumBlockSizeFitInAtlas(const Size& currentMaximumBlockSizeFitInAtlas);

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetNumberOfPointsPerOneUnitOfPointSize()
   */
  uint32_t GetNumberOfPointsPerOneUnitOfPointSize() const;

  /**
   * @copydoc Dali::TextAbstraction::FontClient::AddCustomFontDirectory()
   */
  bool AddCustomFontDirectory(const FontPath& path);

  /**
   * @copydoc Dali::TextAbstraction::FontClient::GetCustomFontDirectories()
   */
  const FontPathList& GetCustomFontDirectories();

public: // Dali::TextAbstraction::Internal::FontClient
  /**
   * @copydoc Dali::TextAbstraction::Internal::FontClient::GetFreetypeFace()
   */
  FT_FaceRec_* GetFreetypeFace(FontId fontId) const;

  /**
   * @copydoc Dali::TextAbstraction::Internal::FontClient::GetFontType()
   */
  FontDescription::Type GetFontType(FontId fontId) const;

  /**
   * @copydoc Dali::TextAbstraction::Internal::FontClient::GetHarfBuzzFont()
   */
  HarfBuzzFontHandle GetHarfBuzzFont(FontId fontId) const;

  /**
   * @copydoc Dali::TextAbstraction::Internal::FontClient::FontPreCache()
   */
  void FontPreCache(const FontFamilyList& fallbackFamilyList, const FontFamilyList& extraFamilyList, const FontFamily& localeFamily, const bool syncCreation) const;

  /**
   * @copydoc Dali::TextAbstraction::Internal::FontClient::FontPreLoad()
   */
  void FontPreLoad(const FontPathList& fontPathList, const FontPathList& memoryFontPathList, const bool syncCreation) const;

  /**
   * @copydoc Dali::TextAbstraction::Internal::FontClient::RequestPreProcessAbort()
   */
  void RequestPreProcessAbort();

private:
  /**
   * @brief Loads a validated physical description through the existing description-size LRU.
   * @param[in] fontDescriptionId One-based description index in CacheHandler, zero means no match.
   * @param[in] requestedPointSize Requested size in 26.6 points.
   * @param[in] faceIndex Face index; explicit-language requests require zero.
   * @param[in] variationsMapPtr Borrowed optional variation map.
   * @return Client-local FontId, or zero when loading fails.
   */
  FontId GetFontIdFromDescription(FontDescriptionId fontDescriptionId,
                                  PointSize26Dot6   requestedPointSize,
                                  FaceIndex         faceIndex,
                                  Property::Map*    variationsMapPtr) const;

  /**
   * Get the cached font item, recreating an evicted resource from its identity.
   * No font matching or new ID issuance occurs during recreation.
   * @param[in] fontId The font id to search for
   * @return The matching item, or nullptr for an invalid ID or recreation failure.
   */
  const FontCacheItemInterface* GetCachedFontItem(FontId fontId) const;

  /**
   * @brief Loads a covering candidate without losing earlier usable non-color fonts.
   * @param[in] fontList Ordered IDs belonging to this FontClient only.
   * @param[in] character Character to cover.
   * @param[in] requestedPointSize Requested size in 26.6 points.
   * @param[in] preferColor Whether to continue searching for a color font.
   * @param[in] language Empty preserves legacy family revalidation.
   * @return A usable FontId, or zero if no candidate loads.
   */
  FontId FindFontForCharacter(const FallbackFontList& fontList,
                              Character               character,
                              PointSize26Dot6         requestedPointSize,
                              bool                    preferColor,
                              const std::string&      language) const;

  /**
   * @brief Creates a font.
   *
   * @param[in] path The path to the font file name.
   * @param[in] requestedPointSize The requested point size.
   * @param[in] faceIndex A face index.
   * @param[in] cacheDescription Whether to cache the font description.
   * @param[in] variationsMapPtr The variations used in variable fonts.
   * @param[in] restoredFontId Existing identity to restore without matching; zero creates a new identity.
   *
   * @return The font identifier.
   */
  FontId CreateFont(const FontPath& path,
                    PointSize26Dot6 requestedPointSize,
                    FaceIndex       faceIndex,
                    bool            cacheDescription,
                    Property::Map*  variationsMapPtr,
                    FontId          restoredFontId = 0u) const;

  /**
   * @brief Creates a scalable face font cache item.
   *
   * Handles variations setup, atlas limitation point size search,
   * face activation, FontMetrics creation, FontFaceCacheItem construction,
   * and cache registration. Used by RenderableColrV1, NotRenderableColorFont,
   * and normal scalable font paths in CreateFont().
   *
   * @param[in] ftFace The FreeType face handle.
   * @param[in] path The path to the font file.
   * @param[in,out] requestedPointSize The requested point size (may be reduced by atlas limitation).
   * @param[in] faceIndex A face index.
   * @param[in] variationsMapPtr The variations used in variable fonts.
   * @param[in] hasColorTables Whether the font has color tables.
   * @param[in] colorInfo Pre-computed color font table info.
   * @param[in] renderability The color font renderability classification.
   * @param[in] identityPointSize Caller size before atlas limitation.
   * @param[in] restoredFontId Existing identity, or zero for a new font.
   *
   * @return The font identifier, or 0 on failure.
   */
  FontId CreateScalableFaceFont(FT_Face                                 ftFace,
                                const FontPath&                         path,
                                PointSize26Dot6&                        requestedPointSize,
                                FaceIndex                               faceIndex,
                                Property::Map*                          variationsMapPtr,
                                bool                                    hasColorTables,
                                const FontFaceManager::ColorFontInfo&   colorInfo,
                                FontFaceManager::ColorFontRenderability renderability,
                                PointSize26Dot6                         identityPointSize,
                                FontId                                  restoredFontId) const;

  /**
   * @brief Caches font data for the specified font path if it is not already cached.
   *
   * If the font data is not already cached, this function will load the font file
   * from disk and cache the data for future use.
   *
   * @param[in] fontPath The font path to cache the data for.
   */
  void CacheFontDataFromFile(const FontPath& fontPath) const;

  /**
   * @brief Caches FreeType face for the specified font path if it is not already cached.
   *
   * If the font face is not already cached, this function will perform the new face
   * from font file and cache the face for future use.
   *
   * @param[in] fontPath The font path to cache the face for.
   */
  void CacheFontFaceFromFile(const FontPath& fontPath) const;

private:
  Plugin(const Plugin&)            = delete;
  Plugin& operator=(const Plugin&) = delete;

private:
  FT_Library mFreeTypeLibrary; ///< A handle to a FreeType library instance.

  TextAbstraction::FontFileManager mFontFileManager; ///< A handle to FontFileManager.

  unsigned int mDpiHorizontal; ///< Horizontal dpi.
  unsigned int mDpiVertical;   ///< Vertical dpi.

  bool    mPreProcessAbortRequested : 1;      ///< Whether a pre-process abort has been requested or not.
  bool    mIsAtlasLimitationEnabled : 1;      ///< Whether the validation on maximum atlas block size, then reduce block size to fit into it is enabled or not.
  Vector2 mCurrentMaximumBlockSizeFitInAtlas; ///< The current maximum size (width, height) of text-atlas-block.

private:
  VectorFontCache* mVectorFontCache; ///< Separate cache for vector data blobs etc.

  struct CacheHandler;
  CacheHandler* mCacheHandler; ///< Seperate cache for font data.
};

} // namespace Internal

} // namespace TextAbstraction

} //namespace DALI_NAMESPACE

#endif // DALI_INTERNAL_TEXT_ABSTRACTION_FONT_CLIENT_PLUGIN_IMPL_H
