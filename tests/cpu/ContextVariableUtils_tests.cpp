// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the OpenColorIO Project.


#include "ContextVariableUtils.cpp"

#include "testutils/UnitTest.h"
#include "UnitTestUtils.h"

namespace OCIO = OCIO_NAMESPACE;

OCIO_ADD_TEST(ContextVariableUtils, env_check)
{
    // Test the detection of the context variables.

    OCIO_CHECK_ASSERT(!OCIO::ContainsContextVariableToken("1234"));

    OCIO_CHECK_ASSERT(OCIO::ContainsContextVariableToken("${1234}"));
    OCIO_CHECK_ASSERT(OCIO::ContainsContextVariableToken("${1234"));
    OCIO_CHECK_ASSERT(OCIO::ContainsContextVariableToken("$1234"));
    OCIO_CHECK_ASSERT(!OCIO::ContainsContextVariableToken("{1234}"));

    OCIO_CHECK_ASSERT(OCIO::ContainsContextVariableToken("1234%"));
    OCIO_CHECK_ASSERT(OCIO::ContainsContextVariableToken("12%34"));
    OCIO_CHECK_ASSERT(OCIO::ContainsContextVariableToken("123%4%"));


    OCIO_CHECK_ASSERT(!OCIO::ContainsContextVariables("1234"));
    OCIO_CHECK_ASSERT(OCIO::ContainsContextVariables("${1234}"));
    OCIO_CHECK_ASSERT(!OCIO::ContainsContextVariables("%1234"));
    OCIO_CHECK_ASSERT(OCIO::ContainsContextVariables("%1234%"));

    // Test succeeds even if '{1234' is a suspicious name for a context variable.
    OCIO_CHECK_ASSERT(OCIO::ContainsContextVariables("${1234"));
}

OCIO_ADD_TEST(ContextVariableUtils, env_expand)
{
    // Test the resolution of the context variables.

    // Build env by hand for unit test.
    OCIO::EnvMap env_map;

    // Add some fake context variables so the test runs.
    env_map.insert(OCIO::EnvMap::value_type("TEST1", "foo.bar"));
    env_map.insert(OCIO::EnvMap::value_type("TEST1NG", "bar.foo"));
    env_map.insert(OCIO::EnvMap::value_type("FOO_foo.bar", "cheese"));

    // The string to test.
    static const std::string foo = "/a/b/${TEST1}/${TEST1NG}/%TEST1%/$TEST1NG/${FOO_${TEST1}}/";
    static const std::string foo_result = "/a/b/foo.bar/bar.foo/foo.bar/bar.foo/cheese/";

    OCIO::UsedEnvs usedEnvs;

    {
        // Resolve the string.
        const std::string testresult = OCIO::ResolveContextVariables(foo, env_map, usedEnvs);

        // Check the resulting string.
        OCIO_CHECK_EQUAL(testresult, foo_result);
        OCIO_CHECK_ASSERT(!OCIO::ContainsContextVariables(testresult.c_str()));

        // Check the used context variables.
        OCIO_CHECK_EQUAL(3, usedEnvs.size());
        OCIO::UsedEnvs::iterator iter = usedEnvs.begin();
        OCIO_CHECK_EQUAL(std::string("FOO_foo.bar"), iter->first);
        OCIO_CHECK_EQUAL(std::string("cheese"), iter->second);
        ++iter;
        OCIO_CHECK_EQUAL(std::string("TEST1"), iter->first);
        OCIO_CHECK_EQUAL(std::string("foo.bar"), iter->second);
        ++iter;
        OCIO_CHECK_EQUAL(std::string("TEST1NG"), iter->first);
        OCIO_CHECK_EQUAL(std::string("bar.foo"), iter->second);
    }

    // Now, test some faulty cases.

    env_map.clear();
    env_map.insert(OCIO::EnvMap::value_type("TEST1", "foo.bar"));
    env_map.insert(OCIO::EnvMap::value_type("TEST1NG", "bar.foo"));

    usedEnvs.clear();
    {
        // That's a right context variable syntax but the env does not contain one of the vars. 
        const std::string testresult = OCIO::ResolveContextVariables(foo, env_map, usedEnvs);

        // Check the resulting string.
        OCIO_CHECK_EQUAL(testresult, "/a/b/foo.bar/bar.foo/foo.bar/bar.foo/${FOO_foo.bar}/");
        OCIO_CHECK_ASSERT(OCIO::ContainsContextVariables(testresult.c_str()));

        // Check the used context variables.
        OCIO_CHECK_EQUAL(2, usedEnvs.size());
        OCIO::UsedEnvs::iterator iter = usedEnvs.begin();
        OCIO_CHECK_EQUAL(std::string("TEST1"), iter->first);
        OCIO_CHECK_EQUAL(std::string("foo.bar"), iter->second);
        ++iter;
        OCIO_CHECK_EQUAL(std::string("TEST1NG"), iter->first);
        OCIO_CHECK_EQUAL(std::string("bar.foo"), iter->second);
    }

    usedEnvs.clear();
    {
        // That's also a right context variable syntax but it still does not exist. 
        const std::string testresult = OCIO::ResolveContextVariables("$TEST2", env_map, usedEnvs);
        OCIO_CHECK_EQUAL(testresult, "$TEST2");
        OCIO_CHECK_ASSERT(OCIO::ContainsContextVariables(testresult.c_str()));
        OCIO_CHECK_EQUAL(0, usedEnvs.size());
    }

    usedEnvs.clear();
    {
        // That's not a context variable because of a wrong syntax. But a context variable named
        // TEST1 exists so it means that %TEST1% would have succeeded.
        const std::string testresult = OCIO::ResolveContextVariables("%TEST1", env_map, usedEnvs);
        OCIO_CHECK_EQUAL(testresult, "%TEST1");
        OCIO_CHECK_ASSERT(!OCIO::ContainsContextVariables(testresult.c_str()));
        OCIO_CHECK_EQUAL(0, usedEnvs.size());
    }

    usedEnvs.clear();
    {
        // That's still not a context variable because of a wrong syntax.
        const std::string testresult = OCIO::ResolveContextVariables("TEST1%", env_map, usedEnvs);
        OCIO_CHECK_EQUAL(testresult, "TEST1%");
        OCIO_CHECK_ASSERT(!OCIO::ContainsContextVariables(testresult.c_str()));
        OCIO_CHECK_EQUAL(0, usedEnvs.size());
    }

    usedEnvs.clear();
    {
        // That's an ambiguous context variable as the syntax is right but the name is '{TEST1'
        // which does not exist (but 'TEST1' exists).
        const std::string testresult = OCIO::ResolveContextVariables("${TEST1", env_map, usedEnvs);
        OCIO_CHECK_EQUAL(testresult, "${TEST1");
        OCIO_CHECK_ASSERT(OCIO::ContainsContextVariables(testresult.c_str()));
        OCIO_CHECK_EQUAL(0, usedEnvs.size());
    }
}


