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
#include <dali/internal/system/common/locale-context.h>
#include <dali/internal/system/common/locale-utils.h>
#include <dali/public-api/adaptor-framework/locale/locale-utils.h>

#include <clocale>
#include <string>

namespace
{
#if defined(__cpp_char8_t) && (__cpp_char8_t >= 201811L)
inline const char* u8s(const char8_t* text)
{
  return reinterpret_cast<const char*>(text);
}
#else
inline const char* u8s(const char* text)
{
  return text;
}
#endif

struct LocaleRestore
{
  LocaleRestore()
  : localeName(Dali::Internal::Adaptor::Locale::GetLocale())
  {
  }

  ~LocaleRestore()
  {
    Dali::TextAbstraction::SetLocale(localeName);
  }

  std::string localeName;
};
} // unnamed namespace

int UtcDaliLocaleLegacyParsing(void)
{
  LocaleRestore restore;
  struct Case
  {
    const char* input;
    const char* languageCode;
    const char* localeName;
  };
  const Case cases[] = {
    {"ko_KR.UTF-8", "ko", "ko_KR"},
    {"ko_KR.utf8", "ko", "ko_KR"},
    {"ko_KR.UTF8", "ko", "ko_KR"},
    {"ko_KR", "ko", "ko_KR"},
    {"ko-kr", "ko-kr", "ko-kr"},
    {"ko-KR.utf8", "ko-KR.utf8", "ko-KR"},
    {"ja_JP.UTF-8", "ja", "ja_JP"},
    {"zh_CN.UTF-8", "zh", "zh_CN"},
    {"zh_TW.UTF-8", "zh", "zh_TW"},
    {"zh_HK.UTF-8", "zh", "zh_HK"},
    {"en_US", "en", "en_US"},
    {"en_US.UTF8", "en", "en_US"},
    {"en.UTF8", "en.UTF8", "en"},
    {"az-Arab", "az-Arab", "az-Arab"},
    {"az_Arab_IR", "az", "az_Arab_IR"},
    {"az-Arab-IR", "az-Arab-IR", "az-Arab-IR"},
    {"AR_sa.UTF8", "AR", "AR_sa"},
    {"en.UTF-8", "en.UTF-8", "en"},
    {"sr_RS@latin", "sr", "sr_RS@latin"},
    {"sr_RS.UTF-8@latin", "sr", "sr_RS"},
    {"C", "C", "C"},
    {"", "", ""},
  };
  for(const auto& item : cases)
  {
    Dali::TextAbstraction::SetLocale(item.input);
    DALI_TEST_EQUALS(Dali::Internal::Adaptor::Locale::GetLocale(), std::string(item.input), TEST_LOCATION);
    DALI_TEST_EQUALS(Dali::TextAbstraction::GetLocale(), std::string(item.languageCode), TEST_LOCATION);
    DALI_TEST_EQUALS(Dali::TextAbstraction::GetLocaleFull(), std::string(item.localeName), TEST_LOCATION);
    DALI_TEST_EQUALS(Dali::Integration::LocaleContext::GetLocaleName(), std::string(item.localeName), TEST_LOCATION);
    DALI_TEST_EQUALS(Dali::Integration::LocaleContext::GetLanguageCode(), std::string(item.languageCode), TEST_LOCATION);
    DALI_TEST_CHECK(&Dali::Integration::LocaleContext::GetLocaleName() == &Dali::TextAbstraction::GetLocaleFull());
    DALI_TEST_CHECK(&Dali::Integration::LocaleContext::GetLanguageCode() == &Dali::TextAbstraction::GetLocale());
  }
  END_TEST;
}

