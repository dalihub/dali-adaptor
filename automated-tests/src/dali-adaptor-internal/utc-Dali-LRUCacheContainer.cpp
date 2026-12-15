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

#include <iostream>
#include <memory>
#include <new>
#include <string>
#include <utility>

#include <dali-test-suite-utils.h>
#include <dali/internal/text/text-abstraction/plugin/lru-cache-container.h>

using namespace Dali::TextAbstraction::Internal;
using TestLRUCacheIntInt    = LRUCacheContainer<int, int>;
using TestLRUCacheIntString = LRUCacheContainer<int, std::string>;

namespace
{
template<typename K, typename E>
void TestLRUCacheExist(LRUCacheContainer<K, E>& cache, const K& key, bool expectExist, const char* location)
{
  auto iter = cache.Find(key);
  DALI_TEST_EQUALS((iter != cache.End()), expectExist, location);
}

template<typename K, typename E>
void TestLRUCachePop(LRUCacheContainer<K, E>& cache, const E& expectElement, const char* location)
{
  auto popElement = cache.Pop();
  DALI_TEST_EQUALS(popElement, expectElement, location);
}
} // namespace

void utc_dali_internal_lru_cache_container_startup(void)
{
  test_return_value = TET_UNDEF;
}

void utc_dali_internal_lru_cache_container_cleanup(void)
{
  test_return_value = TET_PASS;
}

int UtcDaliLRUCacheContainerPushPopTest(void)
{
  TestLRUCacheIntInt cache(3);

  tet_infoline("Test LRUCache Push and Pop");

  DALI_TEST_EQUALS(cache.IsEmpty(), true, TEST_LOCATION);
  DALI_TEST_EQUALS(cache.IsFull(), false, TEST_LOCATION);

  cache.Push(1111, 111);
  DALI_TEST_EQUALS(cache.IsEmpty(), false, TEST_LOCATION);

  cache.Push(2222, 222);
  cache.Push(3333, 333);
  DALI_TEST_EQUALS(cache.IsFull(), true, TEST_LOCATION);

  cache.Push(4444, 444);
  DALI_TEST_EQUALS(cache.IsFull(), true, TEST_LOCATION);

  TestLRUCacheExist(cache, 1111, false, TEST_LOCATION);
  TestLRUCacheExist(cache, 2222, true, TEST_LOCATION);
  TestLRUCacheExist(cache, 3333, true, TEST_LOCATION);
  TestLRUCacheExist(cache, 4444, true, TEST_LOCATION);

  TestLRUCachePop(cache, 222, TEST_LOCATION);
  DALI_TEST_EQUALS(cache.IsFull(), false, TEST_LOCATION);

  TestLRUCachePop(cache, 333, TEST_LOCATION);
  DALI_TEST_EQUALS(cache.IsEmpty(), false, TEST_LOCATION);
  DALI_TEST_EQUALS(cache.IsFull(), false, TEST_LOCATION);

  cache.Push(5555, 555);
  cache.Push(6666, 666);

  // Replace exist key
  cache.Push(5555, 777);
  DALI_TEST_EQUALS(cache.IsFull(), true, TEST_LOCATION);

  // Change element
  DALI_TEST_EQUALS(cache.Get(5555), 777, TEST_LOCATION);
  cache.Get(5555) = 888;
  DALI_TEST_EQUALS(cache.Get(5555), 888, TEST_LOCATION);

  TestLRUCachePop(cache, 444, TEST_LOCATION);

  TestLRUCacheExist(cache, 2222, false, TEST_LOCATION);
  TestLRUCacheExist(cache, 3333, false, TEST_LOCATION);
  TestLRUCacheExist(cache, 4444, false, TEST_LOCATION);

  TestLRUCachePop(cache, 666, TEST_LOCATION);
  TestLRUCachePop(cache, 888, TEST_LOCATION);
  DALI_TEST_EQUALS(cache.IsEmpty(), true, TEST_LOCATION);

  END_TEST;
}

