/*=========================================================================

  Program:   Slicer
  Language:  C++

  Test that the CLI test driver (itkTestMain.h) traps floating point
  exceptions exactly when SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS
  is non-zero. See itkTestMainFloatingPointExceptions.h for details.

=========================================================================*/

// Record if trapping is set specifically for this test executable (it must be
// checked before itkTestMain.h sets the default value).
#ifdef SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS
# define TRAPPING_IS_SET_FOR_THIS_TEST_EXECUTABLE 1
#else
# define TRAPPING_IS_SET_FOR_THIS_TEST_EXECUTABLE 0
#endif

#include "itkTestMain.h"

// STD includes
#include <cfenv>
#include <cstdlib>
#include <iostream>
#ifdef _MSC_VER
# include <excpt.h>
# include <float.h>
#else
# include <csetjmp>
# include <csignal>
#endif

namespace
{

#ifdef _MSC_VER

//-----------------------------------------------------------------------------
// Performs an invalid floating point operation and returns true if it was
// trapped. On Windows, a trapped floating point exception is reported as a
// structured exception.
bool IsInvalidOperationTrapped(volatile double& result)
{
  // Volatile variable prevents the compiler from evaluating the invalid
  // operation at compile time.
  volatile double zero = 0.0;
  __try
  {
    result = zero / zero; // raises FE_INVALID
  }
  __except (EXCEPTION_EXECUTE_HANDLER)
  {
    // Clear the exception flags and mask all floating point exceptions.
    _fpreset();
    return true;
  }
  return false;
}

#else

# ifdef _WIN32
std::jmp_buf JumpBuffer;
#  define SLICER_TEST_SETJMP(buffer) setjmp(buffer)
#  define SLICER_TEST_LONGJMP(buffer, value) std::longjmp(buffer, value)
# else
// sigsetjmp/siglongjmp restore the signal mask, so that the signal is not left
// blocked after jumping out of the signal handler.
sigjmp_buf JumpBuffer;
#  define SLICER_TEST_SETJMP(buffer) sigsetjmp(buffer, 1)
#  define SLICER_TEST_LONGJMP(buffer, value) siglongjmp(buffer, value)
# endif

extern "C" void FloatingPointExceptionSignalHandler(int)
{
  SLICER_TEST_LONGJMP(JumpBuffer, 1);
}

//-----------------------------------------------------------------------------
// Performs an invalid floating point operation and returns true if it was
// trapped. A trapped floating point exception is reported by a SIGFPE signal.
bool IsInvalidOperationTrapped(volatile double& result)
{
  // Replace the signal handler installed by ITK (which aborts the process) by
  // a handler that reports back to this function.
  void (*previousHandler)(int) = std::signal(SIGFPE, FloatingPointExceptionSignalHandler);

  // Volatile variables prevent the compiler from evaluating the invalid
  // operation at compile time.
  volatile double zero = 0.0;
  volatile bool trapped = false;
  if (SLICER_TEST_SETJMP(JumpBuffer) == 0)
  {
    result = zero / zero; // raises FE_INVALID
  }
  else
  {
    trapped = true;
  }

  std::feclearexcept(FE_ALL_EXCEPT);
  std::signal(SIGFPE, previousHandler);
  return trapped;
}

#endif

} // end of anonymous namespace

//-----------------------------------------------------------------------------
int itkTestMainFloatingPointExceptionsTest(int, char*[])
{
  // The test driver has already been set up at this point.
  const bool trappingRequested = (SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS != 0);
  const bool trappingSupported = itk::FloatingPointExceptions::HasFloatingPointExceptionsSupport();

  volatile double result = 1.0;
  const bool trapped = IsInvalidOperationTrapped(result);

  std::cout << "SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS_BY_DEFAULT: " << SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS_BY_DEFAULT << std::endl;
  std::cout << "SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS: " << (trappingRequested ? 1 : 0)
            << (TRAPPING_IS_SET_FOR_THIS_TEST_EXECUTABLE ? " (set for this test executable)" : " (not set for this test executable, default is used)") << std::endl;
  std::cout << "Floating point exception trapping is supported by ITK: " << (trappingSupported ? "yes" : "no") << std::endl;
  std::cout << "Invalid floating point operation (0.0 / 0.0) trapped: " << (trapped ? "yes" : "no") << std::endl;
  if (!trapped)
  {
    std::cout << "Result of the invalid floating point operation: " << result << std::endl;
  }

  if (!trappingRequested)
  {
    if (trapped)
    {
      std::cerr << "Floating point exception was trapped, although trapping is expected to be disabled." << std::endl;
      return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
  }

  if (trapped)
  {
    return EXIT_SUCCESS;
  }

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
  const bool trappingRequired = trappingSupported;
#else
  // Trapping of floating point exceptions is optional on some architectures
  // (for example, many ARM processors do not implement it), therefore it is
  // not an error if the exception is not trapped.
  const bool trappingRequired = false;
#endif
  if (trappingRequired)
  {
    std::cerr << "Floating point exception was not trapped, although trapping is expected to be enabled." << std::endl;
    return EXIT_FAILURE;
  }
  std::cout << "Floating point exception trapping is not required on this platform." << std::endl;
  return EXIT_SUCCESS;
}

//-----------------------------------------------------------------------------
void RegisterTests()
{
  StringToTestFunctionMap["itkTestMainFloatingPointExceptionsTest"] = itkTestMainFloatingPointExceptionsTest;
}