int UtcDaliLocaleEnsureInitialization(void)
{
  LocaleRestore restore;
  const char*   current = setlocale(LC_MESSAGES, NULL);
  DALI_TEST_CHECK(current);
  const std::string processLocale(current);

  Dali::TextAbstraction::SetLocale("");
  // Getters must not initialize implicitly.
  DALI_TEST_CHECK(Dali::Internal::Adaptor::Locale::GetLocale().empty());
  DALI_TEST_CHECK(Dali::TextAbstraction::GetLocale().empty());
  DALI_TEST_CHECK(Dali::TextAbstraction::GetLocaleFull().empty());
  DALI_TEST_CHECK(Dali::Integration::LocaleContext::GetLocaleName().empty());
  DALI_TEST_CHECK(Dali::Integration::LocaleContext::GetLanguageCode().empty());
  Dali::TextAbstraction::EnsureLocale();
  DALI_TEST_EQUALS(Dali::Internal::Adaptor::Locale::GetLocale(), processLocale, TEST_LOCATION);
  DALI_TEST_EQUALS(Dali::TextAbstraction::GetLocaleFull(), processLocale.substr(0, processLocale.find('.')), TEST_LOCATION);
  DALI_TEST_EQUALS(Dali::TextAbstraction::GetLocale(), processLocale.substr(0, processLocale.find('_')), TEST_LOCATION);

  Dali::TextAbstraction::SetLocale("zz_ZZ");
  Dali::TextAbstraction::EnsureLocale();
  DALI_TEST_EQUALS(Dali::TextAbstraction::GetLocaleFull(), std::string("zz_ZZ"), TEST_LOCATION);
  DALI_TEST_EQUALS(std::string(setlocale(LC_MESSAGES, NULL)), processLocale, TEST_LOCATION);
  END_TEST;
}

int UtcDaliLocaleRawValueLifetime(void)
{
  LocaleRestore restore;
  namespace Locale = Dali::Internal::Adaptor::Locale;
  std::string input("ko_KR.UTF-8");
  Locale::SetLocale(input);
  input.clear();
  DALI_TEST_EQUALS(Locale::GetLocale(), std::string("ko_KR.UTF-8"), TEST_LOCATION);

  const std::string saved(Locale::GetLocale());
  const auto&       current = Locale::GetLocale();
  Locale::SetLocale(current);
  DALI_TEST_EQUALS(current, saved, TEST_LOCATION);
  Locale::SetLocale(std::string("ja_JP.UTF-8"));
  DALI_TEST_EQUALS(current, std::string("ja_JP.UTF-8"), TEST_LOCATION);
  DALI_TEST_EQUALS(saved, std::string("ko_KR.UTF-8"), TEST_LOCATION);
  Locale::EnsureLocale();
  DALI_TEST_EQUALS(current, std::string("ja_JP.UTF-8"), TEST_LOCATION);
  Locale::SetLocale(Locale::GetLocaleName());
  DALI_TEST_EQUALS(current, std::string("ja_JP"), TEST_LOCATION);
  Locale::SetLocale(Locale::GetLanguageCode());
  DALI_TEST_EQUALS(current, std::string("ja"), TEST_LOCATION);
  END_TEST;
}

int UtcDaliLocaleCopiedValueLifetime(void)
{
  LocaleRestore restore;
  Dali::TextAbstraction::SetLocale("ko_KR.UTF-8");
  const std::string  saved(Dali::TextAbstraction::GetLocaleFull());
  const std::string& current = Dali::TextAbstraction::GetLocaleFull();
  const std::string  savedName(Dali::Integration::LocaleContext::GetLocaleName());
  const std::string  savedLanguage(Dali::Integration::LocaleContext::GetLanguageCode());
  const auto&        currentName     = Dali::Integration::LocaleContext::GetLocaleName();
  const auto&        currentLanguage = Dali::Integration::LocaleContext::GetLanguageCode();
  Dali::TextAbstraction::SetLocale("en_US");
  DALI_TEST_EQUALS(saved, std::string("ko_KR"), TEST_LOCATION);
  DALI_TEST_EQUALS(current, std::string("en_US"), TEST_LOCATION);
  DALI_TEST_EQUALS(savedName, std::string("ko_KR"), TEST_LOCATION);
  DALI_TEST_EQUALS(savedLanguage, std::string("ko"), TEST_LOCATION);
  DALI_TEST_EQUALS(currentName, std::string("en_US"), TEST_LOCATION);
  DALI_TEST_EQUALS(currentLanguage, std::string("en"), TEST_LOCATION);

  // Setter input may refer to either stored string.
  Dali::TextAbstraction::SetLocale(current);
  Dali::TextAbstraction::SetLocale(Dali::TextAbstraction::GetLocale());
  DALI_TEST_EQUALS(current, std::string("en"), TEST_LOCATION);
  Dali::TextAbstraction::SetLocale("en.UTF-8");
  Dali::TextAbstraction::SetLocale(Dali::TextAbstraction::GetLocale());
  DALI_TEST_EQUALS(Dali::TextAbstraction::GetLocale(), std::string("en.UTF-8"), TEST_LOCATION);
  Dali::TextAbstraction::SetLocale(current);
  DALI_TEST_EQUALS(Dali::TextAbstraction::GetLocale(), std::string("en"), TEST_LOCATION);
  END_TEST;
}