int UtcDaliLRUCacheContainerPushPopTest2(void)
{
  TestLRUCacheIntString cache(3);

  tet_infoline("Test LRUCache Push and Pop 2");

  DALI_TEST_EQUALS(cache.IsEmpty(), true, TEST_LOCATION);
  DALI_TEST_EQUALS(cache.IsFull(), false, TEST_LOCATION);

  cache.Push(1111, "111");
  DALI_TEST_EQUALS(cache.IsEmpty(), false, TEST_LOCATION);

  cache.Push(2222, "222");
  cache.Push(3333, "333");
  DALI_TEST_EQUALS(cache.IsFull(), true, TEST_LOCATION);

  cache.Push(4444, "444");
  DALI_TEST_EQUALS(cache.IsFull(), true, TEST_LOCATION);

  TestLRUCacheExist(cache, 1111, false, TEST_LOCATION);
  TestLRUCacheExist(cache, 2222, true, TEST_LOCATION);
  TestLRUCacheExist(cache, 3333, true, TEST_LOCATION);
  TestLRUCacheExist(cache, 4444, true, TEST_LOCATION);

  TestLRUCachePop(cache, std::string("222"), TEST_LOCATION);
  DALI_TEST_EQUALS(cache.IsFull(), false, TEST_LOCATION);

  TestLRUCachePop(cache, std::string("333"), TEST_LOCATION);
  DALI_TEST_EQUALS(cache.IsEmpty(), false, TEST_LOCATION);
  DALI_TEST_EQUALS(cache.IsFull(), false, TEST_LOCATION);

  cache.Push(5555, "555");
  cache.Push(6666, "666");

  // Replace exist key
  cache.Push(5555, "777");
  DALI_TEST_EQUALS(cache.IsFull(), true, TEST_LOCATION);

  // Change element
  DALI_TEST_EQUALS(cache.Get(5555), "777", TEST_LOCATION);
  cache.Get(5555) = "888";
  DALI_TEST_EQUALS(cache.Get(5555), "888", TEST_LOCATION);

  TestLRUCachePop(cache, std::string("444"), TEST_LOCATION);

  TestLRUCacheExist(cache, 2222, false, TEST_LOCATION);
  TestLRUCacheExist(cache, 3333, false, TEST_LOCATION);
  TestLRUCacheExist(cache, 4444, false, TEST_LOCATION);

  TestLRUCachePop(cache, std::string("666"), TEST_LOCATION);
  TestLRUCachePop(cache, std::string("888"), TEST_LOCATION);
  DALI_TEST_EQUALS(cache.IsEmpty(), true, TEST_LOCATION);

  END_TEST;
}

int UtcDaliLRUCacheContainerPopEmptyNegative(void)
{
  TestLRUCacheIntInt cache(3);

  tet_infoline("Test LRUCache Pop empty");

  try
  {
    cache.Pop();
    DALI_TEST_CHECK(false); // Should not get here
  }
  catch(...)
  {
    DALI_TEST_CHECK(true); // Asserted
  }

  END_TEST;
}

int UtcDaliLRUCacheContainerGetInvalidNegative(void)
{
  TestLRUCacheIntInt cache(3);

  tet_infoline("Test LRUCache Get with invalid key");

  cache.Push(111, 1);
  cache.Push(222, 2);
  cache.Push(333, 3);
  cache.Push(444, 4);

  try
  {
    cache.Get(111);
    DALI_TEST_CHECK(false); // Should not get here
  }
  catch(...)
  {
    DALI_TEST_CHECK(true); // Asserted
  }

  END_TEST;
}

