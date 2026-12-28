"""Opt-in clang-tidy options for consumers loading the Aobus checks."""

load("@aobus_toolchain//rules/analysis:defs.bzl", "DEFAULT_CHECK_OPTIONS", "clang_tidy_options")

# Use one diagnostic per convention. The upstream prefix and ranges rewrites
# can also lose an explicit count or a conversion (see doc/manual/adoption.md).
_CHECKS = [
    "aobus-*",
    "-cppcoreguidelines-non-private-member-variables-in-classes",
    "-modernize-use-starts-ends-with",
    "-modernize-use-ranges",
    "-readability-redundant-lambda-parameter-list",
]

def _extend_regexp(key, pattern):
    # An empty alternative would exempt every name.
    baseline = DEFAULT_CHECK_OPTIONS.get(key)
    return baseline + "|" + pattern if baseline else pattern

_METHODS = "readability-identifier-naming.MethodIgnoredRegexp"
_ALIASES = "readability-identifier-naming.TypeAliasIgnoredRegexp"
_OPTIONS = {
    # This option replaces the LLVM 23 defaults, so retain them alongside the locks.
    "bugprone-unused-return-value.CheckedReturnTypes": "^::std::error_code$;^::std::error_condition$;^::std::errc$;^::std::expected$;^::boost::system::error_code$;^::std::(unique_lock|scoped_lock|lock_guard|shared_lock)$",
    "readability-identifier-naming.ClassIgnoredRegexp": "^promise_type$",
    "readability-identifier-naming.StructIgnoredRegexp": "^promise_type$",
    "readability-identifier-naming.FunctionIgnoredRegexp": "^iter_(move|swap)$",
    _METHODS: _extend_regexp(_METHODS, "^(await_(ready|resume|suspend|transform)|get_return_object(_on_allocation_failure)?|(initial|final)_suspend|return_(void|value)|yield_value|unhandled_exception)$"),
    _ALIASES: _extend_regexp(_ALIASES, "^(iterator_concept|promise_type)$"),
    # Leave nonpublic fields to Aobus. An LLVM camelBack fix can remove the prefix.
    "readability-identifier-naming.MemberCase": "camelBack",
    "readability-identifier-naming.MemberIgnoredRegexp": "^_[a-z][a-zA-Z0-9]*$",
    "readability-identifier-naming.PrivateMemberCase": None,
    "readability-identifier-naming.PrivateMemberPrefix": None,
    "readability-identifier-naming.PrivateMemberIgnoredRegexp": ".*",
    "readability-identifier-naming.ProtectedMemberCase": None,
    "readability-identifier-naming.ProtectedMemberPrefix": None,
    "readability-identifier-naming.ProtectedMemberIgnoredRegexp": ".*",
    "readability-identifier-naming.PublicMemberCase": None,
}

def aobus_options(name, checks = None, check_options = None, **kwargs):
    """Extend the LLVM baseline with Aobus checks and project-specific overrides.

    Args:
        name: Options target for clang_tidy or clang_tidy_test.
        checks: Additional ordered check globs after the Aobus selection.
        check_options: String overrides, or None to remove an inherited option.
        **kwargs: warnings_as_errors and common rule attributes.
    """
    clang_tidy_options(
        name = name,
        checks = _CHECKS + (checks or []),
        check_options = _OPTIONS | (check_options or {}),
        **kwargs
    )