int UtcDaliExplicitLanguageDirection(void)
{
  using namespace Dali;
  const std::string processLocale(setlocale(LC_ALL, nullptr));
  const std::string locale(TextAbstraction::GetLocaleFull());
  const std::string languageCode(TextAbstraction::GetLocale());
  struct Case
  {
    const char* language;
    bool        rtl;
  };
  const Case cases[] = {
    {"ar-sa", true},
    {"he-il", true},
    {"fa-ir", true},
    {"ur-pk", true},
    {"az-latn", false},
    {"az-arab", true},
    {"ku-latn", false},
    {"ku-arab", true},
    {"ar-latn", false},
    {"en-us", false},
    {"ko-kr", false},
    {"und-hebr", true},
    {"zh-cmn-arab", true},
    {"ar-u-nu-latn", true},
    {"en-x-arab", false},
    {"ar-419", true},
    {"ar-1234", true},
    {"ar-zzzz", false},
    {"AR_sa.UTF-8@latin", true},
    {"ar_Latn_SA.UTF-8", false},
    {"ara", true},
    {"ck", true},
    {"ckb", true},
    {"syr", true},
    {"nqo", true},
    {"iw", true},
    {"ji", true},
    {"per", true},
    {"pnb", true},
    {"ff-Adlm", true},
    {"ks", false},
    {"kas", false},
    {"sd", false},
    {"snd", false},
    {"ks-Arab", true},
    {"snd-Arab", true},
    {"sd-IN", false},
    {"ug", true},
    {"uig", true},
    {"ug_KZ.UTF-8", false},
    {"UIG_mn", false},
    {"ug-Arab-KZ", true},
    {"mey", true},
    {"mey_SN", false},
    {"mey-Arab-SN", true},
    {"en-US-arab", false},
    {"en-123-arab", false},
    {"en-abc-def-ghi-Arab", true},
    {"en-abc-def-ghi-jkl-Arab", false},
    {"ar!", false},
    {"123", false},
    {"arn", false},
    {"zz", false},
    {"x-arab", false},
    {"", false},
  };
  for(const auto& item : cases)
  {
    const auto expected = item.rtl ? LayoutDirection::RIGHT_TO_LEFT : LayoutDirection::LEFT_TO_RIGHT;
    DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection(item.language), expected, TEST_LOCATION);
    DALI_TEST_EQUALS(LocaleUtils::GetLayoutDirection(item.language), expected, TEST_LOCATION);
  }
  DALI_TEST_EQUALS(std::string(setlocale(LC_ALL, nullptr)), processLocale, TEST_LOCATION);
  DALI_TEST_EQUALS(TextAbstraction::GetLocaleFull(), locale, TEST_LOCATION);
  DALI_TEST_EQUALS(TextAbstraction::GetLocale(), languageCode, TEST_LOCATION);
  END_TEST;
}

