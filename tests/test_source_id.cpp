/*
    MultiScoper - Source ID Tests
    Tests for SourceId generation, validation, equality, hashing
*/

#include "core/SourceId.h"

#include <gtest/gtest.h>

using namespace multiscoper;

// === SourceId Tests ===

TEST(SourceIdTest, SourceIdGeneration)
{
    auto const id1 = SourceId::generate();
    auto const id2 = SourceId::generate();

    EXPECT_TRUE(id1.isValid());
    EXPECT_TRUE(id2.isValid());
    EXPECT_NE(id1, id2);
}

TEST(SourceIdTest, SourceIdInvalid)
{
    auto const invalid = SourceId::invalid();
    EXPECT_FALSE(invalid.isValid());
    EXPECT_TRUE(invalid.id.isEmpty());
}

TEST(SourceIdTest, SourceIdNoSource)
{
    auto const noSource = SourceId::noSource();
    EXPECT_FALSE(noSource.isValid());
    EXPECT_TRUE(noSource.isNoSource());
    EXPECT_EQ(noSource.id, "NO_SOURCE");
}

TEST(SourceIdTest, SourceIdEquality)
{
    SourceId const id1{"test-id-123"};
    SourceId const id2{"test-id-123"};
    SourceId const id3{"test-id-456"};

    EXPECT_EQ(id1, id2);
    EXPECT_NE(id1, id3);
}

TEST(SourceIdTest, SourceIdLessThanOperator)
{
    SourceId const a{"aaa"};
    SourceId const b{"bbb"};
    SourceId const c{"aaa"};

    EXPECT_TRUE(a < b);
    EXPECT_FALSE(b < a);
    EXPECT_FALSE(a < c); // Equal
    EXPECT_FALSE(c < a); // Equal
}

TEST(SourceIdTest, SourceIdHashDifferent)
{
    SourceIdHash const hasher;

    SourceId const id1{"test-1"};
    SourceId const id2{"test-2"};

    // Different IDs should have different hashes (with high probability)
    EXPECT_NE(hasher(id1), hasher(id2));
}

TEST(SourceIdTest, SourceIdHashSame)
{
    SourceIdHash const hasher;

    SourceId const id1{"test-id"};
    SourceId const id2{"test-id"};

    // Same IDs should have same hash
    EXPECT_EQ(hasher(id1), hasher(id2));
}
