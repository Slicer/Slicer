/*=auto=========================================================================

  Portions (c) Copyright 2005 Brigham and Women's Hospital (BWH) All Rights Reserved.

  See COPYRIGHT.txt
  or http://www.slicer.org/copyright/copyright.txt for details.

=========================================================================auto=*/

// MRML includes
#include "vtkArchive.h"

// VTKSYS includes
#include <vtksys/SystemTools.hxx>

// STD includes
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "vtkMRMLCoreTestingMacros.h"

// Archive file names are UTF-8 encoded. Create, list and extract an archive
// whose file name and destination folder contain non-ASCII characters.
int vtkArchiveNonAsciiFileNameTest(int argc, char* argv[])
{
  if (argc < 2)
  {
    std::cerr << "Usage: " << argv[0] << " <temporary directory>" << std::endl;
    return EXIT_FAILURE;
  }
  const std::string tempDir = argv[1];
  const std::string testDir = tempDir + "/vtkArchiveNonAsciiFileNameTest";
  vtksys::SystemTools::RemoveADirectory(testDir);
  CHECK_BOOL(vtksys::SystemTools::MakeDirectory(testDir + "/input"), true);
  {
    std::ofstream file(testDir + "/input/data.txt");
    file << "archive content" << std::endl;
  }

  // "Grüße-Ωμέγα-文件" in UTF-8
  const std::string nonAsciiName = "Gr\xC3\xBC\xC3\x9F"
                                   "e-\xCE\xA9\xCE\xBC\xCE\xAD\xCE\xB3\xCE\xB1-\xE6\x96\x87\xE4\xBB\xB6";
  const std::string zipFileName = testDir + "/" + nonAsciiName + ".zip";
  CHECK_BOOL(vtkArchive::Zip(zipFileName.c_str(), (testDir + "/input").c_str()), true);
  CHECK_BOOL(vtksys::SystemTools::FileExists(zipFileName, true), true);

  std::vector<std::string> files;
  CHECK_BOOL(vtkArchive::ListArchive(zipFileName.c_str(), files), true);
  CHECK_BOOL(files.empty(), false);

  const std::string extractDir = testDir + "/" + nonAsciiName;
  CHECK_BOOL(vtksys::SystemTools::MakeDirectory(extractDir), true);
  CHECK_BOOL(vtkArchive::UnZip(zipFileName.c_str(), extractDir.c_str()), true);
  CHECK_BOOL(vtksys::SystemTools::FileExists(extractDir + "/input/data.txt", true), true);

  vtksys::SystemTools::RemoveADirectory(testDir);
  std::cout << "Success." << std::endl;
  return EXIT_SUCCESS;
}