OCIO_ADD_TEST(ContextVariableUtils, self_referencing_variables)
{
    static constexpr size_t MAX_LENGTH = 65536;

    {
        // The length doubles at each iteration, so the expansion must stop at the maximum length.
        OCIO::EnvMap env_map;
        env_map["A"] = "$A$A";
        OCIO::UsedEnvs usedEnvs;
        const std::string result = OCIO::ResolveContextVariables("$A", env_map, usedEnvs);
        OCIO_CHECK_EQUAL(result.size(), MAX_LENGTH);
        OCIO_CHECK_EQUAL(1, usedEnvs.size());

        // Check the public API, which is noexcept.
        OCIO::ContextRcPtr context = OCIO::Context::Create();
        context->setStringVar("A", "%A%${A}");
        std::string resolved;
        OCIO_CHECK_NO_THROW(resolved = context->resolveStringVar("$A"));
        OCIO_CHECK_ASSERT(resolved.size() <= MAX_LENGTH);
    }

    {
        // A cycle that does not grow is stopped by the depth limit.
        OCIO::EnvMap env_map;
        env_map["A"] = "$B";
        env_map["B"] = "$A";
        OCIO::UsedEnvs usedEnvs;
        const std::string result = OCIO::ResolveContextVariables("$A", env_map, usedEnvs);
        OCIO_CHECK_EQUAL(result.size(), 2);
    }

    {
        OCIO::EnvMap env_map;
        env_map["LONG"] = std::string(MAX_LENGTH, 'x');
        env_map["S"] = "y";
        OCIO::UsedEnvs usedEnvs;

        // A replacement exactly within the limit succeeds.
        OCIO_CHECK_EQUAL(OCIO::ResolveContextVariables("$LONG", env_map, usedEnvs),
                         env_map["LONG"]);

        // One character over the limit, no replacement is done, the original is returned.
        OCIO_CHECK_EQUAL(OCIO::ResolveContextVariables("$LONG+", env_map, usedEnvs),
                         "$LONG+");

        // For a string already over the limit, it succeeds if the replacement shortens it ($S -> y).
        const std::string longStr(2 * MAX_LENGTH, 'z');
        OCIO_CHECK_EQUAL(OCIO::ResolveContextVariables(longStr + "$S", env_map, usedEnvs),
                         longStr + "y");
    }
}