int UtcDaliLocaleDefaultLanguageDirections(void)
{
  using namespace Dali;
  const struct
  {
    const char*           language;
    LayoutDirection::Type direction;
  } cases[] = {
    {"af", LayoutDirection::LEFT_TO_RIGHT},
    {"am", LayoutDirection::LEFT_TO_RIGHT},
    {"ar", LayoutDirection::RIGHT_TO_LEFT},
    {"as", LayoutDirection::LEFT_TO_RIGHT},
    {"az", LayoutDirection::LEFT_TO_RIGHT},
    {"be", LayoutDirection::LEFT_TO_RIGHT},
    {"bg", LayoutDirection::LEFT_TO_RIGHT},
    {"bn", LayoutDirection::LEFT_TO_RIGHT},
    {"bo", LayoutDirection::LEFT_TO_RIGHT},
    {"bs", LayoutDirection::LEFT_TO_RIGHT},
    {"ca", LayoutDirection::LEFT_TO_RIGHT},
    {"ck", LayoutDirection::RIGHT_TO_LEFT},
    {"cs", LayoutDirection::LEFT_TO_RIGHT},
    {"cy", LayoutDirection::LEFT_TO_RIGHT},
    {"da", LayoutDirection::LEFT_TO_RIGHT},
    {"de", LayoutDirection::LEFT_TO_RIGHT},
    {"dv", LayoutDirection::RIGHT_TO_LEFT},
    {"el", LayoutDirection::LEFT_TO_RIGHT},
    {"en", LayoutDirection::LEFT_TO_RIGHT},
    {"es", LayoutDirection::LEFT_TO_RIGHT},
    {"et", LayoutDirection::LEFT_TO_RIGHT},
    {"eu", LayoutDirection::LEFT_TO_RIGHT},
    {"fa", LayoutDirection::RIGHT_TO_LEFT},
    {"fi", LayoutDirection::LEFT_TO_RIGHT},
    {"fo", LayoutDirection::LEFT_TO_RIGHT},
    {"fr", LayoutDirection::LEFT_TO_RIGHT},
    {"gd", LayoutDirection::LEFT_TO_RIGHT},
    {"gl", LayoutDirection::LEFT_TO_RIGHT},
    {"gn", LayoutDirection::LEFT_TO_RIGHT},
    {"gu", LayoutDirection::LEFT_TO_RIGHT},
    {"ha", LayoutDirection::LEFT_TO_RIGHT},
    {"he", LayoutDirection::RIGHT_TO_LEFT},
    {"hi", LayoutDirection::LEFT_TO_RIGHT},
    {"hr", LayoutDirection::LEFT_TO_RIGHT},
    {"hu", LayoutDirection::LEFT_TO_RIGHT},
    {"hy", LayoutDirection::LEFT_TO_RIGHT},
    {"id", LayoutDirection::LEFT_TO_RIGHT},
    {"is", LayoutDirection::LEFT_TO_RIGHT},
    {"it", LayoutDirection::LEFT_TO_RIGHT},
    {"ja", LayoutDirection::LEFT_TO_RIGHT},
    {"ka", LayoutDirection::LEFT_TO_RIGHT},
    {"kk", LayoutDirection::LEFT_TO_RIGHT},
    {"km", LayoutDirection::LEFT_TO_RIGHT},
    {"kn", LayoutDirection::LEFT_TO_RIGHT},
    {"ko", LayoutDirection::LEFT_TO_RIGHT},
    {"ks", LayoutDirection::LEFT_TO_RIGHT},
    {"la", LayoutDirection::LEFT_TO_RIGHT},
    {"lo", LayoutDirection::LEFT_TO_RIGHT},
    {"lt", LayoutDirection::LEFT_TO_RIGHT},
    {"lv", LayoutDirection::LEFT_TO_RIGHT},
    {"mi", LayoutDirection::LEFT_TO_RIGHT},
    {"mk", LayoutDirection::LEFT_TO_RIGHT},
    {"ml", LayoutDirection::LEFT_TO_RIGHT},
    {"mn", LayoutDirection::LEFT_TO_RIGHT},
    {"mr", LayoutDirection::LEFT_TO_RIGHT},
    {"ms", LayoutDirection::LEFT_TO_RIGHT},
    {"mt", LayoutDirection::LEFT_TO_RIGHT},
    {"my", LayoutDirection::LEFT_TO_RIGHT},
    {"nb", LayoutDirection::LEFT_TO_RIGHT},
    {"ne", LayoutDirection::LEFT_TO_RIGHT},
    {"nl", LayoutDirection::LEFT_TO_RIGHT},
    {"nn", LayoutDirection::LEFT_TO_RIGHT},
    {"or", LayoutDirection::LEFT_TO_RIGHT},
    {"pa", LayoutDirection::LEFT_TO_RIGHT},
    {"pl", LayoutDirection::LEFT_TO_RIGHT},
    {"pt", LayoutDirection::LEFT_TO_RIGHT},
    {"rm", LayoutDirection::LEFT_TO_RIGHT},
    {"ro", LayoutDirection::LEFT_TO_RIGHT},
    {"ru", LayoutDirection::LEFT_TO_RIGHT},
    {"sa", LayoutDirection::LEFT_TO_RIGHT},
    {"sb", LayoutDirection::LEFT_TO_RIGHT},
    {"sd", LayoutDirection::LEFT_TO_RIGHT},
    {"si", LayoutDirection::LEFT_TO_RIGHT},
    {"sk", LayoutDirection::LEFT_TO_RIGHT},
    {"sl", LayoutDirection::LEFT_TO_RIGHT},
    {"so", LayoutDirection::LEFT_TO_RIGHT},
    {"sq", LayoutDirection::LEFT_TO_RIGHT},
    {"sr", LayoutDirection::LEFT_TO_RIGHT},
    {"sv", LayoutDirection::LEFT_TO_RIGHT},
    {"sw", LayoutDirection::LEFT_TO_RIGHT},
    {"ta", LayoutDirection::LEFT_TO_RIGHT},
    {"te", LayoutDirection::LEFT_TO_RIGHT},
    {"tg", LayoutDirection::LEFT_TO_RIGHT},
    {"th", LayoutDirection::LEFT_TO_RIGHT},
    {"tk", LayoutDirection::LEFT_TO_RIGHT},
    {"tn", LayoutDirection::LEFT_TO_RIGHT},
    {"tr", LayoutDirection::LEFT_TO_RIGHT},
    {"ts", LayoutDirection::LEFT_TO_RIGHT},
    {"tt", LayoutDirection::LEFT_TO_RIGHT},
    {"uk", LayoutDirection::LEFT_TO_RIGHT},
    {"ur", LayoutDirection::RIGHT_TO_LEFT},
    {"uz", LayoutDirection::LEFT_TO_RIGHT},
    {"vi", LayoutDirection::LEFT_TO_RIGHT},
    {"xh", LayoutDirection::LEFT_TO_RIGHT},
    {"yi", LayoutDirection::RIGHT_TO_LEFT},
    {"zh", LayoutDirection::LEFT_TO_RIGHT},
    {"zu", LayoutDirection::LEFT_TO_RIGHT},
  };
  for(const auto& item : cases)
  {
    DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection(item.language), item.direction, TEST_LOCATION);
    DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection(std::string(item.language) + "_ZZ.UTF-8"), item.direction, TEST_LOCATION);
  }
  END_TEST;
}
int UtcDaliLocaleTizenFormats(void)
{
  using namespace Dali;
  const struct
  {
    const char* locale;
    bool        rtl;
  } cases[] = {
    {"en", false},
    {"en_US", false},
    {"en_US.UTF8", false},
    {"en_US.UTF-8", false},
    {"en_US.utf8", false},
    {"en.UTF8", false},
    {"ko_KR", false},
    {"ko_KR.UTF8", false},
    {"ko_KR.UTF-8", false},
    {"ja_JP.UTF8", false},
    {"zh_CN.UTF8", false},
    {"zh_TW.UTF8", false},
    {"zh_HK.UTF8", false},
    {"ar", true},
    {"ar_SA", true},
    {"ar_SA.UTF8", true},
    {"ar_SA.UTF-8", true},
    {"ar_SA.utf8", true},
    {"ar.UTF8", true},
    {"he_IL", true},
    {"he_IL.UTF8", true},
    {"fa_IR.UTF8", true},
    {"ur_PK.UTF8", true},
    {"ckb_IQ.UTF8", true},
    {"ckb_IR.UTF8", true},
    {"AR_SA.UTF8", true},
    {"ar_sa.UTF8", true},
    {"C", false},
    {"C.UTF-8", false},
    {"POSIX", false},
    {"", false},
  };
  for(const auto& item : cases)
  {
    DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection(item.locale),
                     item.rtl ? LayoutDirection::RIGHT_TO_LEFT : LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  }
  // POSIX modifiers are opaque; use an explicit script subtag to select a script.
  DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection("ar_SA@latin"), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection("az_AZ@arabic"), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  END_TEST;
}

