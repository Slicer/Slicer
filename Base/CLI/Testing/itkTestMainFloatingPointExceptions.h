/*=========================================================================

  Program:   Slicer
  Language:  C++

  Floating point exception trapping in CLI module tests.

=========================================================================*/
#ifndef itkTestMainFloatingPointExceptions_h
#define itkTestMainFloatingPointExceptions_h

// CLI test drivers (itkTestMain.h, itkTestMainExtended.h) can enable ITK
// floating point exception trapping (itk::FloatingPointExceptions::Enable(),
// which unmasks FE_INVALID and FE_DIVBYZERO), so that a CLI module performing
// an invalid operation or a divide-by-zero aborts loudly instead of silently
// producing NaN/inf.
//
// Trapping is enabled in a test executable if
// SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS is non-zero. If a test
// executable does not define it then it is set to
// SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS_BY_DEFAULT.
//
// By default, trapping is only enabled when building with GCC, because it is
// the only supported compiler that preserves floating point exception behavior
// by default (-ftrapping-math). Clang (-ffp-exception-behavior=ignore) and MSVC
// (/fp:precise without /fp:except) assume that floating point exceptions are
// never trapped, so they may execute operations that the source code guards
// against. For example, clang for x86_64 compiles
//
//   if (n > 0.0) { result = std::sqrt(sum / n); } else { result = 0.0; }
//
// into branchless code that always evaluates sum / n and then selects the
// result, which raises FE_INVALID for 0/0 in correct code. With trapping
// enabled, this aborted TestGridTransformRegistrationTest00 (in
// itk::ResourceProbe::GetStandardDeviation()) on macOS, and the ModelMaker and
// MergeModels tests aborted with SIGFPE inside VTK filters on macOS and
// Windows, while the same tests passed on Linux.
// See https://github.com/Slicer/Slicer/issues/9239
//
// Note that on macOS the signal code reported for such a trap is derived from
// the sticky exception status flags and not from the exception that actually
// trapped, so it can be misleading (e.g., FPE_FLTOVF for an invalid operation).
//
// SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS_BY_DEFAULT: default for all
// test executables of a build. It is set below based on the compiler, but it
// can be overridden by defining it to 0 or 1 on the compiler command line (for
// example, set it to 1 for a clang build that uses
// -ffp-exception-behavior=maytrap).
//
// SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS: per-test setting. A test
// executable can override the default by compiling with this macro defined to
// 0 or 1 (set per target via target_compile_definitions() in the test's
// CMakeLists.txt):
// - 0 disables trapping, for example if the test raises benign floating point
//   exceptions in third-party code;
// - 1 enables trapping regardless of the compiler. With compilers that do not
//   preserve floating point exception behavior this may abort the test in
//   correct code, as described above.

#ifndef SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS_BY_DEFAULT
# if defined(__GNUC__) && !defined(__clang__) && !defined(__INTEL_COMPILER)
#  define SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS_BY_DEFAULT 1
# else
#  define SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS_BY_DEFAULT 0
# endif
#endif

#ifndef SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS
# define SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS_BY_DEFAULT
#endif

#endif
