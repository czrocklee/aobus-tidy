"""Register the clang-tidy fixtures as individual Bazel tests."""

load("@aobus_toolchain//rules/analysis:fixtures.bzl", "clang_tidy_driver_test")

_PLUGIN = "//:plugin"
_VERIFY = "//:script/verify.py"
_SCENARIO = "//:script/scenario.py"
_CONFIG = "//lint:self_options"
_INCLUDES = "$(CLANG_TIDY_INCLUDES)"
_SYSTEM_FLAGS = "$(CLANG_TIDY_SYSTEM_FLAGS)"

def _path(label, prefix = ""):
    return struct(label = label, prefix = prefix)

def _test(name, args, data = [], script = _VERIFY, checks = []):
    # Unix tests run in runfiles; the Windows host runs from the checkout.
    runfiles = []
    checkout = ["$(execpath %s)" % script]
    inputs = []
    for arg in args:
        if type(arg) == "string":
            runfiles.append(arg)
            if arg not in [_INCLUDES, _SYSTEM_FLAGS]:
                checkout.append(arg)
        else:
            inputs.append(arg.label)
            runfiles.append(arg.prefix + "$(rootpath %s)" % arg.label)
            checkout.append(arg.prefix + "$(execpath %s)" % arg.label)

    clang_tidy_driver_test(
        name = name,
        script = script,
        plugin = _PLUGIN,
        args = runfiles,
        data = inputs + data,
        tags = ["manual"] + checks,
        timeout = "long" if name == "aobus-strict-forward-declaration/scenario" else None,
    )
    return struct(name = name, args = checkout, data = [script] + inputs)

def _standalone_impl(ctx):
    output = ctx.actions.declare_file(ctx.label.name + ".json")
    commands = {
        name: [ctx.expand_location(arg, targets = ctx.attr.data) for arg in args]
        for name, args in ctx.attr.commands.items()
    }
    ctx.actions.write(output, json.encode_indent(commands))
    return [DefaultInfo(files = depset([output] + [f for f in ctx.files.data if not f.is_source]))]

_standalone = rule(
    implementation = _standalone_impl,
    attrs = {
        "commands": attr.string_list_dict(),
        "data": attr.label_list(allow_files = True),
    },
)

_CXX20 = [
    "aobus-modernize-use-erase-if",
    "aobus-modernize-use-ranges-any-of",
    "aobus-modernize-use-ranges-min-max",
    "aobus-modernize-use-ranges-projection",
    "aobus-modernize-use-starts-with",
    "aobus-modernize-use-std-to-array",
]
_PREVIOUS = {"11": "03", "14": "11", "17": "14", "20": "17", "23": "20", "26": "23"}

def _fixture(source, standard = None, flags = []):
    parts = source.split("/")
    check = parts[1].split(".")[0]
    variant = "default" if len(parts) == 2 else parts[-1].split(".")[0]
    if variant.startswith(("cxx", "since-cxx")):
        variant = "language"
    if not standard:
        standard = "20" if check in _CXX20 else "23"
        if check == "aobus-implicit-bool-conversion-in-init":
            standard = "17"
    name = "%s/%s-cxx%s" % (check, variant, standard)
    if flags:
        name += "-silent" if flags == ["--silent"] else "-without-" + flags[1]
    args = flags + [_path(source), "-std=c++" + standard, _INCLUDES]
    data = []
    if check in ["aobus-readability-control-block-spacing", "aobus-readability-header-function-definition"]:
        data.append("input/block.h")
    if check == "aobus-include-convention":
        data.extend(native.glob(["input/**"]))
        if variant == "custom":
            args.append("test/input/system")
    if check == "aobus-strict-forward-declaration":
        data.extend(native.glob(["header/aobus-strict-forward-declaration/header/*.h", "input/**/*.h"]))
    if check in ["aobus-modernize-use-ranges-any-of", "aobus-modernize-use-ranges-contains"]:
        data.append("algorithm/range-end.h")
    if check == "aobus-modernize-nodiscard-usage":
        data.append("modernize/aobus-modernize-nodiscard-usage/nodiscard-declarations.h")
    if check in ["aobus-readability-c-api-global-qualification", "aobus-readability-std-c-library-qualification"]:
        data.append("readability/c-api.h")
    return _test(name, args, data, checks = [check])