int UtcDaliLocaleBcp47Formats(void)
{
  using namespace Dali;
  const struct
  {
    const char* locale;
    bool        rtl;
  } cases[] = {
    {"en", false},
    {"en-US", false},
    {"ko-KR", false},
    {"ja-JP", false},
    {"zh-Hans-CN", false},
    {"zh-Hant-TW", false},
    {"ar-SA", true},
    {"he-IL", true},
    {"fa-IR", true},
    {"ur-PK", true},
    {"az-Latn", false},
    {"az-Arab", true},
    {"ku-Latn", false},
    {"ku-Arab", true},
    {"ar-Latn", false},
    {"ks-Arab", true},
    {"sd-Arab", true},
    {"und-Hebr", true},
    {"und-Arab", true},
    {"und-Latn", false},
    {"ff-Adlm", true},
    {"ar-u-nu-latn", true},
    {"en-x-arab", false},
    {"en-US-arab", false},
    {"en-123-arab", false},
    {"zh-cmn-Arab", true},
    {"ar-419", true},
    {"ar_Latn_SA.UTF8", false},
    {"az_Arab_IR.UTF-8", true},
    {"aZ_aRaB_ir.utf8@latin", true},
    {"AR-lAtN-sa", false},
    {"ar-1996-Arab", true},
    {"en-1901-Arab", false},
    {"ar-Syrc", true},
    {"und-Thaa", true},
    {"und-Nkoo", true},
    {"ar-Cyrl", false},
  };
  for(const auto& item : cases)
  {
    DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection(item.locale),
                     item.rtl ? LayoutDirection::RIGHT_TO_LEFT : LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  }
  END_TEST;
}