int UtcDaliLRUCacheContainerFailedInsertCanRetry(void)
{
  struct Value
  {
    int    number{0};
    bool   fail{false};
    Value& operator=(const Value& other)
    {
      if(other.fail)
      {
        throw std::bad_alloc();
      }
      number = other.number;
      return *this;
    }
  };
  LRUCacheContainer<int, Value> cache(2u);
  cache.Push(1, Value{10, false});
  try
  {
    cache.Push(2, Value{20, true});
    DALI_TEST_CHECK(false);
  }
  catch(const std::bad_alloc&)
  {
    DALI_TEST_EQUALS(cache.Count(), 1u, TEST_LOCATION);
    DALI_TEST_CHECK(cache.Find(2) == cache.End());
  }
  cache.Push(2, Value{20, false});
  DALI_TEST_EQUALS(cache.Count(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(cache.Get(cache.Find(1)).number, 10, TEST_LOCATION);
  cache.Push(3, Value{30, false});
  DALI_TEST_CHECK(cache.Find(2) == cache.End());
  DALI_TEST_EQUALS(cache.Get(3).number, 30, TEST_LOCATION);
  END_TEST;
}

int UtcDaliLRUCacheContainerFailedReplacementKeepsRecency(void)
{
  struct Value
  {
    int    number{0};
    bool   fail{false};
    Value& operator=(const Value& other)
    {
      if(other.fail)
      {
        throw std::bad_alloc();
      }
      number = other.number;
      return *this;
    }
  };
  LRUCacheContainer<int, Value> cache(2u);
  cache.Push(1, Value{10, false});
  cache.Push(2, Value{20, false});
  try
  {
    cache.Push(1, Value{30, true});
    DALI_TEST_CHECK(false);
  }
  catch(const std::bad_alloc&)
  {
    DALI_TEST_EQUALS(cache.Count(), 2u, TEST_LOCATION);
  }
  DALI_TEST_EQUALS(cache.Pop().number, 10, TEST_LOCATION);
  DALI_TEST_EQUALS(cache.Pop().number, 20, TEST_LOCATION);
  END_TEST;
}

int UtcDaliLRUCacheContainerFailedPopWithKeyKeepsEntry(void)
{
  struct Value
  {
    bool* fail{nullptr};
    Value() = default;
    explicit Value(bool* value)
    : fail(value)
    {
    }
    Value(const Value& other)
    : fail(other.fail)
    {
      if(fail && *fail)
      {
        throw std::bad_alloc();
      }
    }
    Value& operator=(const Value&) = default;
  };
  bool                          fail = false;
  LRUCacheContainer<int, Value> cache(2u);
  cache.Push(1, Value(&fail));
  fail = true;
  try
  {
    cache.PopWithKey();
    DALI_TEST_CHECK(false);
  }
  catch(const std::bad_alloc&)
  {
    DALI_TEST_EQUALS(cache.Count(), 1u, TEST_LOCATION);
    DALI_TEST_CHECK(cache.Find(1) != cache.End());
  }
  fail = false;
  DALI_TEST_EQUALS(cache.PopWithKey().first, 1, TEST_LOCATION);
  DALI_TEST_CHECK(cache.IsEmpty());
  cache.Push(2, Value(&fail));
  DALI_TEST_EQUALS(cache.PopWithKey().first, 2, TEST_LOCATION);
  END_TEST;
}

int UtcDaliLRUCacheContainerIteratorAssignmentKeepsCache(void)
{
  TestLRUCacheIntInt cache(3u);
  cache.Push(1, 10);
  cache.Push(2, 20);
  cache.Push(3, 30);

  auto iter   = cache.Begin();
  auto second = cache.Find(2);
  iter        = second;
  DALI_TEST_CHECK(iter == second);
  DALI_TEST_EQUALS(cache.GetElement(iter), 20, TEST_LOCATION);
  DALI_TEST_EQUALS(cache.GetKey(cache.Begin()), 3, TEST_LOCATION);

  auto oldest = cache.Find(1);
  iter        = std::move(oldest);
  DALI_TEST_EQUALS(cache.GetElement(iter), 10, TEST_LOCATION);
  DALI_TEST_EQUALS(cache.Count(), 3u, TEST_LOCATION);

  iter = cache.Begin();
  while(iter != cache.End())
  {
    iter = cache.Erase(iter);
  }
  DALI_TEST_CHECK(cache.IsEmpty());
  cache.Push(4, 40);
  DALI_TEST_EQUALS(cache.Pop(), 40, TEST_LOCATION);
  END_TEST;
}

int UtcDaliLRUCacheContainerIteratorAssignmentRejectsDifferentOwner(void)
{
  TestLRUCacheIntInt left(2u);
  TestLRUCacheIntInt right(2u);
  left.Push(1, 10);
  right.Push(2, 20);
  auto iter  = left.Begin();
  auto other = right.Begin();

  DALI_TEST_ASSERTION(
    {
      iter = other;
    },
    "Cannot assign iterators from different caches");

  DALI_TEST_CHECK(iter == left.Begin());
  DALI_TEST_EQUALS(left.Count(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(right.Count(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(left.Pop(), 10, TEST_LOCATION);
  DALI_TEST_EQUALS(right.Pop(), 20, TEST_LOCATION);
  END_TEST;
}

int UtcDaliLRUCacheContainerClearReleasesActiveAndFreeSlots(void)
{
  LRUCacheContainer<int, std::shared_ptr<int>> cache(3u);
  auto active = std::make_shared<int>(10);
  auto free   = std::make_shared<int>(20);
  cache.Push(1, active);
  cache.Push(2, free);
  cache.Erase(cache.Find(2));
  std::weak_ptr<int> activeReference = active;
  std::weak_ptr<int> freeReference   = free;
  active.reset();
  free.reset();
  DALI_TEST_CHECK(!activeReference.expired());
  DALI_TEST_CHECK(!freeReference.expired());

  cache.Clear();
  DALI_TEST_CHECK(activeReference.expired());
  DALI_TEST_CHECK(freeReference.expired());
  DALI_TEST_CHECK(cache.IsEmpty());
  DALI_TEST_CHECK(cache.Begin() == cache.End());
  cache.Push(3, std::make_shared<int>(30));
  DALI_TEST_EQUALS(*cache.Get(cache.Find(3)), 30, TEST_LOCATION);
  cache.Clear();
  cache.Clear();
  DALI_TEST_CHECK(cache.IsEmpty());
  END_TEST;
}
