/*=========================================================================
 *
 *  Copyright NumFOCUS
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *         https://www.apache.org/licenses/LICENSE-2.0.txt
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 *
 *=========================================================================*/

/*=========================================================================
  Program:   Slicer
=========================================================================*/

#include "CLIModule4TestCLP.h"

// STD includes
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>

// Use an anonymous namespace to keep class types and function names
// from colliding when module is used as shared object module.  Every
// thing should be in an anonymous namespace except for the module
// entry point, e.g. main()
//

namespace
{

bool outputResult(int result, const std::string& outputFile)
{
  std::ofstream myfile;
  myfile.open(outputFile.c_str());

  if (!myfile.is_open())
  {
    std::cerr << "Failed to open file:" << outputFile << std::endl;
    return false;
  }

  myfile << result << "\n";

  myfile.close();
  return true;
}

// Report progress the same way as filter watchers do: if the module is executed in-process
// then the process information is updated, otherwise the progress is written to the standard output.
// The reported values are:
// - progress: step / numberOfSteps
// - stage progress: half of the progress (so that it can be distinguished from the progress)
// - progress message: "Step <step> of <numberOfSteps>"
// Returns false if the execution is requested to be aborted.
bool reportProgress(ModuleProcessInformation* processInformation, int step, int numberOfSteps)
{
  float progress = static_cast<float>(step) / static_cast<float>(numberOfSteps);
  float stageProgress = progress / 2.f;
  std::ostringstream message;
  message << "Step " << step << " of " << numberOfSteps;
  if (processInformation)
  {
    strncpy(processInformation->ProgressMessage, message.str().c_str(), 1023);
    processInformation->Progress = progress;
    processInformation->StageProgress = stageProgress;
    if (processInformation->ProgressCallbackFunction && processInformation->ProgressCallbackClientData)
    {
      (*(processInformation->ProgressCallbackFunction))(processInformation->ProgressCallbackClientData);
    }
    return !processInformation->Abort;
  }
  std::cout << "<filter-comment>" << message.str() << "</filter-comment>\n";
  std::cout << "<filter-progress>" << progress << "</filter-progress>\n";
  std::cout << "<filter-stage-progress>" << stageProgress << "</filter-stage-progress>\n";
  std::cout << std::flush;
  return true;
}

} // end of anonymous namespace

int main(int argc, char* argv[])
{

  PARSE_ARGS;

  for (int step = 1; step <= ProgressSteps; ++step)
  {
    if (!reportProgress(CLPProcessInformation, step, ProgressSteps))
    {
      return EXIT_FAILURE;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(ProgressStepDelayMs));
  }

  if (!InputTable.empty())
  {
    // The input is read after the progress steps to test that the input file is still available then.
    std::ifstream inputTableFile(InputTable.c_str(), std::ios::binary);
    if (!inputTableFile.good())
    {
      std::cerr << "Failed to read input table: " << InputTable << std::endl;
      return EXIT_FAILURE;
    }
    if (!OutputTable.empty())
    {
      std::ofstream outputTableFile(OutputTable.c_str(), std::ios::binary);
      outputTableFile << inputTableFile.rdbuf();
      if (!outputTableFile.good())
      {
        std::cerr << "Failed to write output table: " << OutputTable << std::endl;
        return EXIT_FAILURE;
      }
    }
  }

  int result = 0;

  if (OperationType == std::string("Addition"))
  {
    result = InputValue1 + InputValue2;
  }
  else if (OperationType == std::string("Multiplication"))
  {
    result = InputValue1 * InputValue2;
  }
  else
  {
    std::cerr << "Unknown OperationType:" << OperationType << std::endl;
    return EXIT_FAILURE;
  }

  if (!outputResult(result, OutputFile))
  {
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
