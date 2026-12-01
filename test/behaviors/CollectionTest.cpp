#include "gtest/gtest.h"
#include "behaviors/Collection.h"
#include <string>
#include <vector>

namespace mtest
{
	using namespace mocca::behaviors;
	using CollectionTest = ::testing::Test;

	auto sampleCollection() -> Collection
	{
		return Collection::Flatten({
			{.Id = 1, .Text = "Apple", .Group = 10},
			{.Id = 2, .Text = "Apricot", .Group = 10},
			{.Id = 3, .Text = "Banana", .Group = 20},
			{.Id = 4, .Text = "Blueberry", .Disabled = true, .Group = 20},
			{.Id = 5, .Text = "Cherry", .Group = 20},
		});
	}

	TEST_F(CollectionTest, FlattenAssignsIndices)
	{
		auto collection = sampleCollection();
		ASSERT_EQ(collection.Count(), 5U);
		EXPECT_EQ(collection.ItemAt(0)->Id, 1U);
		EXPECT_EQ(collection.ItemAt(0)->Index, 0);
		EXPECT_EQ(collection.ItemAt(4)->Index, 4);
	}

	TEST_F(CollectionTest, LookupById)
	{
		auto collection = sampleCollection();
		const auto* item = collection.ItemById(3);
		ASSERT_NE(item, nullptr);
		EXPECT_EQ(item->Text, "Banana");
		EXPECT_EQ(collection.IndexOfId(3), 2);
		EXPECT_EQ(collection.IndexOfId(99), -1);
		EXPECT_EQ(collection.ItemById(99), nullptr);
	}

	TEST_F(CollectionTest, FilteredTextIsCaseInsensitive)
	{
		auto collection = sampleCollection();
		auto filtered = collection.FilteredText("ap");
		ASSERT_EQ(filtered.Count(), 2U);
		EXPECT_EQ(filtered.ItemAt(0)->Id, 1U);
		EXPECT_EQ(filtered.ItemAt(1)->Id, 2U);
	}

	TEST_F(CollectionTest, FilteredTextReindexes)
	{
		auto collection = sampleCollection();
		auto filtered = collection.FilteredText("an");
		ASSERT_EQ(filtered.Count(), 1U);
		EXPECT_EQ(filtered.ItemAt(0)->Id, 3U);
		EXPECT_EQ(filtered.ItemAt(0)->Index, 0);
	}

	TEST_F(CollectionTest, EmptyQueryReturnsAll)
	{
		auto collection = sampleCollection();
		EXPECT_EQ(collection.FilteredText("").Count(), 5U);
		EXPECT_EQ(collection.FilteredFuzzy("").Count(), 5U);
	}

	TEST_F(CollectionTest, FuzzyMatchesSubsequence)
	{
		EXPECT_GE(fuzzyScore("Apricot", "apc"), 0);
		EXPECT_GE(fuzzyScore("Blueberry", "bb"), 0);
		EXPECT_EQ(fuzzyScore("Banana", "xyz"), -1);
		EXPECT_EQ(fuzzyScore("Banana", ""), 0);
	}

	TEST_F(CollectionTest, FuzzyPrefersWordBoundaries)
	{
		int boundary = fuzzyScore("Red Apple", "ra");
		int interior = fuzzyScore("rad", "ra");
		EXPECT_GT(boundary, interior);
	}

	TEST_F(CollectionTest, FilteredFuzzyRanksBetterMatchesFirst)
	{
		Collection collection = Collection::Flatten({
			{.Id = 1, .Text = "Banana"},
			{.Id = 2, .Text = "Apple"},
			{.Id = 3, .Text = "Apricot"},
		});

		auto filtered = collection.FilteredFuzzy("ap");
		ASSERT_GE(filtered.Count(), 2U);
		EXPECT_EQ(filtered.ItemAt(0)->Id, 2U);
	}

	TEST_F(CollectionTest, FilteredPredicateKeepsOrder)
	{
		auto collection = sampleCollection();
		auto filtered = collection.Filtered(
			[](const CollectionItem& item) -> bool
			{ return !item.Disabled; }
		);
		ASSERT_EQ(filtered.Count(), 4U);
		EXPECT_EQ(filtered.ItemAt(3)->Id, 5U);
	}
}