def fixture_tests(name):
    """Discover the regular, language-gated, multi-file and policy tests.

    Args:
        name: Test suite label in the test package.
    """
    defaults = native.glob([
        "*/aobus-*.cpp",
        "*/aobus-*.h",
        "*/aobus-*/default.cpp",
        "*/aobus-*/default.h",
        "*/aobus-*/custom.cpp",
        "*/aobus-*/custom.h",
    ])
    tests = [_fixture(source) for source in defaults]
    for source in native.glob(["*/aobus-*/cxx*.cpp", "*/aobus-*/since-cxx*.cpp"]):
        mode = source.split("/")[-1].removesuffix(".cpp")
        standard = mode.removeprefix("since-").removeprefix("cxx")
        if mode.startswith("since-"):
            tests.append(_fixture(source, _PREVIOUS[standard], ["--silent"]))
        tests.append(_fixture(source, standard))
    for source, standard in [
        ("readability/aobus-readability-use-if-init-statement/default.cpp", "14"),
        ("algorithm/aobus-modernize-use-erase-if/default.cpp", "17"),
        ("algorithm/aobus-modernize-use-ranges-min-max.cpp", "17"),
        ("algorithm/aobus-modernize-use-starts-with.cpp", "17"),
        ("initialization/aobus-modernize-use-std-to-array.cpp", "17"),
        ("modernize/aobus-modernize-lambda-params.cpp", "20"),
        ("algorithm/aobus-modernize-use-ranges-contains.cpp", "20"),
    ]:
        tests.append(_fixture(source, standard, ["--silent"]))
    tests.extend([
        _fixture("readability/aobus-readability-use-if-init-statement/default.cpp", "17"),
        _fixture("algorithm/aobus-modernize-use-ranges-projection/default.cpp", "23"),
        _fixture("modernize/aobus-modernize-lambda-params.cpp", "26"),
        _fixture("header/aobus-license-header/custom.cpp", "23", ["--silent-without", "RequiredLicense"]),
        _fixture("portability/aobus-portability-explicit-path-conversion/custom.cpp", "23", ["--silent-without", "IncludedPathPattern"]),
    ])
    for source in native.glob(["*/aobus-*/scenario.txt"]) + ["c-input.txt"]:
        check = source.split("/")[-2] if "/" in source else None
        checks = [check] if check else [
            "aobus-include-convention",
            "aobus-license-header",
            "aobus-readability-control-block-spacing",
            "aobus-readability-pointer-naming-convention",
        ]
        if check == "aobus-strict-forward-declaration":
            checks.append("aobus-readability-header-function-definition")
        if check == "aobus-readability-std-c-library-qualification":
            checks.append("aobus-readability-redundant-namespace-qualification")
        tests.append(_test(
            check + "/scenario" if check else "c-input",
            [_path(source), _INCLUDES],
            [_VERIFY],
            script = _SCENARIO,
            checks = checks,
        ))
    cxx23 = ["--", "-xc++", "-std=c++23", "-ferror-limit=0", _SYSTEM_FLAGS]
    config = _path(_CONFIG, "--config-file=")
    for case, source in [
        ("strict-unused-return-value", "strict/bugprone-unused-return-value.cpp"),
        ("strict-identifier-naming", "strict/readability-identifier-naming.cpp"),
    ]:
        tests.append(_test(
            case,
            ["--strict", config, _path(source), "-std=c++23", _INCLUDES],
        ))
    policy = _test(
        "lint-policy",
        ["--lint-policy", _path("//:options", "--config-file="), config],
        [":inputs"],
    )
    tests.extend([
        _test(
            "dependent-code",
            ["--dependent", "--config={}", "--checks=-*,aobus-*", "--header-filter=.*", _path("dependent/code.h")] + cxx23,
            ["dependent/complete.h"],
        ),
        _test(
            "strict-policy",
            ["--strict-policy", config, "--warnings-as-errors=*", _path("strict.cpp")] + cxx23,
        ),
        _test("registry", ["--registry"], [":inputs"]),
        _test("manual", [], ["//:manual_inputs"], script = "//:script/manual.py"),
    ])
    native.test_suite(name = name, tests = [":" + test.name for test in tests], tags = ["manual"])
    standalone = tests + [policy]
    _standalone(
        name = "standalone",
        testonly = True,
        commands = {test.name: test.args for test in standalone},
        data = depset([label for test in standalone for label in test.data]).to_list(),
        tags = ["manual"],
    )
