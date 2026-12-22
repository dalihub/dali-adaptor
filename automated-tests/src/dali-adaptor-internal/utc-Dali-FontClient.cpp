/*
 * Copyright (c) 2014 Samsung Electronics Co., Ltd.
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
#include <dali/dali.h>
#include <dali/devel-api/text-abstraction/bitmap-font.h>
#include <dali/devel-api/text-abstraction/font-client.h>
#include <dali/devel-api/text-abstraction/font-file-manager.h>
#include <dali/devel-api/text-abstraction/font-metrics.h>
#include <dali/devel-api/text-abstraction/glyph-info.h>
#include <dali/integration-api/pixel-data-integ.h>
#include <dali/internal/system/common/locale-context.h>
#include <dali/internal/text/text-abstraction/font-client-log.h>
#include <dali/internal/text/text-abstraction/plugin/font-client-utils.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

// Inspect internal ownership without adding a production test API.
#define private public
#include <dali/internal/text/text-abstraction/font-client-impl.h>
#include <dali/internal/text/text-abstraction/plugin/font-client-plugin-cache-handler.h>
#undef private
#include <dali/internal/text/text-abstraction/plugin/font-face-cache-item.h>
#include FT_MODULE_H

using namespace Dali;

namespace
{
using FontCacheHandler = TextAbstraction::Internal::FontClient::Plugin::CacheHandler;

FontCacheHandler& GetFontCacheHandler(TextAbstraction::FontClient client)
{
  return *TextAbstraction::GetImplementation(client).mPlugin->mCacheHandler;
}

hb_font_t* GetTestHarfBuzzFont(TextAbstraction::FontClient client, TextAbstraction::FontId id)
{
  return static_cast<hb_font_t*>(TextAbstraction::GetImplementation(client).GetHarfBuzzFont(id));
}

std::vector<int64_t> ShapeFontState(hb_font_t* font)
{
  if(!font)
  {
    return {};
  }
  int x, y;
  hb_font_get_scale(font, &x, &y);
  std::vector<int64_t> result{x, y};
  unsigned int         coordinateCount = 0u;
  const int*           coordinates     = hb_font_get_var_coords_normalized(font, &coordinateCount);
  result.push_back(coordinateCount);
  for(unsigned int index = 0u; index < coordinateCount; ++index)
  {
    result.push_back(coordinates[index]);
  }
  hb_buffer_t* buffer = hb_buffer_create();
  hb_buffer_add_utf8(buffer, "AV office a\xcc\x81", -1, 0, -1);
  hb_buffer_guess_segment_properties(buffer);
  hb_shape(font, buffer, nullptr, 0u);
  unsigned int count     = 0u;
  const auto*  infos     = hb_buffer_get_glyph_infos(buffer, &count);
  const auto*  positions = hb_buffer_get_glyph_positions(buffer, &count);
  for(unsigned int index = 0u; index < count; ++index)
  {
    result.insert(result.end(), {infos[index].codepoint, infos[index].cluster,
                                 positions[index].x_advance, positions[index].y_advance,
                                 positions[index].x_offset, positions[index].y_offset});
  }
  hb_buffer_destroy(buffer);
  return result;
}

bool HasValidFallbackReferences(const FontCacheHandler& handler)
{
  std::vector<uint32_t> references(handler.mFallbackCandidates.size(), 0u);
  const auto            count = [&references](const TextAbstraction::Internal::FallbackFontList& fonts)
  {
    for(auto id : fonts)
    {
      if(id == 0u || id > references.size())
      {
        return false;
      }
      ++references[id - 1u];
    }
    return true;
  };
  if(!count(handler.mDefaultFonts)) return false;
  for(const auto& query : handler.mFallbackCache)
  {
    if(!count(query.fallbackFonts)) return false;
  }
  uint32_t live = 0u;
  for(size_t index = 0u; index < references.size(); ++index)
  {
    const auto& candidate = handler.mFallbackCandidates[index];
    if(candidate.references != references[index]) return false;
    if(references[index])
    {
      if(!candidate.characterSet) return false;
      ++live;
    }
  }
  return live == handler.mLiveFallbackCandidates;
}

bool ConfigureFallbackFixture(FontCacheHandler& handler)
{
  if(handler.mFontConfig)
  {
    FcConfigDestroy(handler.mFontConfig);
  }
  handler.mFontConfig             = FcConfigCreate();
  handler.mFontConfigReloadNeeded = false;
  return handler.mFontConfig &&
         FcConfigAppFontAddFile(handler.mFontConfig, reinterpret_cast<const FcChar8*>(TEST_RESOURCE_DIR "/fonts/dejavu/DejaVuSans.ttf")) &&
         FcConfigBuildFonts(handler.mFontConfig);
}
} // namespace

int UtcDaliFontClientLogDisabledP(void)
{
  DALI_TEST_EQUALS(setenv("DALI_LOG_DISABLE", "1", 1), 0, TEST_LOCATION);

  int argumentEvaluationCount = 0;
  FONT_LOG_MESSAGE(Dali::Integration::Log::INFO, "%d", ++argumentEvaluationCount);

  DALI_TEST_EQUALS(argumentEvaluationCount, 0, TEST_LOCATION);

  END_TEST;
}

int UtcDaliFontClientConvertBorrowedGrayBitmap(void)
{
  unsigned char pixels[] = {0, 64, 128, 255};
  FT_Bitmap     bitmap{};
  bitmap.width      = 2u;
  bitmap.rows       = 2u;
  bitmap.pitch      = 2;
  bitmap.pixel_mode = FT_PIXEL_MODE_GRAY;
  bitmap.buffer     = pixels;

  TextAbstraction::GlyphBufferData upright;
  TextAbstraction::Internal::ConvertBitmap(upright, bitmap, false);
  DALI_TEST_CHECK(!upright.isBufferOwned);
  DALI_TEST_CHECK(upright.buffer == pixels);

  TextAbstraction::GlyphBufferData italic;
  TextAbstraction::Internal::ConvertBitmap(italic, bitmap, true);
  DALI_TEST_CHECK(italic.isBufferOwned);
  DALI_TEST_CHECK(italic.buffer && italic.buffer != pixels);
  DALI_TEST_CHECK(bitmap.buffer == pixels);
  END_TEST;
}

int UtcDaliFontClient(void)
{
  const int ORDERED_VALUES[] = {-1, 50, 63, 75, 87, 100, 113, 125, 150, 200};

  const unsigned int NUM_OF_ORDERED_VALUES = sizeof(ORDERED_VALUES) / sizeof(int);

  TestApplication application;
  int             result = 0;

  tet_infoline("UtcDaliFontClient No table");
  result = TextAbstraction::Internal::ValueToIndex(100, NULL, 0u);
  DALI_TEST_EQUALS(-1, result, TEST_LOCATION);

  tet_infoline("UtcDaliFontClient Non defined values");
  result = TextAbstraction::Internal::ValueToIndex(-1, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(0, result, TEST_LOCATION);
  result = TextAbstraction::Internal::ValueToIndex(-3, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(0, result, TEST_LOCATION);

  tet_infoline("UtcDaliFontClient Between non defined and first of range.");
  result = TextAbstraction::Internal::ValueToIndex(0, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(1, result, TEST_LOCATION);
  result = TextAbstraction::Internal::ValueToIndex(30, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(1, result, TEST_LOCATION);
  result = TextAbstraction::Internal::ValueToIndex(49, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(1, result, TEST_LOCATION);

  tet_infoline("UtcDaliFontClient Defined in range");
  for(unsigned int index = 1u; index < NUM_OF_ORDERED_VALUES; ++index)
  {
    result = TextAbstraction::Internal::ValueToIndex(ORDERED_VALUES[index], ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
    DALI_TEST_EQUALS(index, result, TEST_LOCATION);
  }

  tet_infoline("UtcDaliFontClient Non defined in range");
  result = TextAbstraction::Internal::ValueToIndex(51, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(1, result, TEST_LOCATION);
  result = TextAbstraction::Internal::ValueToIndex(55, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(1, result, TEST_LOCATION);
  result = TextAbstraction::Internal::ValueToIndex(62, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(2, result, TEST_LOCATION);
  result = TextAbstraction::Internal::ValueToIndex(64, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(2, result, TEST_LOCATION);
  result = TextAbstraction::Internal::ValueToIndex(151, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(8, result, TEST_LOCATION);
  result = TextAbstraction::Internal::ValueToIndex(175, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(9, result, TEST_LOCATION);
  result = TextAbstraction::Internal::ValueToIndex(176, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(9, result, TEST_LOCATION);
  result = TextAbstraction::Internal::ValueToIndex(199, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(9, result, TEST_LOCATION);

  tet_infoline("UtcDaliFontClient above of range");
  result = TextAbstraction::Internal::ValueToIndex(220, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(9, result, TEST_LOCATION);
  result = TextAbstraction::Internal::ValueToIndex(500, ORDERED_VALUES, NUM_OF_ORDERED_VALUES - 1u);
  DALI_TEST_EQUALS(9, result, TEST_LOCATION);

  END_TEST;
}

int UtcDaliFontClientNew(void)
{
  TestApplication application;

  TextAbstraction::FontClient fontClient = TextAbstraction::FontClient::Get();
  fontClient.SetDpi(30, 40);
  TextAbstraction::FontClient anotherClient = TextAbstraction::FontClient::New(50, 60);

  uint32_t horizontalDpi;
  uint32_t verticalDpi;

  tet_printf("Check default font client set dpi well\n");
  fontClient.GetDpi(horizontalDpi, verticalDpi);

  DALI_TEST_EQUALS(30, horizontalDpi, TEST_LOCATION);
  DALI_TEST_EQUALS(40, verticalDpi, TEST_LOCATION);

  tet_printf("Check another font client set dpi well\n");
  anotherClient.GetDpi(horizontalDpi, verticalDpi);

  DALI_TEST_EQUALS(50, horizontalDpi, TEST_LOCATION);
  DALI_TEST_EQUALS(60, verticalDpi, TEST_LOCATION);

  END_TEST;
}
int UtcDaliFontClientAtlasLimitation(void)
{
  TestApplication             application;
  bool                        result     = 0;
  TextAbstraction::FontClient fontClient = TextAbstraction::FontClient::Get();

  tet_infoline("UtcDaliFontClientAtlasLimitation Default");
  result = fontClient.IsAtlasLimitationEnabled();
  DALI_TEST_EQUALS(TextAbstraction::FontClient::DEFAULT_ATLAS_LIMITATION_ENABLED, result, TEST_LOCATION);

  tet_infoline("UtcDaliFontClientAtlasLimitation Enabled");
  fontClient.EnableAtlasLimitation(true);
  result = fontClient.IsAtlasLimitationEnabled();
  DALI_TEST_EQUALS(true, result, TEST_LOCATION);

  tet_infoline("UtcDaliFontClientAtlasLimitation Disabled");
  fontClient.EnableAtlasLimitation(false);
  result = fontClient.IsAtlasLimitationEnabled();
  DALI_TEST_EQUALS(false, result, TEST_LOCATION);
  END_TEST;
}

const std::string DEFAULT_FONT_DIR("/resources/fonts");
const uint32_t    MAX_WIDTH_FIT_IN_ATLAS  = TextAbstraction::FontClient::MAX_TEXT_ATLAS_WIDTH - TextAbstraction::FontClient::PADDING_TEXT_ATLAS_BLOCK;
const uint32_t    MAX_HEIGHT_FIT_IN_ATLAS = TextAbstraction::FontClient::MAX_TEXT_ATLAS_HEIGHT - TextAbstraction::FontClient::PADDING_TEXT_ATLAS_BLOCK;

int UtcDaliFontClientPreloadedDataSurvivesPeerDestruction(void)
{
  TestApplication application;

  const std::string path = std::string(TEST_RESOURCE_DIR) + "/fonts/dejavu/DejaVuSans.ttf";
  std::ifstream     file(path, std::ios::binary | std::ios::ate);
  DALI_TEST_CHECK(file.good());
  const auto size = file.tellg();
  DALI_TEST_CHECK(size > 0);
  Vector<uint8_t> bytes;
  bytes.Resize(static_cast<Vector<uint8_t>::SizeType>(size));
  file.seekg(0);
  file.read(reinterpret_cast<char*>(bytes.Begin()), static_cast<std::streamsize>(size));
  DALI_TEST_CHECK(file.good());

  auto manager = TextAbstraction::FontFileManager::Get();
  manager.CacheFontFile(path, std::move(bytes), size);
  Any            cachedBytes;
  std::streampos cachedSize;
  DALI_TEST_CHECK(manager.FindFontFile(path, cachedBytes, cachedSize));
  auto* const backing = AnyCast<uint8_t*>(cachedBytes);

  auto survivor = TextAbstraction::FontClient::New(96, 96);
  survivor.InitDefaultFontDescription(); ///< To make ensure that mFontConfig is initialized.
  const auto fontId = survivor.GetFontId(path, 24 * 64);
  DALI_TEST_CHECK(fontId != 0u);
  const auto glyph = survivor.GetGlyphIndex(fontId, 'A');
  DALI_TEST_CHECK(glyph != 0u);

  {
    auto peer = TextAbstraction::FontClient::New(96, 96);
    peer.InitDefaultFontDescription(); ///< To make ensure that mFontConfig is initialized.
    DALI_TEST_CHECK(peer.GetFontId(path, 24 * 64) != 0u);
  }

  // Destroying one client must preserve bytes borrowed by another client's face.
  DALI_TEST_CHECK(manager.FindFontFile(path, cachedBytes, cachedSize));
  DALI_TEST_CHECK(AnyCast<uint8_t*>(cachedBytes) == backing);
  DALI_TEST_EQUALS(cachedSize, size, TEST_LOCATION);
  DALI_TEST_EQUALS(survivor.GetGlyphIndex(fontId, 'A'), glyph, TEST_LOCATION);
  TextAbstraction::GlyphBufferData bitmap;
  survivor.CreateBitmap(fontId, glyph, false, false, bitmap, 0);
  DALI_TEST_CHECK(bitmap.buffer != nullptr);
  DALI_TEST_CHECK(bitmap.width > 0u && bitmap.height > 0u);

  survivor.Reset();
  // The shared manager remains an owner even after the last client is gone.
  DALI_TEST_CHECK(manager.FindFontFile(path, cachedBytes, cachedSize));
  DALI_TEST_CHECK(AnyCast<uint8_t*>(cachedBytes) == backing);
  manager.ClearCache(); // No memory-backed faces remain.
  DALI_TEST_CHECK(!manager.FindFontFile(path));
  END_TEST;
}

int UtcDaliFontClientAtlasLimitationEnabled(void)
{
  TestApplication application;

  char*             pathNamePtr = get_current_dir_name();
  const std::string pathName(pathNamePtr);
  free(pathNamePtr);

  TextAbstraction::FontClient fontClient = TextAbstraction::FontClient::Get();
  fontClient.EnableAtlasLimitation(true);

  // The font file "DejaVuSans.ttf" is copied from Toolkit to Adaptor to make test-case of specific font-family.
  // Note the block size depends on font-family.
  // This is to create FontDescription and pass it to GetFontId with point-size (various cases).
  TextAbstraction::FontDescription fontDescription;
  fontDescription.path   = pathName + DEFAULT_FONT_DIR + "/dejavu/DejaVuSans.ttf";
  fontDescription.family = "DejaVuSans";
  fontDescription.width  = TextAbstraction::FontWidth::NONE;
  fontDescription.weight = TextAbstraction::FontWeight::NORMAL;
  fontDescription.slant  = TextAbstraction::FontSlant::NONE;

  // Block's width or height are less than 512
  tet_infoline("UtcDaliFontClientAtlasLimitationEnabled PointSize=200");
  uint32_t                         pointSize200 = 200 * TextAbstraction::FontClient::NUMBER_OF_POINTS_PER_ONE_UNIT_OF_POINT_SIZE;
  TextAbstraction::FontId          fontId200    = fontClient.GetFontId(fontDescription, pointSize200);
  TextAbstraction::GlyphBufferData glyphBufferData200;
  glyphBufferData200.width  = 0;
  glyphBufferData200.height = 0;
  fontClient.CreateBitmap(fontId200, 68, false, false, glyphBufferData200, 0);

  DALI_TEST_GREATER(MAX_WIDTH_FIT_IN_ATLAS, glyphBufferData200.width, TEST_LOCATION);
  DALI_TEST_GREATER(MAX_HEIGHT_FIT_IN_ATLAS, glyphBufferData200.height, TEST_LOCATION);

  // Block's width or height are  greater than 512 and less than 1024
  uint32_t pointSize1000 = 1000 * TextAbstraction::FontClient::NUMBER_OF_POINTS_PER_ONE_UNIT_OF_POINT_SIZE;
  tet_infoline("UtcDaliFontClientAtlasLimitationEnabled PointSize=1000");
  TextAbstraction::FontId          fontId1000 = fontClient.GetFontId(fontDescription, pointSize1000);
  TextAbstraction::GlyphBufferData glyphBufferData1000;
  glyphBufferData1000.width  = 0;
  glyphBufferData1000.height = 0;
  fontClient.CreateBitmap(fontId1000, 68, false, false, glyphBufferData1000, 0);

  DALI_TEST_GREATER(MAX_WIDTH_FIT_IN_ATLAS, glyphBufferData1000.width, TEST_LOCATION);
  DALI_TEST_GREATER(MAX_HEIGHT_FIT_IN_ATLAS, glyphBufferData1000.height, TEST_LOCATION);

  // Block's width or height are greater than 1024 and less than 2048
  uint32_t pointSize2000 = 2000 * TextAbstraction::FontClient::NUMBER_OF_POINTS_PER_ONE_UNIT_OF_POINT_SIZE;
  tet_infoline("UtcDaliFontClientAtlasLimitationEnabled PointSize=2000");
  TextAbstraction::FontId          fontId2000 = fontClient.GetFontId(fontDescription, pointSize2000);
  TextAbstraction::GlyphBufferData glyphBufferData2000;
  glyphBufferData2000.width  = 0;
  glyphBufferData2000.height = 0;
  fontClient.CreateBitmap(fontId2000, 68, false, false, glyphBufferData2000, 0);

  DALI_TEST_GREATER(MAX_WIDTH_FIT_IN_ATLAS, glyphBufferData2000.width, TEST_LOCATION);
  DALI_TEST_GREATER(MAX_HEIGHT_FIT_IN_ATLAS, glyphBufferData2000.height, TEST_LOCATION);

  END_TEST;
}

int UtcDaliFontClientAtlasLimitationDisabled(void)
{
  TestApplication application;

  char*             pathNamePtr = get_current_dir_name();
  const std::string pathName(pathNamePtr);
  free(pathNamePtr);

  TextAbstraction::FontClient fontClient = TextAbstraction::FontClient::Get();
  fontClient.EnableAtlasLimitation(false);

  TextAbstraction::FontDescription fontDescription;
  fontDescription.path   = pathName + DEFAULT_FONT_DIR + "/dejavu/DejaVuSans.ttf";
  fontDescription.family = "DejaVuSans";
  fontDescription.width  = TextAbstraction::FontWidth::NONE;
  fontDescription.weight = TextAbstraction::FontWeight::NORMAL;
  fontDescription.slant  = TextAbstraction::FontSlant::NONE;

  // Block's width or height are less than 512
  tet_infoline("UtcDaliFontClientAtlasLimitationDisabled PointSize=200");
  uint32_t                         pointSize200 = 200 * TextAbstraction::FontClient::NUMBER_OF_POINTS_PER_ONE_UNIT_OF_POINT_SIZE;
  TextAbstraction::FontId          fontId200    = fontClient.GetFontId(fontDescription, pointSize200);
  TextAbstraction::GlyphBufferData glyphBufferData200;
  glyphBufferData200.width  = 0;
  glyphBufferData200.height = 0;
  fontClient.CreateBitmap(fontId200, 68, false, false, glyphBufferData200, 0);

  DALI_TEST_GREATER(512u, glyphBufferData200.width, TEST_LOCATION);  //93u
  DALI_TEST_GREATER(512u, glyphBufferData200.height, TEST_LOCATION); //115u

  // Block's width or height are  greater than 512 and less than 1024
  tet_infoline("UtcDaliFontClientAtlasLimitationDisabled PointSize=1000");
  uint32_t                         pointSize1000 = 1000 * TextAbstraction::FontClient::NUMBER_OF_POINTS_PER_ONE_UNIT_OF_POINT_SIZE;
  TextAbstraction::FontId          fontId1000    = fontClient.GetFontId(fontDescription, pointSize1000);
  TextAbstraction::GlyphBufferData glyphBufferData1000;
  glyphBufferData1000.width  = 0;
  glyphBufferData1000.height = 0;
  fontClient.CreateBitmap(fontId1000, 68, false, false, glyphBufferData1000, 0);

  DALI_TEST_GREATER(512u, glyphBufferData1000.width, TEST_LOCATION);  //462u
  DALI_TEST_GREATER(glyphBufferData1000.height, 512u, TEST_LOCATION); //574u

  // Block's width or height are greater than 1024 and less than 2048
  tet_infoline("UtcDaliFontClientAtlasLimitationDisabled PointSize=2000");
  uint32_t                         pointSize2000 = 2000 * TextAbstraction::FontClient::NUMBER_OF_POINTS_PER_ONE_UNIT_OF_POINT_SIZE;
  TextAbstraction::FontId          fontId2000    = fontClient.GetFontId(fontDescription, pointSize2000);
  TextAbstraction::GlyphBufferData glyphBufferData2000;
  glyphBufferData2000.width  = 0;
  glyphBufferData2000.height = 0;
  fontClient.CreateBitmap(fontId2000, 68, false, false, glyphBufferData2000, 0);

  DALI_TEST_GREATER(1024u, glyphBufferData2000.width, TEST_LOCATION);  //924u
  DALI_TEST_GREATER(glyphBufferData2000.height, 1024u, TEST_LOCATION); //1148u

  // Test GlyphBufferData move
  TextAbstraction::GlyphBufferData movedGlyphBufferData2000 = std::move(glyphBufferData2000);

  for(int i = 0; i < 50; ++i)
  {
    TextAbstraction::GlyphBufferData dummy = std::move(movedGlyphBufferData2000);
    movedGlyphBufferData2000               = std::move(dummy);

    // Test moved GlyphBufferData destruct well
  }

  DALI_TEST_GREATER(1024u, movedGlyphBufferData2000.width, TEST_LOCATION);  //924u
  DALI_TEST_GREATER(movedGlyphBufferData2000.height, 1024u, TEST_LOCATION); //1148u

  END_TEST;
}

int UtcDaliFontClientCurrentMaximumBlockSizeFitInAtlas(void)
{
  TestApplication application;
  tet_infoline(" UtcDaliFontClientCurrentMaximumBlockSizeFitInAtlas ");

  bool                        isChanged;
  TextAbstraction::FontClient fontClient;
  fontClient = TextAbstraction::FontClient::Get();

  Size defaultTextAtlasSize              = fontClient.GetDefaultTextAtlasSize();
  Size maximumTextAtlasSize              = fontClient.GetMaximumTextAtlasSize();
  Size currentMaximumBlockSizeFitInAtlas = fontClient.GetCurrentMaximumBlockSizeFitInAtlas();

  // TODO : This UTC pass only if we don't create fontClient plugin. Currently we always create plugin at Get API, due to performance
  //tet_infoline("CurrentMaximumBlockSizeFitInAtlas start with default ");
  //DALI_TEST_EQUALS(currentMaximumBlockSizeFitInAtlas, defaultTextAtlasSize, TEST_LOCATION);

  currentMaximumBlockSizeFitInAtlas = defaultTextAtlasSize;

  tet_infoline("SetCurrentMaximumBlockSizeFitInAtlas is changed with current ");
  isChanged = fontClient.SetCurrentMaximumBlockSizeFitInAtlas(currentMaximumBlockSizeFitInAtlas);
  DALI_TEST_CHECK(isChanged);

  Size decreaseOnlyWidth(currentMaximumBlockSizeFitInAtlas.width - 1u, currentMaximumBlockSizeFitInAtlas.height);
  tet_infoline("SetCurrentMaximumBlockSizeFitInAtlas is changed with width < current ");
  isChanged = fontClient.SetCurrentMaximumBlockSizeFitInAtlas(decreaseOnlyWidth);
  DALI_TEST_CHECK(isChanged);

  Size decreaseOnlyHeigth(currentMaximumBlockSizeFitInAtlas.width, currentMaximumBlockSizeFitInAtlas.height - 1u);
  tet_infoline("SetCurrentMaximumBlockSizeFitInAtlas is changed with height < current ");
  isChanged = fontClient.SetCurrentMaximumBlockSizeFitInAtlas(decreaseOnlyHeigth);
  DALI_TEST_CHECK(isChanged);

  Size decreaseBoth(currentMaximumBlockSizeFitInAtlas.width - 1u, currentMaximumBlockSizeFitInAtlas.height - 1u);
  tet_infoline("SetCurrentMaximumBlockSizeFitInAtlas is changed with size < current ");
  isChanged = fontClient.SetCurrentMaximumBlockSizeFitInAtlas(decreaseBoth);
  DALI_TEST_CHECK(isChanged);

  Size increaseOnlyWidth(maximumTextAtlasSize.width + 1u, currentMaximumBlockSizeFitInAtlas.height);
  tet_infoline("SetCurrentMaximumBlockSizeFitInAtlas is not changed with width > max ");
  isChanged = fontClient.SetCurrentMaximumBlockSizeFitInAtlas(increaseOnlyWidth);
  DALI_TEST_CHECK(!isChanged);

  Size increaseOnlyHeigth(currentMaximumBlockSizeFitInAtlas.width, maximumTextAtlasSize.height + 1u);
  tet_infoline("SetCurrentMaximumBlockSizeFitInAtlas is not changed with height > max ");
  isChanged = fontClient.SetCurrentMaximumBlockSizeFitInAtlas(increaseOnlyHeigth);
  DALI_TEST_CHECK(!isChanged);

  Size increaseBoth(maximumTextAtlasSize.width + 1u, maximumTextAtlasSize.height + 1u);
  tet_infoline("SetCurrentMaximumBlockSizeFitInAtlas is not changed with size > max ");
  isChanged = fontClient.SetCurrentMaximumBlockSizeFitInAtlas(increaseBoth);
  DALI_TEST_CHECK(!isChanged);

  currentMaximumBlockSizeFitInAtlas = fontClient.GetCurrentMaximumBlockSizeFitInAtlas();
  if(currentMaximumBlockSizeFitInAtlas.width < maximumTextAtlasSize.width && currentMaximumBlockSizeFitInAtlas.height < maximumTextAtlasSize.height)
  {
    tet_infoline("SetCurrentMaximumBlockSizeFitInAtlas is changed with current < size < max ");
    Size increaseWidth = Size(currentMaximumBlockSizeFitInAtlas.width + 1u, currentMaximumBlockSizeFitInAtlas.height);
    isChanged          = fontClient.SetCurrentMaximumBlockSizeFitInAtlas(increaseWidth);
    DALI_TEST_CHECK(isChanged);
    currentMaximumBlockSizeFitInAtlas = fontClient.GetCurrentMaximumBlockSizeFitInAtlas();

    Size increaseHeigth = Size(currentMaximumBlockSizeFitInAtlas.width, currentMaximumBlockSizeFitInAtlas.height + 1u);
    isChanged           = fontClient.SetCurrentMaximumBlockSizeFitInAtlas(increaseHeigth);
    DALI_TEST_CHECK(isChanged);
    currentMaximumBlockSizeFitInAtlas = fontClient.GetCurrentMaximumBlockSizeFitInAtlas();

    Size sizeLessThanMax = Size(currentMaximumBlockSizeFitInAtlas.width + 1u, currentMaximumBlockSizeFitInAtlas.height + 1u);
    isChanged            = fontClient.SetCurrentMaximumBlockSizeFitInAtlas(sizeLessThanMax);

    if(currentMaximumBlockSizeFitInAtlas.width < maximumTextAtlasSize.width && currentMaximumBlockSizeFitInAtlas.height < maximumTextAtlasSize.height)
    {
      DALI_TEST_CHECK(isChanged);
    }
    else
    {
      DALI_TEST_CHECK(!isChanged);
    }

    currentMaximumBlockSizeFitInAtlas = fontClient.GetCurrentMaximumBlockSizeFitInAtlas();

    DALI_TEST_NOT_EQUALS(currentMaximumBlockSizeFitInAtlas, defaultTextAtlasSize, 0.0f, TEST_LOCATION);
    DALI_TEST_EQUALS(currentMaximumBlockSizeFitInAtlas, sizeLessThanMax, TEST_LOCATION);

    tet_infoline("SetCurrentMaximumBlockSizeFitInAtlas is not changed with size == max ");
    isChanged = fontClient.SetCurrentMaximumBlockSizeFitInAtlas(maximumTextAtlasSize);
    DALI_TEST_CHECK(!isChanged);
  }

  currentMaximumBlockSizeFitInAtlas = fontClient.GetCurrentMaximumBlockSizeFitInAtlas();
  DALI_TEST_NOT_EQUALS(currentMaximumBlockSizeFitInAtlas, maximumTextAtlasSize, 0.0f, TEST_LOCATION);

  END_TEST;
}

int UtcDaliFontClientTextAtlasConstants(void)
{
  TestApplication application;
  tet_infoline(" UtcDaliFontClientTextAtlasConstants ");

  TextAbstraction::FontClient fontClient;
  fontClient = TextAbstraction::FontClient::Get();

  Size defaultTextAtlasSize = fontClient.GetDefaultTextAtlasSize();
  Size defaultTextAtlasWidthHeight(TextAbstraction::FontClient::DEFAULT_TEXT_ATLAS_WIDTH, TextAbstraction::FontClient::DEFAULT_TEXT_ATLAS_HEIGHT);
  DALI_TEST_EQUALS(defaultTextAtlasSize, TextAbstraction::FontClient::DEFAULT_TEXT_ATLAS_SIZE, TEST_LOCATION);
  DALI_TEST_EQUALS(defaultTextAtlasSize, defaultTextAtlasWidthHeight, TEST_LOCATION);

  Size maximumTextAtlasSize = fontClient.GetMaximumTextAtlasSize();
  Size maxTextAtlasWidthHeight(TextAbstraction::FontClient::MAX_TEXT_ATLAS_WIDTH, TextAbstraction::FontClient::MAX_TEXT_ATLAS_HEIGHT);
  DALI_TEST_EQUALS(maximumTextAtlasSize, TextAbstraction::FontClient::MAX_TEXT_ATLAS_SIZE, TEST_LOCATION);
  DALI_TEST_EQUALS(maximumTextAtlasSize, maxTextAtlasWidthHeight, TEST_LOCATION);

  uint32_t numberOfPointsPerOneUnitOfPointSize = fontClient.GetNumberOfPointsPerOneUnitOfPointSize();
  DALI_TEST_EQUALS(numberOfPointsPerOneUnitOfPointSize, TextAbstraction::FontClient::NUMBER_OF_POINTS_PER_ONE_UNIT_OF_POINT_SIZE, TEST_LOCATION);

  END_TEST;
}

using namespace Dali::TextAbstraction;

int UtcDaliFontClientGetDefaultFonts(void)
{
  TestApplication application;
  tet_infoline(" UtcDaliFontClientGetDefaultFonts ");

  FontClient fontClient;
  fontClient = FontClient::Get();

  FontList fontList;
  fontClient.GetDefaultFonts(fontList);

  std::ostringstream oss;
  oss << fontList << std::endl;

  tet_printf("FontList: %s", oss.str().c_str());
  DALI_TEST_CHECK(fontList.size() > 0);

  END_TEST;
}

int UtcDaliFontClientGetSystemFonts(void)
{
  TestApplication application;
  tet_infoline(" UtcDaliFontClientGetSystemFonts ");

  FontClient fontClient;
  fontClient = FontClient::Get();

  FontList fontList;
  fontClient.GetSystemFonts(fontList);

  std::ostringstream oss;
  oss << fontList << std::endl;

  tet_printf("FontList: %s", oss.str().c_str());
  DALI_TEST_CHECK(fontList.size() > 0);

  const PointSize26Dot6 pointSize = fontClient.GetPointSize(fontList.size());
  DALI_TEST_EQUALS(pointSize, FontClient::DEFAULT_POINT_SIZE, TEST_LOCATION);

  END_TEST;
}

std::ostream& operator<<(std::ostream& o, const FontDescription& description)
{
  o << "Font path: " << description.path << " family: "
    << " width : " << description.width << " weight : " << description.weight << " slant : " << description.slant << std::endl;
  return o;
}

int UtcDaliFontClientGetDefaultPlatformFontDescription(void)
{
  TestApplication application;
  tet_infoline(" UtcDaliFontClientGetDefaultPlatformFontDescription");

  FontClient fontClient;
  fontClient = FontClient::Get();

  FontDescription fontDescription;
  fontClient.GetDefaultPlatformFontDescription(fontDescription);

  std::ostringstream oss;
  oss << fontDescription;
  tet_printf("%s", oss.str().c_str());

  DALI_TEST_CHECK(fontDescription.path.empty() == false);

  FontId fontId = fontClient.FindFallbackFont('A',
                                              fontDescription,
                                              FontClient::DEFAULT_POINT_SIZE,
                                              true);

  bool supported = fontClient.IsCharacterSupportedByFont(fontId, 'A');
  DALI_TEST_EQUALS(supported, true, TEST_LOCATION);
  END_TEST;
}

namespace
{
constexpr uint8_t U1               = 1u;
constexpr uint8_t U2               = 2u;
constexpr uint8_t U3               = 3u;
constexpr uint8_t U4               = 4u;
constexpr uint8_t U5               = 5u;
constexpr uint8_t U6               = 6u;
constexpr uint8_t U0               = 0u;
constexpr uint8_t UTF8_LENGTH[256] = {
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, // lead byte = 0xxx xxxx (U+0000 - U+007F + some extended ascii characters)
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1,
  U1, //
  U1,
  U1, //

  U2,
  U2,
  U2,
  U2,
  U2,
  U2,
  U2,
  U2,
  U2,
  U2, //
  U2,
  U2,
  U2,
  U2,
  U2,
  U2,
  U2,
  U2,
  U2,
  U2, // lead byte = 110x xxxx (U+0080 - U+07FF)
  U2,
  U2,
  U2,
  U2,
  U2,
  U2,
  U2,
  U2,
  U2,
  U2, //
  U2,
  U2, //

  U3,
  U3,
  U3,
  U3,
  U3,
  U3,
  U3,
  U3,
  U3,
  U3, // lead byte = 1110 xxxx (U+0800 - U+FFFF)
  U3,
  U3,
  U3,
  U3,
  U3,
  U3, //

  U4,
  U4,
  U4,
  U4,
  U4,
  U4,
  U4,
  U4, // lead byte = 1111 0xxx (U+10000 - U+1FFFFF)

  U5,
  U5,
  U5,
  U5, // lead byte = 1111 10xx (U+200000 - U+3FFFFFF)

  U6,
  U6, // lead byte = 1111 110x (U+4000000 - U+7FFFFFFF)

  U0,
  U0, // Non valid.
};

constexpr uint8_t CR = 0xd;
constexpr uint8_t LF = 0xa;

uint8_t GetUtf8Length(uint8_t utf8LeadByte)
{
  return UTF8_LENGTH[utf8LeadByte];
}

uint32_t Utf8ToUtf32(const uint8_t* const utf8, uint32_t length, uint32_t* utf32)
{
  uint32_t numberOfCharacters = 0u;

  const uint8_t* begin = utf8;
  const uint8_t* end   = utf8 + length;

  for(; begin < end; ++numberOfCharacters)
  {
    const uint8_t leadByte = *begin;

    switch(UTF8_LENGTH[leadByte])
    {
      case U1:
      {
        if(CR == leadByte)
        {
          // Replace CR+LF or CR by LF
          *utf32++ = LF;

          // Look ahead if the next one is a LF.
          ++begin;
          if(begin < end)
          {
            if(LF == *begin)
            {
              ++begin;
            }
          }
        }
        else
        {
          *utf32++ = leadByte;
          begin++;
        }
        break;
      }

      case U2:
      {
        uint32_t& code = *utf32++;
        code           = leadByte & 0x1fu;
        begin++;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        break;
      }

      case U3:
      {
        uint32_t& code = *utf32++;
        code           = leadByte & 0x0fu;
        begin++;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        break;
      }

      case U4:
      {
        uint32_t& code = *utf32++;
        code           = leadByte & 0x07u;
        begin++;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        break;
      }

      case U5:
      {
        uint32_t& code = *utf32++;
        code           = leadByte & 0x03u;
        begin++;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        break;
      }

      case U6:
      {
        uint32_t& code = *utf32++;
        code           = leadByte & 0x01u;
        begin++;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        code <<= 6u;
        code |= *begin++ & 0x3fu;
        break;
      }

      case U0: // Invalid case
      {
        begin++;
        *utf32++ = 0x20; // Use white space
        break;
      }
    }
  }

  return numberOfCharacters;
}

TextAbstraction::FontId SetupBitmapFont()
{
  struct GlyphDesc
  {
    GlyphDesc()
    {
    }
    GlyphDesc(const std::string& url, const std::string& utf8)
    {
      this->url = url;

      DALI_ASSERT_ALWAYS(utf8.size() <= 6u);

#if !defined(__clang__) && defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wstringop-overflow"
#endif
      std::copy(utf8.begin(), utf8.end(), this->utf8);
#if !defined(__clang__) && defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
    }
    std::string url;
    uint8_t     utf8[6];
  };
  std::vector<GlyphDesc> glyphs;

  glyphs.push_back({TEST_RESOURCE_DIR "/fonts/bitmap/u0030.png", ":"});
  glyphs.push_back({TEST_RESOURCE_DIR "/fonts/bitmap/u0031.png", "0"});
  glyphs.push_back({TEST_RESOURCE_DIR "/fonts/bitmap/u0032.png", "1"});
  glyphs.push_back({TEST_RESOURCE_DIR "/fonts/bitmap/u0033.png", "2"});
  glyphs.push_back({TEST_RESOURCE_DIR "/fonts/bitmap/u0034.png", "3"});
  glyphs.push_back({TEST_RESOURCE_DIR "/fonts/bitmap/u0035.png", "4"});
  glyphs.push_back({TEST_RESOURCE_DIR "/fonts/bitmap/u0036.png", "5"});
  glyphs.push_back({TEST_RESOURCE_DIR "/fonts/bitmap/u0037.png", "6"});
  glyphs.push_back({TEST_RESOURCE_DIR "/fonts/bitmap/u0038.png", "7"});
  glyphs.push_back({TEST_RESOURCE_DIR "/fonts/bitmap/u0039.png", "8"});
  glyphs.push_back({TEST_RESOURCE_DIR "/fonts/bitmap/u003a.png", "9"});

  TextAbstraction::BitmapFont bitmapFont;
  bitmapFont.glyphs.reserve(glyphs.size());
  bitmapFont.name               = "Digits";
  bitmapFont.underlinePosition  = 0.f;
  bitmapFont.underlineThickness = 0.f;
  bitmapFont.isColorFont        = true;

  for(const auto& glyph : glyphs)
  {
    uint32_t c = 0u;
    Utf8ToUtf32(glyph.utf8, GetUtf8Length(glyph.utf8[0u]), &c);
    TextAbstraction::BitmapGlyph bitmapGlyph(glyph.url, c, 34.f, 0.f);
    bitmapFont.glyphs.push_back(std::move(bitmapGlyph));
  }

  TextAbstraction::FontClient fontClient = TextAbstraction::FontClient::Get();
  return fontClient.GetFontId(bitmapFont);
}

} // namespace

int UtcDaliFontClientTestBitmapFont(void)
{
  TestApplication application;
  tet_infoline(" UtcDaliFontClientTestBitmapFont");

  FontClient fontClient;
  fontClient = FontClient::Get();

  auto bitmapFontId = SetupBitmapFont();

  FontDescription fontDescription;
  fontClient.GetDescription(bitmapFontId, fontDescription);
  std::ostringstream oss;
  oss << fontDescription;
  tet_printf("Found: %d: %s", bitmapFontId, oss.str().c_str());

  bool color = fontClient.IsColorGlyph(bitmapFontId, fontClient.GetGlyphIndex(bitmapFontId, '2'));
  DALI_TEST_EQUALS(color, true, TEST_LOCATION);

  DALI_TEST_EQUALS(fontClient.GetPointSize(bitmapFontId), FontClient::DEFAULT_POINT_SIZE, TEST_LOCATION);

  DALI_TEST_EQUALS(fontClient.IsCharacterSupportedByFont(bitmapFontId, '3'), true, TEST_LOCATION);
  DALI_TEST_EQUALS(fontClient.IsCharacterSupportedByFont(bitmapFontId, 'a'), false, TEST_LOCATION);

  END_TEST;
}

int UtcDaliFontClientCreateBitmapPixelData(void)
{
  TestApplication application;
  auto            fontClient       = TextAbstraction::FontClient::New(96u, 96u);
  auto            bitmapFontClient = TextAbstraction::FontClient::Get();
  const auto      fontId           = fontClient.GetFontId(std::string(TEST_RESOURCE_DIR) + "/fonts/dejavu/DejaVuSans.ttf", 18 * 64);
  const auto      bitmapId         = SetupBitmapFont();
  DALI_TEST_CHECK(fontId != 0u && bitmapId != 0u);

  struct BitmapRequest
  {
    TextAbstraction::FontClient fontClient;
    TextAbstraction::FontId     fontId;
    TextAbstraction::GlyphIndex glyphIndex;
    int                         outline;
  };
  const BitmapRequest requests[] = {
    {fontClient, fontId, fontClient.GetGlyphIndex(fontId, 'A'), 0},
    {fontClient, fontId, 0u, 0}, // A valid font's .notdef can have real pixels.
    {fontClient, fontId, fontClient.GetGlyphIndex(fontId, 'A'), 2},
    {bitmapFontClient, bitmapId, '2', 0}};

  for(auto request : requests)
  {
    for(unsigned int repeat = 0u; repeat < 3u; ++repeat)
    {
      PixelData            pixelData;
      std::vector<uint8_t> expected;
      {
        TextAbstraction::GlyphBufferData data;
        request.fontClient.CreateBitmap(request.fontId, request.glyphIndex, false, false, data, request.outline);
        DALI_TEST_CHECK(data.buffer && data.width && data.height);
        expected.resize(data.width * data.height * Pixel::GetBytesPerPixel(data.format));
        TextAbstraction::GlyphBufferData::Decompress(data, expected.data());

        pixelData = request.fontClient.CreateBitmap(request.fontId, request.glyphIndex, request.outline);
        DALI_TEST_CHECK(pixelData);
        DALI_TEST_EQUALS(pixelData.GetWidth(), data.width, TEST_LOCATION);
        DALI_TEST_EQUALS(pixelData.GetHeight(), data.height, TEST_LOCATION);
        DALI_TEST_EQUALS(pixelData.GetPixelFormat(), data.format, TEST_LOCATION);
        DALI_TEST_EQUALS(pixelData.GetStrideBytes(), 0u, TEST_LOCATION);
      }

      PixelData copy = pixelData;
      pixelData.Reset();
      PixelData retained = std::move(copy);
      DALI_TEST_CHECK(!copy && retained);
      const auto buffer = Integration::GetPixelDataBuffer(retained);
      DALI_TEST_CHECK(buffer.buffer);
      DALI_TEST_EQUALS(buffer.bufferSize, expected.size(), TEST_LOCATION);
      DALI_TEST_EQUALS(std::memcmp(buffer.buffer, expected.data(), expected.size()), 0, TEST_LOCATION);
      retained.Reset();
    }
  }

  END_TEST;
}

int UtcDaliFontClientEmptyBitmapPixelData(void)
{
  TestApplication application;
  auto            fontClient = TextAbstraction::FontClient::New(96u, 96u);
  const auto      fontId     = fontClient.GetFontId(std::string(TEST_RESOURCE_DIR) + "/fonts/dejavu/DejaVuSans.ttf", 18 * 64);
  DALI_TEST_CHECK(fontId != 0u);

  const auto space = fontClient.GetGlyphIndex(fontId, ' ');
  DALI_TEST_CHECK(space != 0u);
  TextAbstraction::GlyphInfo metrics;
  metrics.fontId = fontId;
  metrics.index  = space;
  DALI_TEST_CHECK(fontClient.GetGlyphMetrics(&metrics, 1u, TextAbstraction::GlyphType::BITMAP_GLYPH));
  DALI_TEST_CHECK(metrics.advance > 0.f); // Empty pixels do not mean missing metrics.
  for(unsigned int repeat = 0u; repeat < 3u; ++repeat)
  {
    TextAbstraction::GlyphBufferData data;
    fontClient.CreateBitmap(fontId, space, false, false, data, 0);
    DALI_TEST_CHECK(!data.buffer && (data.width == 0u || data.height == 0u));
    DALI_TEST_CHECK(!fontClient.CreateBitmap(fontId, space, 0));
    DALI_TEST_CHECK(!fontClient.CreateBitmap(0u, 0u, 0));
    DALI_TEST_CHECK(!fontClient.CreateBitmap(UINT32_MAX, space, 0));
    DALI_TEST_CHECK(!fontClient.CreateBitmap(fontId, UINT32_MAX, 0));
  }
  END_TEST;
}

int UtcDaliFontClientEmptyGlyphDecompress(void)
{
  using Buffer = TextAbstraction::GlyphBufferData;
  for(auto compression : {Buffer::CompressionType::NO_COMPRESSION, Buffer::CompressionType::BPP_4, Buffer::CompressionType::RLE_4})
  {
    Buffer data;
    data.compressionType      = compression;
    uint8_t       output[6]   = {1u, 2u, 3u, 4u, 5u, 6u};
    const uint8_t expected[6] = {1u, 2u, 3u, 4u, 5u, 6u};
    Buffer::Decompress(data, output);
    data.width  = 3u;
    data.height = 2u; // Metadata without a buffer must not fabricate pixels.
    Buffer::Decompress(data, output);
    Buffer::Decompress(data, nullptr);
    uint8_t source = 0xffu;
    data.buffer    = &source; // Borrowed, non-null buffer with no bitmap area.
    data.width     = 0u;
    Buffer::Decompress(data, output);
    data.width  = 3u;
    data.height = 0u;
    Buffer::Decompress(data, output);
    DALI_TEST_EQUALS(std::memcmp(output, expected, sizeof(output)), 0, TEST_LOCATION);
  }
  END_TEST;
}

namespace
{
TextAbstraction::FontClient NewFixtureFontClient()
{
  auto client = TextAbstraction::FontClient::New(96u, 96u);
  TextAbstraction::GetImplementation(client).CreatePlugin();
  DALI_TEST_CHECK(ConfigureFallbackFixture(GetFontCacheHandler(client)));
  return client;
}

void LimitFixtureCaches(TextAbstraction::FontClient client)
{
  // Empty, per-client caches exercise ordinary eviction independently of the
  // process environment and the first test to initialize production capacities.
  auto& handler                               = GetFontCacheHandler(client);
  handler.mFontDescriptionSizeCache           = FontCacheHandler::DescriptionCacheContainer(8u);
  handler.mFontFaceManager->mLRUFaceSizeCache = TextAbstraction::Internal::FontFaceManager::CacheContainer(8u);
}
} // namespace

int UtcDaliFontClientStableIdAfterSizePressure(void)
{
  TestApplication application;
  auto            fontClient = NewFixtureFontClient();
  LimitFixtureCaches(fontClient);
  fontClient.EnableAtlasLimitation(false);
  // Seed description lookups from this file before any Fontconfig family query.
  const auto path   = std::string(TEST_RESOURCE_DIR) + "/fonts/dejavu/DejaVuSans.ttf";
  const auto fontId = fontClient.GetFontId(path, 16 * 64);
  DALI_TEST_CHECK(fontId != 0u);
  TextAbstraction::FontDescription description;
  fontClient.GetDescription(fontId, description);
  DALI_TEST_EQUALS(description.path, path, TEST_LOCATION);
  DALI_TEST_EQUALS(fontClient.GetFontId(description, 16 * 64), fontId, TEST_LOCATION);
  const auto glyph = fontClient.GetGlyphIndex(fontId, 'A');
  DALI_TEST_CHECK(glyph != 0u);
  auto before = fontClient.CreateBitmap(fontId, glyph, 0);
  DALI_TEST_CHECK(before && before.GetWidth() != 0u);
  TextAbstraction::FontMetrics metricsBefore;
  fontClient.GetFontMetrics(fontId, metricsBefore);

  auto*      sharedFace    = hb_font_get_face(GetTestHarfBuzzFont(fontClient, fontId));
  const auto shapingBefore = ShapeFontState(GetTestHarfBuzzFont(fontClient, fontId));
  DALI_TEST_CHECK(shapingBefore.size() > 3u);
  for(unsigned int index = 0u; index < 9u; ++index)
  {
    DALI_TEST_CHECK(fontClient.GetFontId(description, static_cast<TextAbstraction::PointSize26Dot6>(4000ul + index)) != 0u);
  }

  DALI_TEST_CHECK(GetFontCacheHandler(fontClient).mFontFaceCache.count(fontId - 1u) == 0u);
  auto* restoredFont = GetTestHarfBuzzFont(fontClient, fontId);
  DALI_TEST_CHECK(hb_font_get_face(restoredFont) == sharedFace);
  DALI_TEST_CHECK(ShapeFontState(restoredFont) == shapingBefore);
  TextAbstraction::FontDescription afterDescription;
  fontClient.GetDescription(fontId, afterDescription);
  DALI_TEST_EQUALS(afterDescription.path, description.path, TEST_LOCATION);
  DALI_TEST_EQUALS(afterDescription.family, description.family, TEST_LOCATION);
  DALI_TEST_EQUALS(afterDescription.width, description.width, TEST_LOCATION);
  DALI_TEST_EQUALS(afterDescription.weight, description.weight, TEST_LOCATION);
  DALI_TEST_EQUALS(afterDescription.slant, description.slant, TEST_LOCATION);
  DALI_TEST_EQUALS(afterDescription.type, description.type, TEST_LOCATION);
  DALI_TEST_CHECK(fontClient.IsCharacterSupportedByFont(fontId, 'A'));
  DALI_TEST_EQUALS(fontClient.GetGlyphIndex(fontId, 'A'), glyph, TEST_LOCATION);
  DALI_TEST_EQUALS(fontClient.GetPointSize(fontId), 16 * 64, TEST_LOCATION);
  DALI_TEST_EQUALS(fontClient.GetFontId(description, 16 * 64), fontId, TEST_LOCATION);
  TextAbstraction::FontMetrics metricsAfter;
  fontClient.GetFontMetrics(fontId, metricsAfter);
  DALI_TEST_EQUALS(metricsAfter.ascender, metricsBefore.ascender, TEST_LOCATION);
  DALI_TEST_EQUALS(metricsAfter.descender, metricsBefore.descender, TEST_LOCATION);
  auto after = fontClient.CreateBitmap(fontId, glyph, 0);
  DALI_TEST_CHECK(after);
  const auto beforeBuffer = Integration::GetPixelDataBuffer(before);
  const auto afterBuffer  = Integration::GetPixelDataBuffer(after);
  DALI_TEST_EQUALS(beforeBuffer.bufferSize, afterBuffer.bufferSize, TEST_LOCATION);
  DALI_TEST_EQUALS(std::memcmp(beforeBuffer.buffer, afterBuffer.buffer, beforeBuffer.bufferSize), 0, TEST_LOCATION);
  END_TEST;
}

int UtcDaliFontClientDuplicateRegistrationPreservesIdentity(void)
{
  FontCacheHandler handler("C");
  // Registration owns metadata and resident entries without inspecting FT_Face.
  // Exercise that transaction directly; resource restoration has separate tests.
  const auto makeItem = [&handler](TextAbstraction::PointSize26Dot6 size)
  {
    return TextAbstraction::Internal::FontFaceCacheItem(
      nullptr, nullptr, handler.GetFontFaceManager(), handler.GetGlyphCacheManager(),
      handler.GetColorGlyphColrRasterizer(), "registration-only", size, 0u,
      TextAbstraction::FontMetrics{}, std::size_t{0u}, {}, {});
  };
  const auto id = handler.CacheFontFaceCacheItem(makeItem(16 * 64), 16 * 64);
  DALI_TEST_CHECK(id != 0u);
  const auto  count    = handler.mFontIdCache.size();
  const auto* resident = &handler.mFontFaceCache.at(id - 1u);

  // Bypass the normal reverse lookup to exercise a duplicate registration.
  // It must fail without publishing a new ID or taking ownership of the old one.
  DALI_TEST_EQUALS(handler.CacheFontFaceCacheItem(makeItem(16 * 64), 16 * 64), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(handler.mFontIdCache.size(), count, TEST_LOCATION);
  DALI_TEST_EQUALS(handler.mFontIdentityCache.size(), count, TEST_LOCATION);
  DALI_TEST_EQUALS(handler.mFontFaceCache.size(), count, TEST_LOCATION);
  DALI_TEST_EQUALS(handler.mFontCacheCount, id, TEST_LOCATION);
  DALI_TEST_EQUALS(handler.mFontIdentityCache.at(handler.mFontIdCache.at(id - 1u).key), id, TEST_LOCATION);
  DALI_TEST_CHECK(&handler.mFontFaceCache.at(id - 1u) == resident);

  handler.ClearCacheOnLocaleChanged("ja_JP");
  DALI_TEST_CHECK(handler.mFontFaceCache.empty());
  DALI_TEST_EQUALS(handler.CacheFontFaceCacheItem(makeItem(16 * 64), 16 * 64, id), id, TEST_LOCATION);
  DALI_TEST_EQUALS(handler.mFontCacheCount, id, TEST_LOCATION);
  DALI_TEST_EQUALS(handler.mFontIdentityCache.at(handler.mFontIdCache.at(id - 1u).key), id, TEST_LOCATION);
  DALI_TEST_CHECK(handler.CacheFontFaceCacheItem(makeItem(18 * 64), 18 * 64) > id);
  END_TEST;
}

int UtcDaliFontClientClearDoesNotReuseFaceOrBitmapId(void)
{
  TestApplication application;
  auto            fontClient = TextAbstraction::FontClient::New(96u, 96u);
  const auto      faceId     = fontClient.GetFontId(std::string(TEST_RESOURCE_DIR) + "/fonts/dejavu/DejaVuSans.ttf", 18 * 64);
  DALI_TEST_CHECK(faceId != 0u);
  TextAbstraction::BitmapFont bitmap;
  bitmap.name         = "stable-id-bitmap";
  bitmap.ascender     = 20.f;
  bitmap.descender    = -5.f;
  const auto bitmapId = fontClient.GetFontId(bitmap);
  DALI_TEST_CHECK(bitmapId > faceId);
  TextAbstraction::FontDescription description;
  fontClient.GetDescription(bitmapId, description);
  DALI_TEST_EQUALS(description.family, bitmap.name, TEST_LOCATION);
  TextAbstraction::FontMetrics metrics;
  fontClient.GetFontMetrics(bitmapId, metrics);
  DALI_TEST_EQUALS(metrics.ascender, 20.f, TEST_LOCATION);

  fontClient.ClearCache();
  const auto nextBitmap = fontClient.GetFontId(bitmap);
  DALI_TEST_CHECK(nextBitmap > bitmapId);
  const auto nextFace = fontClient.GetFontId(std::string(TEST_RESOURCE_DIR) + "/fonts/dejavu/DejaVuSans.ttf", 18 * 64);
  DALI_TEST_CHECK(nextFace > nextBitmap);
  DALI_TEST_EQUALS(fontClient.GetGlyphIndex(faceId, 'A'), 0u, TEST_LOCATION);
  fontClient.GetDescription(nextBitmap, description);
  DALI_TEST_EQUALS(description.family, bitmap.name, TEST_LOCATION);
  END_TEST;
}

int UtcDaliFontClientInvalidIdDoesNotSelectEmbeddedItem(void)
{
  TestApplication             application;
  auto                        fontClient = TextAbstraction::FontClient::New(96u, 96u);
  TextAbstraction::BitmapFont bitmap;
  bitmap.name      = "expired-embedded-item-id";
  const auto oldId = fontClient.GetFontId(bitmap);
  DALI_TEST_CHECK(oldId != 0u);
  fontClient.ClearCache();
  TextAbstraction::FontClient::EmbeddedItemDescription description;
  description.width  = 5u;
  description.height = 5u;
  Pixel::Format format;
  const auto    embedded = fontClient.CreateEmbeddedItem(description, format);
  DALI_TEST_CHECK(embedded != 0u);
  TextAbstraction::GlyphBufferData invalid;
  fontClient.CreateBitmap(oldId, embedded, false, false, invalid, 0);
  DALI_TEST_CHECK(invalid.buffer == nullptr);
  DALI_TEST_EQUALS(invalid.width, 0u, TEST_LOCATION);
  TextAbstraction::GlyphBufferData valid;
  fontClient.CreateBitmap(0u, embedded, false, false, valid, 0);
  DALI_TEST_CHECK(valid.buffer != nullptr);
  DALI_TEST_EQUALS(valid.width, 5u, TEST_LOCATION);
  END_TEST;
}

int UtcDaliFontClientDirectPathsKeepPhysicalDescriptions(void)
{
  TestApplication application;
  auto            fontClient = NewFixtureFontClient();
  const auto      sourcePath = std::string(TEST_RESOURCE_DIR) + "/fonts/dejavu/DejaVuSans.ttf";
  // A second spelling of the existing resource exercises distinct direct-path
  // identities without a writable temporary directory or platform-specific I/O.
  const auto copiedPath = std::string(TEST_RESOURCE_DIR) + "/fonts/dejavu/./DejaVuSans.ttf";

  const auto original = fontClient.GetFontId(sourcePath, 18 * 64);
  const auto copied   = fontClient.GetFontId(std::string(copiedPath), 18 * 64);
  DALI_TEST_CHECK(original != 0u && copied != 0u && original != copied);
  TextAbstraction::FontDescription description;
  fontClient.GetDescription(copied, description);
  DALI_TEST_EQUALS(description.path, std::string(copiedPath), TEST_LOCATION);
  DALI_TEST_EQUALS(fontClient.GetFontId(std::string(copiedPath), 18 * 64), copied, TEST_LOCATION);
  DALI_TEST_EQUALS(fontClient.GetGlyphIndex(copied, 'A'), fontClient.GetGlyphIndex(original, 'A'), TEST_LOCATION);
  // A direct file does not replace the existing family/style selection alias.
  DALI_TEST_EQUALS(fontClient.GetFontId(description, 18 * 64), original, TEST_LOCATION);
  fontClient.ClearCache();
  END_TEST;
}

int UtcDaliFontClientAtlasKeepsRequestedSizeIdentity(void)
{
  TestApplication application;
  auto            fontClient = NewFixtureFontClient();
  LimitFixtureCaches(fontClient);
  fontClient.EnableAtlasLimitation(true);
  DALI_TEST_CHECK(fontClient.SetCurrentMaximumBlockSizeFitInAtlas(Size(128u, 128u)));
  const auto path               = std::string(TEST_RESOURCE_DIR) + "/fonts/dejavu/DejaVuSans.ttf";
  const auto fontId             = fontClient.GetFontId(path, 512 * 64);
  const auto effectivePointSize = fontClient.GetPointSize(fontId);
  DALI_TEST_CHECK(effectivePointSize < 512 * 64);
  TextAbstraction::FontDescription description;
  fontClient.GetDescription(fontId, description);
  DALI_TEST_EQUALS(fontClient.GetFontId(description, 512 * 64), fontId, TEST_LOCATION);
  const auto effectiveId = fontClient.GetFontId(description, effectivePointSize);
  DALI_TEST_CHECK(effectiveId != fontId);
  DALI_TEST_EQUALS(fontClient.GetPointSize(effectiveId), effectivePointSize, TEST_LOCATION);
  const auto glyph = fontClient.GetGlyphIndex(fontId, 'A');
  for(unsigned int index = 0u; index < 9u; ++index)
  {
    DALI_TEST_CHECK(fontClient.GetFontId(description, static_cast<TextAbstraction::PointSize26Dot6>(640ul + index)) != 0u);
  }
  DALI_TEST_CHECK(GetFontCacheHandler(fontClient).mFontFaceCache.count(fontId - 1u) == 0u);
  fontClient.EnableAtlasLimitation(false);
  DALI_TEST_EQUALS(fontClient.GetGlyphIndex(fontId, 'A'), glyph, TEST_LOCATION);
  DALI_TEST_EQUALS(fontClient.GetPointSize(fontId), effectivePointSize, TEST_LOCATION);
  END_TEST;
}

int UtcDaliFontClientLocaleChangePreservesPhysicalFontIds(void)
{
  TestApplication application;
  struct RestoreLocale
  {
    std::string locale{Dali::Internal::Adaptor::Locale::GetLocale()};
    ~RestoreLocale()
    {
      TextAbstraction::SetLocale(locale);
    }
  } restoreLocale;
  TextAbstraction::SetLocale("ko_KR");
  auto fontClient = NewFixtureFontClient();
  fontClient.InitDefaultFontDescription();
  const auto path     = std::string(TEST_RESOURCE_DIR) + "/fonts/dejavu/DejaVuSans.ttf";
  const auto directId = fontClient.GetFontId(path, 18 * 64);
  const auto glyph    = fontClient.GetGlyphIndex(directId, 'A');
  DALI_TEST_CHECK(directId != 0u && glyph != 0u);
  TextAbstraction::FontDescription description;
  fontClient.GetDescription(directId, description);
  const auto explicitId = fontClient.GetFontId(description, 18 * 64, 0u, nullptr, "ko-kr");
  DALI_TEST_CHECK(explicitId != 0u);
  TextAbstraction::FontDescription explicitDescription;
  fontClient.GetDescription(explicitId, explicitDescription);
  DALI_TEST_EQUALS(fontClient.GetFontId(explicitDescription.path, 18 * 64), explicitId, TEST_LOCATION);

  // Retain values and owned pixels, never borrowed FT/HB pointers across locale clear.
  const auto                 shapingBefore = ShapeFontState(GetTestHarfBuzzFont(fontClient, directId));
  TextAbstraction::GlyphInfo metricsBefore;
  metricsBefore.fontId = directId;
  metricsBefore.index  = glyph;
  DALI_TEST_CHECK(fontClient.GetGlyphMetrics(&metricsBefore, 1u, TextAbstraction::BITMAP_GLYPH));
  auto bitmapBefore = fontClient.CreateBitmap(directId, glyph, 0);
  DALI_TEST_CHECK(bitmapBefore);
  auto&                     handler    = GetFontCacheHandler(fontClient);
  const auto                identities = handler.mFontIdCache.size();
  const auto                issued     = handler.mFontCacheCount;
  static unsigned int       faceDestroyed, hbFaceDestroyed;
  static hb_user_data_key_t faceKey;
  faceDestroyed = hbFaceDestroyed = 0u;
  auto* ftFace                    = handler.mFontFaceCache.at(directId - 1u).mFreeTypeFace;
  DALI_TEST_CHECK(!ftFace->generic.data && !ftFace->generic.finalizer);
  ftFace->generic.finalizer = [](void*)
  { ++faceDestroyed; };
  DALI_TEST_CHECK(hb_face_set_user_data(hb_font_get_face(GetTestHarfBuzzFont(fontClient, directId)),
                                        &faceKey, &hbFaceDestroyed,
                                        [](void* data)
  { ++*static_cast<unsigned int*>(data); }, false));

  TextAbstraction::SetLocale("ja_JP");
  fontClient.ClearCacheOnLocaleChanged();
  DALI_TEST_EQUALS(faceDestroyed, 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(hbFaceDestroyed, 1u, TEST_LOCATION);
  DALI_TEST_CHECK(handler.mFontFaceCache.empty());
  DALI_TEST_EQUALS(handler.mFontIdCache.size(), identities, TEST_LOCATION);
  DALI_TEST_EQUALS(handler.mFontCacheCount, issued, TEST_LOCATION);
  TextAbstraction::FontDescription metadata;
  fontClient.GetDescription(directId, metadata);
  DALI_TEST_EQUALS(metadata.path, path, TEST_LOCATION);
  DALI_TEST_EQUALS(fontClient.GetPointSize(directId), 18 * 64, TEST_LOCATION);
  DALI_TEST_CHECK(handler.mFontFaceCache.empty());
  DALI_TEST_CHECK(ShapeFontState(GetTestHarfBuzzFont(fontClient, directId)) == shapingBefore);
  TextAbstraction::GlyphInfo metricsAfter;
  metricsAfter.fontId = directId;
  metricsAfter.index  = glyph;
  DALI_TEST_CHECK(fontClient.GetGlyphMetrics(&metricsAfter, 1u, TextAbstraction::BITMAP_GLYPH));
  DALI_TEST_EQUALS(metricsAfter.width, metricsBefore.width, TEST_LOCATION);
  DALI_TEST_EQUALS(metricsAfter.height, metricsBefore.height, TEST_LOCATION);
  DALI_TEST_EQUALS(metricsAfter.advance, metricsBefore.advance, TEST_LOCATION);
  DALI_TEST_EQUALS(metricsAfter.xBearing, metricsBefore.xBearing, TEST_LOCATION);
  DALI_TEST_EQUALS(metricsAfter.yBearing, metricsBefore.yBearing, TEST_LOCATION);
  auto bitmapAfter = fontClient.CreateBitmap(directId, glyph, 0);
  DALI_TEST_CHECK(bitmapAfter);
  DALI_TEST_EQUALS(bitmapAfter.GetWidth(), bitmapBefore.GetWidth(), TEST_LOCATION);
  DALI_TEST_EQUALS(bitmapAfter.GetHeight(), bitmapBefore.GetHeight(), TEST_LOCATION);
  DALI_TEST_EQUALS(bitmapAfter.GetPixelFormat(), bitmapBefore.GetPixelFormat(), TEST_LOCATION);
  const auto beforeBuffer = Integration::GetPixelDataBuffer(bitmapBefore);
  const auto afterBuffer  = Integration::GetPixelDataBuffer(bitmapAfter);
  DALI_TEST_EQUALS(beforeBuffer.bufferSize, afterBuffer.bufferSize, TEST_LOCATION);
  DALI_TEST_EQUALS(std::memcmp(beforeBuffer.buffer, afterBuffer.buffer, beforeBuffer.bufferSize), 0, TEST_LOCATION);
  fontClient.InitDefaultFontDescription();
  DALI_TEST_EQUALS(fontClient.GetGlyphIndex(directId, 'A'), glyph, TEST_LOCATION);
  DALI_TEST_EQUALS(fontClient.GetFontId(path, 18 * 64), directId, TEST_LOCATION);
  DALI_TEST_EQUALS(fontClient.GetFontId(description, 18 * 64, 0u, nullptr, "ko-kr"), explicitId, TEST_LOCATION);
  TextAbstraction::FontDescription retained;
  fontClient.GetDescription(directId, retained);
  DALI_TEST_EQUALS(retained.path, description.path, TEST_LOCATION);

  fontClient.ClearCache();
  DALI_TEST_EQUALS(fontClient.GetGlyphIndex(directId, 'A'), 0u, TEST_LOCATION);
  const auto freshId = fontClient.GetFontId(path, 18 * 64);
  DALI_TEST_CHECK(freshId != 0u && freshId != directId);
  DALI_TEST_EQUALS(fontClient.GetGlyphIndex(freshId, 'A'), glyph, TEST_LOCATION);
  END_TEST;
}

int UtcDaliFontClientFullClearSignalIsSingletonOnly(void)
{
  TestApplication application;
  struct Observer : ConnectionTracker
  {
    unsigned int    count{0u};
    std::thread::id callbackThread;
    void            OnCleared()
    {
      ++count;
      callbackThread = std::this_thread::get_id();
    }
  } observer;
  auto client = TextAbstraction::FontClient::Get();
  auto worker = TextAbstraction::FontClient::New(96u, 96u);
  auto other  = TextAbstraction::FontClient::New(96u, 96u);
  client.FontCacheClearedSignal().Connect(&observer, &Observer::OnCleared);
  const auto path = std::string(TEST_RESOURCE_DIR) + "/fonts/dejavu/DejaVuSans.ttf";
  const auto id   = client.GetFontId(path, 18 * 64);
  DALI_TEST_CHECK(id != 0u);
  const auto otherId       = other.GetFontId(path, 18 * 64);
  bool       workerCleared = false;
  // Creation stays on the event thread; exclusive use is handed to this thread.
  std::thread workerThread([&]
  {
    const auto workerId = worker.GetFontId(path, 18 * 64);
    worker.ClearCache();
    workerCleared = workerId != 0u && worker.GetGlyphIndex(workerId, 'A') == 0u;
  });
  workerThread.join();
  DALI_TEST_CHECK(workerCleared);
  DALI_TEST_EQUALS(observer.count, 0u, TEST_LOCATION);
  DALI_TEST_CHECK(other.GetGlyphIndex(otherId, 'A') != 0u);
  client.ClearCacheOnLocaleChanged();
  client.ResetSystemDefaults();
  DALI_TEST_EQUALS(observer.count, 0u, TEST_LOCATION);
  DALI_TEST_CHECK(client.GetGlyphIndex(id, 'A') != 0u);
  client.ClearCache();
  DALI_TEST_EQUALS(observer.count, 1u, TEST_LOCATION);
  DALI_TEST_CHECK(observer.callbackThread == std::this_thread::get_id());
  DALI_TEST_EQUALS(client.GetGlyphIndex(id, 'A'), 0u, TEST_LOCATION);
  const auto fresh = client.GetFontId(path, 18 * 64);
  DALI_TEST_CHECK(fresh > id);
  client.ClearCache();
  DALI_TEST_EQUALS(observer.count, 2u, TEST_LOCATION);
  DALI_TEST_CHECK(other.GetGlyphIndex(otherId, 'A') != 0u);
  observer.DisconnectAll();
  client.ClearCache();
  DALI_TEST_EQUALS(observer.count, 2u, TEST_LOCATION);
  END_TEST;
}

int UtcDaliFontClientExplicitLocaleSnapshot(void)
{
  TestApplication application;
  struct RestoreLocale
  {
    std::string locale{Dali::Internal::Adaptor::Locale::GetLocale()};
    ~RestoreLocale()
    {
      TextAbstraction::SetLocale(locale);
    }
  } restoreLocale;
  TextAbstraction::SetLocale("ko_KR");
  auto client = TextAbstraction::FontClient::New(96u, 96u);
  // Apply a snapshot before the first plugin lookup, without reading or
  // modifying the process locale. Regional selection uses external fixtures.
  client.ClearCacheOnLocaleChanged("ja_JP");
  DALI_TEST_CHECK(!TextAbstraction::GetImplementation(client).mPlugin);
  TextAbstraction::GetImplementation(client).CreatePlugin();
  DALI_TEST_EQUALS(GetFontCacheHandler(client).mSystemLocale, std::string("ja_JP"), TEST_LOCATION);
  DALI_TEST_EQUALS(TextAbstraction::GetLocaleFull(), std::string("ko_KR"), TEST_LOCATION);

  const auto path  = std::string(TEST_RESOURCE_DIR) + "/fonts/dejavu/DejaVuSans.ttf";
  const auto id    = client.GetFontId(path, 18 * 64);
  const auto glyph = client.GetGlyphIndex(id, 'A');
  DALI_TEST_CHECK(id != 0u && glyph != 0u);
  client.ClearCacheOnLocaleChanged("zh_TW");
  DALI_TEST_EQUALS(GetFontCacheHandler(client).mSystemLocale, std::string("zh_TW"), TEST_LOCATION);
  DALI_TEST_EQUALS(client.GetGlyphIndex(id, 'A'), glyph, TEST_LOCATION);
  DALI_TEST_EQUALS(client.GetFontId(path, 18 * 64), id, TEST_LOCATION);
  DALI_TEST_EQUALS(TextAbstraction::GetLocaleFull(), std::string("ko_KR"), TEST_LOCATION);
  END_TEST;
}

int UtcDaliFontClientCustomDirectoryPreservesPlatformDefault(void)
{
  TestApplication application;
  using namespace TextAbstraction;
  auto            client = NewFixtureFontClient();
  auto&           cache  = GetFontCacheHandler(client);
  FontDescription original;
  client.GetDefaultPlatformFontDescription(original);
  DALI_TEST_CHECK(!original.path.empty());
  FontList fonts;
  client.GetDefaultFonts(fonts);
  DALI_TEST_CHECK(cache.mDefaultFontsCached);

  DALI_TEST_CHECK(client.AddCustomFontDirectory(TEST_RESOURCE_DIR "/fonts/dejavu"));
  // The fixture may win a fresh match too. Check that the default survived registration.
  DALI_TEST_CHECK(cache.mDefaultFontDescriptionCached);
  DALI_TEST_CHECK(!cache.mDefaultFontsCached);
  FontDescription current;
  client.GetDefaultPlatformFontDescription(current);
  DALI_TEST_EQUALS(current.path, original.path, TEST_LOCATION);
  DALI_TEST_EQUALS(current.family, original.family, TEST_LOCATION);

  client.ClearCacheOnLocaleChanged("ja_JP");
  DALI_TEST_CHECK(!cache.mDefaultFontDescriptionCached);
  client.InitDefaultFontDescription();
  DALI_TEST_CHECK(cache.mDefaultFontDescriptionCached);
  client.ResetSystemDefaults();
  DALI_TEST_CHECK(!cache.mDefaultFontDescriptionCached);
  END_TEST;
}

int UtcDaliFontClientFallbackQueriesSurviveInvalidation(void)
{
  TestApplication application;
  using namespace TextAbstraction;
  auto            client = NewFixtureFontClient();
  FontDescription request;
  request.family        = "DejaVu Sans";
  const auto explicitId = client.FindFallbackFont('A', request, 18 * 64, false, "en-us");
  DALI_TEST_CHECK(explicitId != 0u);
  const auto glyph = client.GetGlyphIndex(explicitId, 'A');
  DALI_TEST_CHECK(glyph != 0u);
  FontDescription expected;
  client.GetDescription(explicitId, expected);
  DALI_TEST_EQUALS(expected.type, FontDescription::FACE_FONT, TEST_LOCATION);

  // Interleave system and explicit queries to exercise query growth and erase.
  // Repeated configuration updates also release and reuse candidate storage.
  for(unsigned int cycle = 0u; cycle < 3u; ++cycle)
  {
    for(unsigned int index = 0u; index < 40u; ++index)
    {
      FontDescription query;
      query.family = "fallback-utc-missing-" + std::to_string(index);
      query.weight = index % 2u ? FontWeight::NORMAL : FontWeight::BOLD;
      DALI_TEST_CHECK(client.FindFallbackFont('A', query, 18 * 64, false,
                                              index % 2u ? "en-us" : "") != 0u);
    }
    DALI_TEST_CHECK(client.FindDefaultFont('A', 18 * 64, false) != 0u);
    client.ClearCacheOnLocaleChanged(cycle % 2u ? "ko_KR" : "ja_JP");
    DALI_TEST_EQUALS(client.FindFallbackFont('A', request, 18 * 64, false, "en-us"), explicitId, TEST_LOCATION);
    DALI_TEST_EQUALS(client.GetGlyphIndex(explicitId, 'A'), glyph, TEST_LOCATION);
    client.ResetSystemDefaults();
    DALI_TEST_CHECK(GetFontCacheHandler(client).mFontConfigReloadNeeded);
    DALI_TEST_CHECK(ConfigureFallbackFixture(GetFontCacheHandler(client)));
    DALI_TEST_EQUALS(client.FindFallbackFont('A', request, 18 * 64, false, "en-us"), explicitId, TEST_LOCATION);
  }

  client.ClearCache();
  DALI_TEST_CHECK(ConfigureFallbackFixture(GetFontCacheHandler(client)));
  DALI_TEST_EQUALS(client.GetGlyphIndex(explicitId, 'A'), 0u, TEST_LOCATION);
  const auto rebuiltId = client.FindFallbackFont('A', request, 18 * 64, false, "en-us");
  DALI_TEST_CHECK(rebuiltId != 0u && rebuiltId != explicitId);
  FontDescription rebuilt;
  client.GetDescription(rebuiltId, rebuilt);
  DALI_TEST_EQUALS(rebuilt.type, FontDescription::FACE_FONT, TEST_LOCATION);
  DALI_TEST_EQUALS(rebuilt.path, expected.path, TEST_LOCATION);
  DALI_TEST_EQUALS(client.GetGlyphIndex(rebuiltId, 'A'), glyph, TEST_LOCATION);
  END_TEST;
}

int UtcDaliFontClientLanguageDefaultAndEllipsisP(void)
{
  TestApplication application;
  auto            client = NewFixtureFontClient();
  const auto      path   = std::string(TEST_RESOURCE_DIR) + "/fonts/dejavu/DejaVuSans.ttf";
  const auto      size   = 18u * 64u;
  for(const char* language : {"", "en-us", "en-us", ""})
  {
    TextAbstraction::FontDescription description;
    client.GetDefaultPlatformFontDescription(description, language);
    DALI_TEST_EQUALS(description.path, path, TEST_LOCATION);
    const auto id = client.FindDefaultFont('A', size, false, language);
    DALI_TEST_CHECK(id != 0u);
    DALI_TEST_CHECK(client.GetGlyphIndex(id, 'A') != 0u);
    // Copy the borrowed glyph before any operation that can mutate its cache.
    const auto ellipsis = client.GetEllipsisGlyph(size, language);
    DALI_TEST_EQUALS(ellipsis.fontId, id, TEST_LOCATION);
    DALI_TEST_EQUALS(ellipsis.index, client.GetGlyphIndex(id, 0x2026u), TEST_LOCATION);
    DALI_TEST_CHECK(ellipsis.index != 0u);
  }
  DALI_TEST_EQUALS(GetFontCacheHandler(client).mEllipsisCache.size(), 2u, TEST_LOCATION);
  const auto explicitGlyph = client.GetEllipsisGlyph(size, "en-us");
  client.ClearCacheOnLocaleChanged("ja_JP");
  DALI_TEST_EQUALS(GetFontCacheHandler(client).mEllipsisCache.size(), 1u, TEST_LOCATION);
  const auto restored = client.GetEllipsisGlyph(size, "en-us");
  DALI_TEST_EQUALS(restored.fontId, explicitGlyph.fontId, TEST_LOCATION);
  DALI_TEST_EQUALS(restored.index, explicitGlyph.index, TEST_LOCATION);
  DALI_TEST_CHECK(client.GetEllipsisGlyph(size).index != 0u);
  END_TEST;
}

int UtcDaliFontClientDefaultFontsIndependentRepeatedOutput(void)
{
  TestApplication application;
  using namespace TextAbstraction;
  auto     client = NewFixtureFontClient();
  FontList expected;
  client.GetDefaultFonts(expected);
  DALI_TEST_CHECK(!expected.empty());
  if(expected.empty())
  {
    END_TEST;
  }
  FontList output;
  output.reserve(expected.size() + 8u);
  for(unsigned int cycle = 0u; cycle < 3u; ++cycle)
  {
    client.GetDefaultFonts(output);
    DALI_TEST_EQUALS(output.size(), expected.size(), TEST_LOCATION);
    if(output.size() != expected.size())
    {
      END_TEST;
    }
    for(size_t index = 0u; index < output.size(); ++index)
    {
      DALI_TEST_EQUALS(output[index].path, expected[index].path, TEST_LOCATION);
      DALI_TEST_EQUALS(output[index].family, expected[index].family, TEST_LOCATION);
      DALI_TEST_EQUALS(output[index].width, expected[index].width, TEST_LOCATION);
      DALI_TEST_EQUALS(output[index].weight, expected[index].weight, TEST_LOCATION);
      DALI_TEST_EQUALS(output[index].slant, expected[index].slant, TEST_LOCATION);
      DALI_TEST_EQUALS(output[index].type, expected[index].type, TEST_LOCATION);
    }
    output.front().path = "caller-owned-change";
    output.front().family.clear();
    output.emplace_back();
  }
  client.ClearCache();
  DALI_TEST_CHECK(ConfigureFallbackFixture(GetFontCacheHandler(client)));
  DALI_TEST_CHECK(!expected.front().path.empty());
  client.GetDefaultFonts(output);
  DALI_TEST_EQUALS(output.size(), expected.size(), TEST_LOCATION);
  if(!output.empty())
  {
    DALI_TEST_EQUALS(output.front().path, expected.front().path, TEST_LOCATION);
  }
  END_TEST;
}

int UtcDaliFontClientFaceIndexCacheIsolation(void)
{
  TestApplication application;
  using namespace TextAbstraction;
  for(bool zeroFirst : {false, true})
  {
    auto            client = NewFixtureFontClient();
    FontDescription query;
    query.family       = "DejaVu Sans";
    const auto first   = client.GetFontId(query, 12 * 64, zeroFirst ? 0u : 1u);
    const auto second  = client.GetFontId(query, 12 * 64, zeroFirst ? 1u : 0u);
    const auto zero    = zeroFirst ? first : second;
    const auto nonzero = zeroFirst ? second : first;
    DALI_TEST_CHECK(zero && nonzero && zero != nonzero);
    FontDescription resolved;
    client.GetDescription(zero, resolved);
    // Check requested identities without extending legacy nonzero face loading.
    for(unsigned int repeat = 0u; repeat < 3u; ++repeat)
    {
      DALI_TEST_EQUALS(client.GetFontId(query, 12 * 64, 1u), nonzero, TEST_LOCATION);
      DALI_TEST_EQUALS(client.GetFontId(query, 12 * 64, 0u, nullptr, "en"), zero, TEST_LOCATION);
      DALI_TEST_EQUALS(client.GetFontId(resolved.path, 12 * 64, 0u), zero, TEST_LOCATION);
      DALI_TEST_EQUALS(client.GetFontId(resolved.path, 12 * 64, 1u), nonzero, TEST_LOCATION);
      DALI_TEST_EQUALS(client.GetFontId(query, 12 * 64, 1u, nullptr, "en"), 0u, TEST_LOCATION);
    }
  }
  END_TEST;
}

namespace
{
// Fail one real FreeType allocation, without replacing successful size/glyph APIs.
struct SizeActivationFixture
{
  bool                                                          failNext = false;
  FT_MemoryRec_                                                 memory{};
  FT_Library                                                    library = nullptr;
  FT_Face                                                       face    = nullptr;
  TextAbstraction::Internal::FontFaceManager                    manager{8u};
  TextAbstraction::Internal::GlyphCacheManager                  cache{128u};
  std::unique_ptr<TextAbstraction::Internal::FontFaceCacheItem> item;

  SizeActivationFixture()
  {
    memory.user  = &failNext;
    memory.alloc = [](FT_Memory m, long size) -> void*
    {
      if(std::exchange(*static_cast<bool*>(m->user), false)) return nullptr;
      return malloc(size);
    };
    memory.free = [](FT_Memory, void* block)
    { free(block); };
    memory.realloc = [](FT_Memory m, long, long size, void* block) -> void*
    {
      if(std::exchange(*static_cast<bool*>(m->user), false)) return nullptr;
      return realloc(block, size);
    };
    if(FT_New_Library(&memory, &library)) return;
    FT_Add_Default_Modules(library);
    if(FT_New_Face(library, TEST_RESOURCE_DIR "/fonts/dejavu/DejaVuSans.ttf", 0, &face)) return;
    manager.SetDpi(96u, 96u);
    TextAbstraction::FontMetrics metrics{};
    item.reset(new TextAbstraction::Internal::FontFaceCacheItem(library, face, &manager, &cache, nullptr,
                                                                "", 36u * 64u, 0u, metrics, 0u, {}, {}));
  }

  ~SizeActivationFixture()
  {
    item.reset();
    cache.ClearCache();
    manager.ClearCache();
    if(face) FT_Done_Face(face);
    if(library) FT_Done_Library(library);
  }

  bool FailAfterActivatingSmallSize()
  {
    if(manager.ActivateFace(face, 12u * 64u, 0u, {}) != FT_Err_Ok) return false;
    failNext = true;
    return true;
  }
};

std::vector<uint8_t> UnpackGlyph(const TextAbstraction::GlyphBufferData& data)
{
  std::vector<uint8_t> pixels(data.width * data.height * Pixel::GetBytesPerPixel(data.format));
  if(data.buffer && !pixels.empty()) TextAbstraction::GlyphBufferData::Decompress(data, pixels.data());
  return pixels;
}
} // namespace

int UtcDaliFontClientSizeActivationBitmapRecovery(void)
{
  TestApplication       application;
  SizeActivationFixture fixture, reference;
  DALI_TEST_CHECK(fixture.item && reference.item);
  const auto glyph = FT_Get_Char_Index(fixture.face, 'W');
  DALI_TEST_CHECK(glyph != 0u);
  TextAbstraction::GlyphBufferData expected;
  reference.item->CreateBitmap(glyph, expected, 0, false, false);
  DALI_TEST_CHECK(expected.buffer);
  DALI_TEST_CHECK(fixture.FailAfterActivatingSmallSize());
  TextAbstraction::GlyphBufferData failed;
  fixture.item->CreateBitmap(glyph, failed, 0, false, false);
  DALI_TEST_CHECK(!fixture.failNext);
  DALI_TEST_CHECK(!failed.buffer);
  DALI_TEST_EQUALS(failed.width, 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(failed.height, 0u, TEST_LOCATION);

  // No cache clear: the same item and glyph must recover to the fresh 36pt result.
  TextAbstraction::GlyphBufferData recovered;
  fixture.item->CreateBitmap(glyph, recovered, 0, false, false);
  DALI_TEST_CHECK(recovered.buffer);
  DALI_TEST_EQUALS(recovered.width, expected.width, TEST_LOCATION);
  DALI_TEST_EQUALS(recovered.height, expected.height, TEST_LOCATION);
  DALI_TEST_CHECK(UnpackGlyph(recovered) == UnpackGlyph(expected));

  // Evict just the FT_Size using its ordinary capacity, retaining the correct glyph.
  for(unsigned size = 4000u; size < 4009u; ++size)
  {
    DALI_TEST_EQUALS(fixture.manager.ActivateFace(fixture.face, size, 0u, {}), 0, TEST_LOCATION);
  }
  DALI_TEST_CHECK(fixture.FailAfterActivatingSmallSize());
  TextAbstraction::GlyphBufferData hit;
  fixture.item->CreateBitmap(glyph, hit, 0, false, false);
  DALI_TEST_CHECK(!fixture.failNext);
  DALI_TEST_CHECK(hit.buffer);
  DALI_TEST_CHECK(UnpackGlyph(hit) == UnpackGlyph(expected));
  END_TEST;
}

int UtcDaliFontClientSizeActivationMetricsAndShaping(void)
{
  TestApplication       application;
  SizeActivationFixture fixture, reference;
  DALI_TEST_CHECK(fixture.item && reference.item);
  TextAbstraction::GlyphInfo glyph{};
  glyph.index = FT_Get_Char_Index(fixture.face, 'W');
  DALI_TEST_CHECK(glyph.index != 0u);
  DALI_TEST_CHECK(fixture.FailAfterActivatingSmallSize());
  DALI_TEST_CHECK(!fixture.item->GetGlyphMetrics(glyph, 96u, true));
  DALI_TEST_CHECK(!fixture.failNext);
  DALI_TEST_EQUALS(glyph.width, 0.0f, TEST_LOCATION);
  DALI_TEST_CHECK(fixture.FailAfterActivatingSmallSize());
  DALI_TEST_CHECK(fixture.item->GetHarfBuzzFont(96u, 96u) == nullptr);
  DALI_TEST_CHECK(!fixture.failNext);
  DALI_TEST_CHECK(fixture.item->GetGlyphMetrics(glyph, 96u, true));
  TextAbstraction::GlyphInfo expected{};
  expected.index = glyph.index;
  DALI_TEST_CHECK(reference.item->GetGlyphMetrics(expected, 96u, true));
  DALI_TEST_EQUALS(glyph.width, expected.width, TEST_LOCATION);
  DALI_TEST_EQUALS(glyph.height, expected.height, TEST_LOCATION);
  DALI_TEST_EQUALS(glyph.advance, expected.advance, TEST_LOCATION);
  DALI_TEST_CHECK(fixture.item->GetHarfBuzzFont(96u, 96u) != nullptr);
  END_TEST;
}

int UtcDaliFontClientHarfBuzzSharingCreationOrder(void)
{
  TestApplication   application;
  const std::string path   = TEST_RESOURCE_DIR "/fonts/dejavu/DejaVuSans.ttf";
  auto              client = TextAbstraction::FontClient::New(96u, 144u);
  client.EnableAtlasLimitation(false);
  const auto small = client.GetFontId(path, 12u * 64u);
  const auto large = client.GetFontId(path, 24u * 64u);
  DALI_TEST_CHECK(small && large && small != large);
  auto& handler = GetFontCacheHandler(client);
  DALI_TEST_CHECK(!handler.mFontFaceCache.at(small - 1u).mHarfBuzzProxyFont);
  auto* largeFont = GetTestHarfBuzzFont(client, large);
  auto* smallFont = GetTestHarfBuzzFont(client, small);
  DALI_TEST_CHECK(largeFont && smallFont && largeFont != smallFont);
  DALI_TEST_CHECK(hb_font_get_face(largeFont) == hb_font_get_face(smallFont));
  const auto& item = handler.mFontFaceCache.at(small - 1u);
  const auto  face = item.mFreeTypeFace;
  int         x, y;
  hb_font_get_scale(smallFont, &x, &y);
  DALI_TEST_EQUALS(x, int((uint64_t(face->size->metrics.x_scale) * face->units_per_EM + 32768u) >> 16u), TEST_LOCATION);
  DALI_TEST_EQUALS(y, int((uint64_t(face->size->metrics.y_scale) * face->units_per_EM + 32768u) >> 16u), TEST_LOCATION);
  const auto expected = ShapeFontState(smallFont);
  DALI_TEST_CHECK(expected.size() > 3u);
  auto reference = TextAbstraction::FontClient::New(96u, 144u);
  reference.EnableAtlasLimitation(false);
  const auto referenceId   = reference.GetFontId(path, 12u * 64u);
  auto*      referenceFont = GetTestHarfBuzzFont(reference, referenceId);
  DALI_TEST_CHECK(hb_font_get_face(referenceFont) != hb_font_get_face(smallFont));
  DALI_TEST_CHECK(ShapeFontState(referenceFont) == expected);
  for(unsigned int repeat = 0u; repeat < 3u; ++repeat)
  {
    GetTestHarfBuzzFont(client, large);
    DALI_TEST_CHECK(ShapeFontState(GetTestHarfBuzzFont(client, small)) == expected);
  }
  END_TEST;
}

int UtcDaliFontClientHarfBuzzManagerFirstClear(void)
{
  TestApplication    application;
  unsigned int       destroyed = 0u;
  hb_user_data_key_t key{};
  auto               client = TextAbstraction::FontClient::New(96u, 96u);
  const auto         id     = client.GetFontId(TEST_RESOURCE_DIR "/fonts/dejavu/DejaVuSans.ttf", 12u * 64u);
  auto*              face   = hb_font_get_face(GetTestHarfBuzzFont(client, id));
  DALI_TEST_CHECK(hb_face_set_user_data(face, &key, &destroyed,
                                        [](void* value)
  { ++*static_cast<unsigned int*>(value); }, false));
  auto& handler = GetFontCacheHandler(client);
  handler.mFontFaceCache.at(id - 1u).mHarfBuzzProxyFont.reset();
  DALI_TEST_EQUALS(destroyed, 0u, TEST_LOCATION); // The manager retains the last face reference.
  DALI_TEST_CHECK(hb_font_get_face(GetTestHarfBuzzFont(client, id)) == face);
  handler.mGlyphCacheManager->ClearCache();
  handler.mColorGlyphColrRasterizer->ClearCache();
  handler.mFontFaceManager->ClearCache();
  DALI_TEST_EQUALS(destroyed, 0u, TEST_LOCATION); // The live font now retains the face.
  handler.mFontFaceCache.clear();
  DALI_TEST_EQUALS(destroyed, 1u, TEST_LOCATION);
  client.ClearCache(); // Also discard identities before reusing the client.
  const auto next = client.GetFontId(TEST_RESOURCE_DIR "/fonts/dejavu/DejaVuSans.ttf", 12u * 64u);
  DALI_TEST_CHECK(next != 0u && next != id);
  face = hb_font_get_face(GetTestHarfBuzzFont(client, next));
  DALI_TEST_CHECK(hb_face_get_user_data(face, &key) == nullptr);
  DALI_TEST_CHECK(hb_face_set_user_data(face, &key, &destroyed,
                                        [](void* value)
  { ++*static_cast<unsigned int*>(value); }, false));
  client.Reset();
  DALI_TEST_EQUALS(destroyed, 2u, TEST_LOCATION);
  END_TEST;
}

int UtcDaliFontClientFallbackCapacityKeepsNewestAndReferences(void)
{
  TestApplication  application;
  FontCacheHandler handler("en_US");
  DALI_TEST_CHECK(ConfigureFallbackFixture(handler));
  TextAbstraction::FontDescription request;
  request.family                                           = "DejaVu Sans";
  const TextAbstraction::Internal::FallbackFontList* fonts = nullptr;
  handler.CacheFallbackFontList(request, fonts, "en");
  DALI_TEST_CHECK(fonts && !fonts->empty());
  const auto expected = *fonts;
  // One installed fixture keeps the ordered-byte limit below its watermark.
  for(unsigned int index = 1u; index < 256u; ++index)
  {
    const auto language = "en-x-" + std::to_string(index);
    handler.CacheFallbackFontList(request, fonts, language);
    DALI_TEST_CHECK(fonts && *fonts == expected);
    DALI_TEST_CHECK(HasValidFallbackReferences(handler));
  }
  DALI_TEST_EQUALS(handler.mFallbackCache.size(), size_t(192u), TEST_LOCATION);
  DALI_TEST_CHECK(!handler.FindFallbackFontList(request, fonts, "en"));
  DALI_TEST_CHECK(handler.FindFallbackFontList(request, fonts, "en-x-255"));
  DALI_TEST_CHECK(fonts && *fonts == expected);
  handler.CacheFallbackFontList(request, fonts, "en");
  DALI_TEST_CHECK(fonts && *fonts == expected); // Requery reproduces candidate order.
  DALI_TEST_CHECK(HasValidFallbackReferences(handler));

  // Exercise the independent backing-capacity trigger with a small live list.
  handler.mFallbackCache.front().fallbackFonts.reserve(32769u);
  handler.CacheFallbackFontList(request, fonts, "ja");
  DALI_TEST_CHECK(fonts && *fonts == expected);
  DALI_TEST_EQUALS(handler.mFallbackCache.back().query.language, std::string("ja"), TEST_LOCATION);
  size_t bytes = 0u;
  for(const auto& entry : handler.mFallbackCache) bytes += entry.fallbackFonts.capacity() * sizeof(TextAbstraction::Internal::FallbackCandidateId);
  DALI_TEST_CHECK(bytes <= 98304u);
  DALI_TEST_CHECK(HasValidFallbackReferences(handler));
  END_TEST;
}

int UtcDaliFontClientEmptyFallbackBackingPreservesExplicit(void)
{
  TestApplication  application;
  FontCacheHandler handler("en_US");
  DALI_TEST_CHECK(ConfigureFallbackFixture(handler));
  handler.InitDefaultFonts();
  TextAbstraction::FontDescription request;
  request.family                                           = "DejaVu Sans";
  const TextAbstraction::Internal::FallbackFontList* fonts = nullptr;
  handler.CacheFallbackFontList(request, fonts, {});
  handler.CacheFallbackFontList(request, fonts, "ja");
  DALI_TEST_CHECK(fonts && !fonts->empty());
  const auto expected = *fonts;
  handler.ClearSelectionCache(true);
  DALI_TEST_CHECK(handler.FindFallbackFontList(request, fonts, "ja"));
  DALI_TEST_CHECK(fonts && *fonts == expected);
  DALI_TEST_CHECK(handler.mFallbackCandidates.capacity() != 0u);
  DALI_TEST_CHECK(HasValidFallbackReferences(handler));
  handler.ClearSelectionCache(false);
  DALI_TEST_EQUALS(handler.mLiveFallbackCandidates, 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(handler.mFreeFallbackCandidate, 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(handler.mFallbackCandidates.capacity(), size_t(0u), TEST_LOCATION);
  DALI_TEST_EQUALS(handler.mFallbackCandidateBuckets.capacity(), size_t(0u), TEST_LOCATION);
  DALI_TEST_EQUALS(handler.mFallbackCache.capacity(), size_t(0u), TEST_LOCATION);
  handler.CacheFallbackFontList(request, fonts, {});
  DALI_TEST_CHECK(fonts && !fonts->empty());
  DALI_TEST_CHECK(HasValidFallbackReferences(handler));
  handler.ClearSelectionCache(false);
  DALI_TEST_EQUALS(handler.mFallbackCache.capacity(), size_t(0u), TEST_LOCATION);
  END_TEST;
}