int UtcDaliLocaleEncodingEquivalence(void)
{
  using namespace Dali;
  const struct
  {
    const char* locale;
    bool        rtl;
  } cases[] = {
    {"en_US", false},
    {"ko_KR", false},
    {"ja_JP", false},
    {"zh_CN", false},
    {"zh_TW", false},
    {"zh_HK", false},
    {"ar_SA", true},
    {"he_IL", true},
    {"fa_IR", true},
    {"ur_PK", true},
    {"ckb_IQ", true},
  };
  for(const auto& item : cases)
  {
    const auto direction = item.rtl ? LayoutDirection::RIGHT_TO_LEFT : LayoutDirection::LEFT_TO_RIGHT;
    for(const char* suffix : {"", ".UTF8", ".UTF-8", ".utf8"})
    {
      DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection(std::string(item.locale) + suffix), direction, TEST_LOCATION);
    }
    std::string tag(item.locale);
    tag[tag.find('_')] = '-';
    DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection(tag), direction, TEST_LOCATION);
  }
  END_TEST;
}

int UtcDaliLocaleSharedDirection(void)
{
  using namespace Dali;
  namespace InternalLocale = Internal::Adaptor::Locale;
  static_assert(static_cast<int>(InternalLocale::LEFT_TO_RIGHT) == static_cast<int>(LayoutDirection::LEFT_TO_RIGHT), "Legacy LTR enum must remain compatible");
  static_assert(static_cast<int>(InternalLocale::RIGHT_TO_LEFT) == static_cast<int>(LayoutDirection::RIGHT_TO_LEFT), "Legacy RTL enum must remain compatible");
  const struct
  {
    const char* locale;
    bool        rtl;
  } cases[] = {
    {"ar_SA.UTF8", true},
    {"AR_SA.UTF8", true},
    {"ar-Latn", false},
    {"az-Arab", true},
    {"arn_CL", false},
    {"ps_AF", true},
    {"ug_CN", true},
    {"und-Hebr", true},
    {"iw", true},
    {"ji", true},
    {"syr_SY", true},
    {"sr_RS@latin", false},
    {"sr_RS.UTF-8@latin", false},
    {"ar_SA@latin", true},
    {"ar_SA.UTF8@latin", true},
    {"az_IR", false},
    {"pa_PK", false},
    {"uz_AF", false},
    {"ug_KZ", false},
    {"ug_MN", false},
    {"mey_SN", false},
    {"ks_IN", false},
    {"sd_IN", false},
    {"", false},
  };
  for(const auto& item : cases)
  {
    DALI_TEST_EQUALS(InternalLocale::GetDirection(item.locale), item.rtl ? InternalLocale::RIGHT_TO_LEFT : InternalLocale::LEFT_TO_RIGHT, TEST_LOCATION);
    DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection(item.locale),
                     item.rtl ? LayoutDirection::RIGHT_TO_LEFT : LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  }
  END_TEST;
}

