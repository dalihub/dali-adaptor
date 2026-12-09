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

// CLASS HEADER
#include <dali/internal/system/common/locale-utils.h>

// EXTERNAL INCLUDES
#include <algorithm>
#include <cstring>
#include <harfbuzz/hb.h>
#include <iterator>
#include <string_view>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
namespace Locale
{
namespace
{
// Sorted default-RTL languages and direction-relevant aliases from CLDR 48
// likelySubtags, scriptMetadata and supplementalMetadata. Keep legacy "ck";
// preserve the existing LTR policy for ks/sd and their aliases kas/snd.
// This is a fixed direction set, not runtime likely-script inference.
constexpr char RTL_LANGUAGES[][4] = {
  "aao", "abh", "abv", "acm", "acq", "acw", "acx", "adf", "ae", "aeb",
  "aec", "aee", "aeq", "afb", "aib", "aii", "aij", "aiq", "ajp", "ajt",
  "aju", "amw", "apc", "apd", "ar", "ara", "arb", "arc", "arq", "ars",
  "ary", "arz", "ask", "atn", "auj", "auz", "avd", "ave", "avl", "ayh",
  "ayl", "ayn", "ayp", "azb", "bal", "bcc", "bdz", "bej", "bft", "bgn",
  "bgp", "bhe", "bhm", "bhn", "bjf", "bjm", "bqi", "brh", "brk", "bsh",
  "bsk", "chg", "cja", "ck", "ckb", "cld", "clh", "czk", "dcc", "def",
  "deh", "dgl", "div", "dmk", "dml", "drw", "dv", "ecy", "esh", "fa",
  "fas", "fay", "faz", "fia", "fub", "gbz", "ggg", "gha", "ghr", "gig",
  "gjk", "gju", "glh", "glk", "grr", "gwc", "gwf", "gwt", "gzi", "hac",
  "haz", "hbo", "he", "heb", "hkh", "hnd", "hno", "hoh", "hrt", "hrz",
  "hss", "huy", "isk", "itk", "iw", "jad", "jat", "jbe", "jbn", "jdg",
  "ji", "jnd", "jog", "jpa", "jpr", "jrb", "jye", "kbu", "kby", "kcy",
  "kfm", "khw", "klj", "kmz", "kqd", "ktl", "kvx", "kxp", "kzh", "lad",
  "lah", "lhs", "lki", "lrc", "lrk", "lrl", "lsa", "lsd", "lss", "luv",
  "luz", "mby", "mde", "mey", "mfa", "mfi", "mhj", "mid", "mki", "mnj",
  "mve", "mvy", "myz", "mzb", "mzn", "nli", "nlm", "nqo", "ntz", "nyq",
  "oar", "obm", "odk", "oru", "ota", "otk", "oui", "pal", "pbt", "pbu",
  "per", "pes", "pgd", "phl", "phn", "phr", "phv", "plk", "pmu", "pnb",
  "prc", "prd", "prs", "prx", "ps", "psh", "psi", "pst", "pus", "qxq",
  "rdb", "rhg", "rmt", "sam", "sbn", "scl", "sdb", "sdf", "sdg", "sdh",
  "sds", "sgl", "sgr", "sgy", "shd", "shm", "shu", "shv", "siy", "siz",
  "skr", "smp", "smy", "sog", "sqo", "sqt", "srh", "srz", "ssh", "sts",
  "swb", "syc", "syn", "syr", "tjo", "tks", "tmr", "tnf", "tov", "tra",
  "trg", "trm", "trw", "ug", "uig", "ur", "urd", "ush", "uzs", "vaf",
  "vgr", "vmh", "wbk", "wlo", "wne", "wni", "wsv", "xco", "xhe", "xka",
  "xkc", "xkj", "xkp", "xld", "xly", "xmn", "xmr", "xna", "xpr", "xsa",
  "xsd", "xvi", "ydd", "ydg", "yhd", "yi", "yid", "yih", "yud", "zba",
  "zdj", "zrp", "zum",
};

bool IsAlpha(std::string_view value)
{
  return std::all_of(value.begin(), value.end(), [](char c)
  {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  });
}

char ToLower(char c)
{
  return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

std::string_view ReadSubtag(std::string_view tag, size_t& end, size_t maximumLength)
{
  const auto start = end;
  while(end < tag.size() && end - start <= maximumLength)
  {
    const char c = tag[end];
    if(c == '-' || c == '_' || c == '.' || c == '@')
    {
      break;
    }
    ++end;
  }
  return tag.substr(start, end - start);
}
} // unnamed namespace

Locale::Direction GetDirection(const std::string& locale)
{
  const std::string_view tag(locale);
  // Only inspect the primary language and optional extlangs/script/region.
  // Bound each scan; neither opaque suffixes nor extension tails need parsing.
  size_t     end     = 0u;
  const auto primary = ReadSubtag(tag, end, 8u);
  const auto length  = primary.size();
  if(length < 2u || length > 8u || !IsAlpha(primary))
  {
    return Locale::LEFT_TO_RIGHT;
  }
  char code[9]{};
  std::transform(tag.begin(), tag.begin() + length, code, ToLower);
  const std::string_view language(code, length);
  for(unsigned int extlangs = 0u; end < tag.size() && (tag[end] == '-' || tag[end] == '_'); ++extlangs)
  {
    ++end;
    const auto part = ReadSubtag(tag, end, 4u);
    if(part.size() == 4u && IsAlpha(part))
    {
      return hb_script_get_horizontal_direction(hb_script_from_string(part.data(), 4)) == HB_DIRECTION_RTL
               ? Locale::RIGHT_TO_LEFT : Locale::LEFT_TO_RIGHT;
    }
    // Keep regional LTR exceptions unless an explicit script takes precedence.
    if(part.size() == 2u && IsAlpha(part))
    {
      const char region[] = {ToLower(part[0]), ToLower(part[1])};
      const std::string_view regionCode(region, 2u);
      if(((language == "ug" || language == "uig") && (regionCode == "kz" || regionCode == "mn")) ||
         (language == "mey" && regionCode == "sn"))
      {
        return Locale::LEFT_TO_RIGHT;
      }
    }
    // Stop before a region, variant, extension or private-use subtag.
    if(length > 3u || extlangs == 3u || part.size() != 3u || !IsAlpha(part))
    {
      break;
    }
  }
  return std::binary_search(std::begin(RTL_LANGUAGES), std::end(RTL_LANGUAGES), code,
                            [](const char* lhs, const char* rhs) { return std::strcmp(lhs, rhs) < 0; })
           ? Locale::RIGHT_TO_LEFT : Locale::LEFT_TO_RIGHT;
}

} // namespace Locale
} // namespace Adaptor
} // namespace Internal
} // namespace DALI_NAMESPACE
