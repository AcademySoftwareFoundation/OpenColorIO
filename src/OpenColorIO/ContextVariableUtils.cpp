// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the OpenColorIO Project.


#include <OpenColorIO/OpenColorIO.h>

#include "ContextVariableUtils.h"
#include "utils/StringUtils.h"
#include "Platform.h"


#if defined(__APPLE__) && !defined(__IPHONE__)
#include <crt_externs.h> // _NSGetEnviron()
#elif !defined(_WIN32)
#include<stdio.h>
extern char ** environ;
#endif


namespace
{

#if defined(_WIN32) && defined(UNICODE)
inline wchar_t ** GetEnviron()
{
    return _wenviron;
}
#else
inline char ** GetEnviron()
{
#if __IPHONE__
    // TODO: fix this
    return NULL;
#elif __APPLE__
    return (*_NSGetEnviron());
#else
    return environ;
#endif
}
#endif

} // anon.

namespace OCIO_NAMESPACE
{

bool ContainsContextVariableToken(const std::string & str)
{
    if (StringUtils::Find(str, "$") != std::string::npos) return true;
    if (StringUtils::Find(str, "%") != std::string::npos) return true;

    return false;
}

// The method only searches for at least one context variable without checking its existence. 
bool ContainsContextVariables(const std::string & str)
{
    // As soon as there is the '$' reserved token, a context variable is present. It does not matter
    // to check for the exact syntax (i.e. "$FOO" or "${FOO}").  Note that the ambiguous case
    // "${FOO" is then resolved when calling Config::getProcessor() which will throw if "{FOO" ends
    // up to not be a context variable i.e. that was a typo.
    std::string::size_type begin = StringUtils::Find(str, "$");
    if (begin != std::string::npos)
    {
        return true;
    }

    begin = StringUtils::Find(str, "%");
    if (begin != std::string::npos)
    {
        const std::string::size_type end = StringUtils::ReverseFind(str, "%");
        if (end != std::string::npos && begin != end) return true;
    }

    return false;
}

void LoadEnvironment(EnvMap & map, bool update)
{
    // First, add or update the context variables with existing env. variables.

#if defined(_WIN32) && defined(UNICODE)
    if (GetEnviron() == NULL) {
        // If the program starts with "main" instead of "wmain", then wenviron returns NULL until
        // the first call to either wgetenv or wputenv. Calling wgetenv, even with an empty
        // variable name, will populate wenviron correctly. We also use wgetenv_s (which requires
        // a valid size pointer) to suppress safety warnings about wgetenv during the compile.
        size_t sz;
        _wgetenv_s(&sz, NULL, 0, L"");
    }

    for (wchar_t **env = GetEnviron(); *env != NULL; ++env)
    {
        // Split environment up into std::map[name] = value.

        const std::string env_str = Platform::Utf16ToUtf8((wchar_t*)*env);
#else
    for (char **env = GetEnviron(); *env != NULL; ++env)
    {
        // Split environment up into std::map[name] = value.

        const std::string env_str = (char*)*env;
#endif
        const auto pos = env_str.find_first_of('=');

        if (pos == std::string::npos) continue;

        const std::string name  = env_str.substr(0, pos);
        const std::string value = env_str.substr(pos+1);

        if (update)
        {
            // Update existing key:values that match.
            EnvMap::iterator iter = map.find(name);
            if (iter != map.end())
            {
                iter->second = value;
            }
        }
        else
        {
            map.insert(EnvMap::value_type(name, value));
        }
    }
}

// Replace all occurrences of search in str, and set changed to true if there were any. Return
// false, leaving str unmodified, if the replacement would make str grow beyond the maximum length.
//
static bool ReplaceWithLimit(std::string & str, const std::string & search,
                             const std::string & replace, bool & changed)
{
    // Far longer than any practical color space name or file path.
    static constexpr size_t MAX_LENGTH = 65536;

    changed = false;

    if (replace.size() > search.size())
    {
        // Calculate the new length first, to avoid allocating an excessively long string.
        const size_t growth = replace.size() - search.size();
        size_t newLength = str.size();
        size_t pos = 0;
        while ((pos = str.find(search, pos)) != std::string::npos)
        {
            newLength += growth;
            if (newLength > MAX_LENGTH) return false;
            pos += search.size();
        }
    }

    changed = StringUtils::ReplaceInPlace(str, search, replace);
    return true;
}

static std::string ResolveContextVariablesImpl(const std::string & str, const EnvMap & map,
                                               UsedEnvs & used, int depth)
{
    // Guard against infinite recursion at the string substitution level (e.g. $A expands
    // to $B which expands to $A). This is independent from the graph-level guards in
    // CollectContextVariables() and Transform.cpp's BuildOps(), which protect against cycles 
    // in the color space / look / view transform reference graph.
    if (depth > 32) return str;

    // Early exit if no reserved tokens are found.
    if (!ContainsContextVariables(str))
    {
        return str;
    }

    std::string orig = str;
    std::string newstr = str;

    // This walks through the envmap in key order,
    // from longest to shortest to handle envvars which are
    // substrings.
    // ie. '$TEST_$TESTING_$TE' will expand in this order '2 1 3'

    for (const auto & entry : map)
    {
        const std::string tokens[] = { "${" + entry.first + "}",
                                       "$" + entry.first,
                                       "%" + entry.first + "%" };

        for (const auto & token : tokens)
        {
            // The depth check alone is not enough since a self-referencing variable may grow
            // exponentially (e.g. A expands to $A$A). As with the depth check, stop expanding
            // rather than throw, since Context::resolveStringVar() is noexcept.
            bool changed = false;
            if (!ReplaceWithLimit(newstr, token, entry.second, changed)) return str;

            if (changed)
            {
                used[entry.first] = entry.second;
            }
        }
    }

    // recursively call till string doesn't expand anymore
    if(newstr != orig)
    {
        return ResolveContextVariablesImpl(newstr, map, used, depth + 1);
    }

    return orig;
}

std::string ResolveContextVariables(const std::string & str, const EnvMap & map, UsedEnvs & used)
{
    return ResolveContextVariablesImpl(str, map, used, 0);
}

bool CollectContextVariables(const Config & config,
                             const Context & context,
                             ConstTransformRcPtr transform,
                             ContextRcPtr & usedContextVars)
{
    // Guard against infinite recursion through cycles in the color space / look / view
    // transform reference graph (e.g. a ColorSpace whose from_reference is a
    // ColorSpaceTransform pointing back to itself). Distinct from the string-level depth
    // check in ResolveContextVariablesImpl, which only guards cyclic context-variable
    // substitution within a single string; that check fires once per finite resolveStringVar
    // call here and never observes this outer graph traversal. A matching guard exists in
    // BuildOps() for the op-builder traversal that runs after this one.
    static thread_local int depth = 0;
    if (depth > 32)
    {
        throw Exception("Cycle detected while collecting context variables.");
    }
    struct DepthGuard
    {
        int & d;
        DepthGuard(int & d_) : d(d_) { ++d; }
        ~DepthGuard() { --d; }
    } guard(depth);

    if(ConstColorSpaceTransformRcPtr tr = DynamicPtrCast<const ColorSpaceTransform>(transform))
    {
        if (CollectContextVariables(config, context, *tr, usedContextVars)) return true;
    }
    else if(ConstDisplayViewTransformRcPtr tr = DynamicPtrCast<const DisplayViewTransform>(transform))
    {
        if (CollectContextVariables(config, context, *tr, usedContextVars)) return true;
    }
    else if(ConstFileTransformRcPtr tr = DynamicPtrCast<const FileTransform>(transform))
    {
        if (CollectContextVariables(config, context, *tr, usedContextVars)) return true;
    }
    else if(ConstGroupTransformRcPtr tr = DynamicPtrCast<const GroupTransform>(transform))
    {
        if (CollectContextVariables(config, context, *tr, usedContextVars)) return true;
    }
    else if(ConstLookTransformRcPtr tr = DynamicPtrCast<const LookTransform>(transform))
    {
        if (CollectContextVariables(config, context, *tr, usedContextVars)) return true;
    }

    return false;
}

} // namespace OCIO_NAMESPACE