int UtcDaliLocaleInvalidAndBoundedInput(void)
{
  using namespace Dali;
  const auto savedName     = Integration::LocaleContext::GetLocaleName();
  const auto savedLanguage = Integration::LocaleContext::GetLanguageCode();
  for(const std::string& value : {std::string(), std::string("C"), std::string("POSIX"),
                                  std::string("zz"), std::string("ar!"), std::string("ar-Zyyy"),
                                  std::string("ar-Zinh"), std::string("ar-Zzzz"), std::string("ar-zzzz"),
                                  std::string("x-arab"), std::string("123"), std::string("a-Arab"),
                                  std::string("-ar"), std::string("az--Arab"), std::string(u8s(u8"한국어")),
                                  std::string("ar\0Latn", 7), std::string("en-US-arab")})
  {
    DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection(value), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  }
  // Invalid tails are not validated: a recognized primary can still supply its direction.
  DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection("ar--Latn"), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection("ar-12"), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  const std::string longTail(1024u * 1024u, 'x');
  DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection(longTail), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection("ar-u-" + longTail), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(Integration::LocaleContext::GetDirection("en-x-Arab-" + longTail), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(Integration::LocaleContext::GetLocaleName(), savedName, TEST_LOCATION);
  DALI_TEST_EQUALS(Integration::LocaleContext::GetLanguageCode(), savedLanguage, TEST_LOCATION);
  END_TEST;
}

int UtcDaliLocaleRestoreIsolation(void)
{
  LocaleRestore restore;
  for(const char* input : {"", "en_US", "ko_KR.UTF8", "en.UTF-8", "sr_RS@latin", "sr_RS.UTF-8@latin", "az-Arab-IR"})
  {
    Dali::TextAbstraction::SetLocale(input);
    const auto name     = Dali::TextAbstraction::GetLocaleFull();
    const auto language = Dali::TextAbstraction::GetLocale();
    {
      LocaleRestore nestedRestore;
      Dali::TextAbstraction::SetLocale("ar_SA.UTF8");
    }
    DALI_TEST_EQUALS(Dali::Integration::LocaleContext::GetLocaleName(), name, TEST_LOCATION);
    DALI_TEST_EQUALS(Dali::Integration::LocaleContext::GetLanguageCode(), language, TEST_LOCATION);
    DALI_TEST_EQUALS(Dali::Internal::Adaptor::Locale::GetLocale(), std::string(input), TEST_LOCATION);
  }
  END_TEST;
}
